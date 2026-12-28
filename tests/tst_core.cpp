#include "core/checker.h"
#include "core/examples.h"
#include "core/progressmap.h"
#include "core/simulation.h"
#include "core/stategraph.h"

#include <QSet>
#include <algorithm>
#include <QtTest>
#include <functional>
#include <map>

using Result = Program::Result;

class TestCore : public QObject
{
    Q_OBJECT

private:
    static void forEveryProgram(const std::function<void(const QString &example, const QString &version, const Program &)> &test)
    {
        for (const QString &example : Examples::keys())
            for (const Examples::Version &v : Examples::versions(example))
                for (int threads : Examples::threadCounts(example))
                    test(example, v.key, Examples::create(example, v.key, threads));
    }

private slots:
    // What can go wrong in each version, with the usual number of threads
    void everyVersionBehavesAsPromised()
    {
        const QHash<QString, Result> broken = {
            {"Counter/NoLock", Result::Wrong},         {"ReadersWriters/NoLock", Result::Wrong},
            {"Philosophers/LeftFirst", Result::Deadlock}, {"Peterson/CheckFirst", Result::Wrong},
            {"Peterson/SetFirst", Result::Deadlock},     {"ProducerConsumer/NoCheck", Result::Deadlock},
            {"ProducerConsumer/If", Result::Wrong},    {"ProducerConsumer/NotifyOne", Result::Deadlock},
        };
        int found = 0;
        for (const QString &example : Examples::keys()) {
            for (const Examples::Version &v : Examples::versions(example)) {
                const CheckResult check = Checker::check(Examples::create(example, v.key, Examples::threadCounts(example).first()), 0);
                const QString name = example + "/" + v.key;
                QVERIFY2(check.complete && check.canFinish, qPrintable(name));
                QCOMPARE(check.isCorrect(), !broken.contains(name));
                if (check.isCorrect()) continue;
                ++found;
                QVERIFY2(std::any_of(check.problems.cbegin(), check.problems.cend(),
                                     [&](const CheckResult::Problem &p) { return p.result == broken.value(name); }),
                         qPrintable(name));
                // Waiting without checking can also lead to taking from an empty buffer
                QCOMPARE(check.problems.size(), name == "ProducerConsumer/NoCheck" ? 2 : 1);
            }
        }
        QCOMPARE(found, broken.size());
    }

    void problemsCanBeReplayed()
    {
        forEveryProgram([](const QString &, const QString &, const Program &program) {
            for (const CheckResult::Problem &problem : Checker::check(program, 0).problems) {
                Simulation simulation(program);
                simulation.follow(problem.order);
                while (simulation.next()) {}
                QCOMPARE(simulation.steps(), int(problem.order.size()));
                QCOMPARE(simulation.verdict().result, problem.result);
                QCOMPARE(simulation.verdict().text, problem.text);
            }
        });
    }

    // Random runs may never end in a way that the complete search didn't find
    void randomRunsAgreeWithTheSearch()
    {
        forEveryProgram([](const QString &example, const QString &version, const Program &program) {
            const CheckResult check = Checker::check(program, 400);
            QSet<int> kinds;
            for (const auto &problem : check.problems) kinds << int(problem.result);
            const QByteArray name = (example + "/" + version).toUtf8();
            QVERIFY2(check.complete, name);
            QCOMPARE(check.correctRuns + check.wrongRuns + check.deadlockRuns, 400);
            QVERIFY2(!check.wrongRuns || kinds.contains(int(Result::Wrong)), name);
            QVERIFY2(!check.deadlockRuns || kinds.contains(int(Result::Deadlock)), name);
        });
    }

    // Nobody can go round in circles forever: from every state there is a way to an end
    void everyStateCanComeToAnEnd()
    {
        forEveryProgram([](const QString &example, const QString &version, const Program &program) {
            std::map<State, int> known;
            std::vector<State> states{program.start()};
            std::vector<std::vector<int>> from(1);
            std::vector<int> ends;
            known[states[0]] = 0;
            for (int i = 0; i < int(states.size()); ++i) {
                if (program.verdict(states[i]).result != Result::Running) {
                    ends.push_back(i);
                    continue;
                }
                for (int thread : program.runnable(states[i])) {
                    const State next = program.step(states[i], thread);
                    const auto entry = known.emplace(next, int(states.size()));
                    if (entry.second) {
                        states.push_back(next);
                        from.emplace_back();
                    }
                    from[entry.first->second].push_back(i);
                }
            }
            std::vector<bool> canEnd(states.size(), false);
            for (int end : ends) canEnd[end] = true;
            for (size_t i = 0; i < ends.size(); ++i) {
                for (int before : from[ends[i]]) {
                    if (canEnd[before]) continue;
                    canEnd[before] = true;
                    ends.push_back(before);
                }
            }
            QVERIFY2(ends.size() == states.size(), qPrintable(example + "/" + version));
            (void)from;
        });
    }

    // All orders of two threads that add twice, worked out without the simulator
    void lostUpdatesMatchAPlainCalculation()
    {
        bool plain[5] = {};
        std::function<void(int, int, int, int, int)> go = [&](int doneA, int doneB, int a, int b, int counter) {
            if (doneA == 6 && doneB == 6) plain[counter] = true;
            if (doneA < 6) go(doneA + 1, doneB, doneA % 3 == 0 ? counter : doneA % 3 == 1 ? a + 1 : a, b, doneA % 3 == 2 ? a : counter);
            if (doneB < 6) go(doneA, doneB + 1, a, doneB % 3 == 0 ? counter : doneB % 3 == 1 ? b + 1 : b, doneB % 3 == 2 ? b : counter);
        };
        go(0, 0, 0, 0, 0);

        bool simulated[5] = {};
        const Program program = Examples::create("Counter", "NoLock", 2);
        std::function<void(const State &)> all = [&](const State &state) {
            const QVector<int> choices = program.runnable(state);
            if (choices.isEmpty()) simulated[program.value(state, 0)] = true;
            for (int thread : choices) all(program.step(state, thread));
        };
        all(program.start());
        for (int i = 0; i < 5; ++i) QCOMPARE(simulated[i], plain[i]);
        QVERIFY(plain[2] && plain[4] && !plain[1]);
    }

    // Threads that never wait for each other: every combination of their places is one state
    void independentThreadsGiveEveryCombination()
    {
        QCOMPARE(Checker::check(Examples::create("Counter", "Atomic", 2), 0).states, 3 * 3);
        QCOMPARE(Checker::check(Examples::create("Counter", "Atomic", 3), 0).states, 3 * 3 * 3);
    }

    // The end of a loop goes back by itself: "repeat" is no step of its own
    void loopsCostNoExtraStep()
    {
        Simulation simulation(Examples::create("Counter", "NoLock", 2));
        simulation.setOrder(Scheduler::Order::OneByOne, 1);
        while (simulation.next()) {}
        QCOMPARE(simulation.steps(), 2 * 2 * 3);
    }

    void effectsSayWhatHappened()
    {
        Simulation simulation(Examples::create("Counter", "NoLock", 2));
        QVERIFY(simulation.run(0) && simulation.run(0) && simulation.run(0));
        QCOMPARE(simulation.effect(0).reads, QVector<int>{0});
        QVERIFY(simulation.effect(0).writes.isEmpty());
        QCOMPARE(simulation.effect(0).changes, QStringList{"x = 0"});
        QCOMPARE(simulation.effect(1).changes, QStringList{"x = 1"});
        QCOMPARE(simulation.effect(2).writes, QVector<int>{0});
        QCOMPARE(simulation.effect(2).changes, QStringList{"counter = 1"});
        QCOMPARE(simulation.effect(2).thread, 0);

        Simulation locks(Examples::create("Philosophers", "LeftFirst", 2));
        QVERIFY(locks.run(0) && locks.run(0));
        QCOMPARE(locks.effect(1).changes, QStringList{"takes fork 1"});
        QCOMPARE(locks.effect(1).writes, QVector<int>{0});
    }

    // The producer is first: its notify finds nobody, and the consumer sleeps forever
    void aLostWakeupIsNamed()
    {
        Simulation simulation(Examples::create("ProducerConsumer", "NoCheck", 2));
        QStringList said;
        for (int i = 0; i < 5; ++i) {
            QVERIFY(simulation.run(0));
            said << simulation.effect(i).changes;
        }
        QVERIFY(said.contains("puts an item"));
        QVERIFY(said.contains("wakes nobody"));
        QVERIFY(simulation.run(1) && simulation.run(1));
        QCOMPARE(simulation.effect(6).changes, QStringList({"sleeps on changed", "frees mutex"}));
    }

    // A state is lost if no order leads from it to a correct end. Correct versions have none.
    void lostStatesBelongToBrokenVersions()
    {
        forEveryProgram([](const QString &example, const QString &version, const Program &program) {
            const StateGraph graph(program);
            const CheckResult check = Checker::check(program, 0);
            const QByteArray name = (example + "/" + version).toUtf8();
            QVERIFY2(graph.isComplete(), name);
            QCOMPARE(graph.size(), check.states);
            QVERIFY2(!graph.isDoomed(0), name);
            bool anyDoomed = false;
            for (int i = 0; i < graph.size(); ++i) anyDoomed |= graph.isDoomed(i);
            QCOMPARE(anyDoomed, !check.isCorrect());
            for (int i = 0; i < graph.size(); i += 7) {   // every state can be reached in the order it names
                Simulation simulation(program);
                simulation.follow(graph.orderTo(i));
                while (simulation.steps() < graph.orderTo(i).size()) simulation.next();
                QVERIFY2(simulation.state() == graph.state(i), name);
            }
        });
    }

    void theMapShowsWhereItGoesWrong()
    {
        const Program open = Examples::create("Counter", "NoLock", 2);
        const StateGraph openGraph(open);
        const ProgressMap map(open, openGraph, 0, 1);
        QCOMPARE(map.columns(), 7);
        QCOMPARE(map.rows(), 7);
        QCOMPARE(map.labelX(0), QString("x = counter"));
        QCOMPARE(map.labelY(6), QString("done"));
        QCOMPARE(map.cell(0, 0).doomed, 0);
        QVERIFY(map.cell(1, 1).states > 0);                                   // both have read, neither has written:
        QCOMPARE(map.cell(1, 1).doomed, map.cell(1, 1).states);               // one addition is lost, whatever comes
        QVERIFY(map.cell(6, 6).correct > 0 && map.cell(6, 6).doomed > 0);     // the end can be right or wrong

        // With a lock, nobody can be in both critical sections: that part of the map can't be reached
        const Program locked = Examples::create("Counter", "Lock", 2);
        const StateGraph lockedGraph(locked);
        const ProgressMap walls(locked, lockedGraph, 0, 1);
        for (int x = 1; x <= 4; ++x)
            for (int y = 1; y <= 4; ++y) QCOMPARE(walls.cell(x, y).states, 0);
        QVERIFY(walls.cell(0, 0).states > 0 && walls.cell(1, 0).states > 0);

        // The philosophers' deadlock is one corner: both hold their left fork
        const Program table = Examples::create("Philosophers", "LeftFirst", 2);
        const StateGraph tableGraph(table);
        const ProgressMap corner(table, tableGraph, 0, 1);
        QCOMPARE(corner.cell(2, 2).deadlock, 1);
    }

    void locksHaveOneOwner()
    {
        forEveryProgram([](const QString &, const QString &version, const Program &program) {
            for (quint32 seed = 0; seed < 20; ++seed) {
                Simulation simulation(program);
                simulation.setOrder(Scheduler::Order::Random, seed);
                do {
                    for (int object = 0; object < program.objects.size(); ++object) {
                        int holders = 0;
                        for (int t = 0; t < program.threads.size(); ++t) holders += program.holds(simulation.state(), t, object);
                        QVERIFY(holders <= 1 || version == "Shared");
                    }
                } while (simulation.next());
            }
        });
    }

    void sharedLockLetsReadersInTogether()
    {
        QCOMPARE(Checker::check(Examples::create("ReadersWriters", "OneLock", 4), 0).mostInside, 1);
        QCOMPARE(Checker::check(Examples::create("ReadersWriters", "Shared", 4), 0).mostInside, 3);
    }

    void everyOrderComesToAnEnd()
    {
        forEveryProgram([](const QString &, const QString &, const Program &program) {
            for (auto order : {Scheduler::Order::Random, Scheduler::Order::TakeTurns, Scheduler::Order::OneByOne}) {
                Simulation simulation(program);
                simulation.setOrder(order, 5);
                while (simulation.steps() < 5000 && simulation.next()) {}
                QVERIFY(simulation.isOver());
            }
        });
    }

    // One thread after the other hides the mistake, so the order matters
    void oneByOneHidesTheLostUpdate()
    {
        Simulation simulation(Examples::create("Counter", "NoLock", 3));
        simulation.setOrder(Scheduler::Order::OneByOne, 1);
        while (simulation.next()) {}
        QCOMPARE(simulation.verdict().result, Result::Correct);
    }

    void goingBackAndChoosing()
    {
        Simulation simulation(Examples::create("Philosophers", "LeftFirst", 3));
        simulation.setOrder(Scheduler::Order::Random, 3);
        for (int i = 0; i < 6; ++i) simulation.next();
        const State sixth = simulation.state();
        QVERIFY(simulation.back() && simulation.back());
        QCOMPARE(simulation.steps(), 4);
        simulation.next();
        simulation.next();
        QVERIFY(simulation.state() == sixth);
        simulation.goTo(0);
        QVERIFY(!simulation.back());

        // Everyone thinks, everyone takes the left fork: the deadlock by hand
        for (int round = 0; round < 2; ++round)
            for (int t = 0; t < 3; ++t) QVERIFY(simulation.run(t));
        QCOMPARE(simulation.verdict().result, Result::Deadlock);
        QCOMPARE(simulation.program().circle(simulation.state()).size(), 3);
        QVERIFY(!simulation.run(0) && !simulation.next());
        QCOMPARE(simulation.knownSteps(), 6);
    }
};

QTEST_GUILESS_MAIN(TestCore)
#include "tst_core.moc"
