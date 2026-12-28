#include "checker.h"
#include "scheduler.h"
#include "stategraph.h"

#include <algorithm>
#include <unordered_map>

// Breadth first, so the first way to a state is also a shortest one
CheckResult Checker::check(const Program &program, int randomRuns, int maxStates)
{
    struct Node {
        const State *state;
        int from;
        int thread;
    };
    CheckResult check;
    std::unordered_map<State, int, HashState> known;
    std::vector<Node> nodes;
    auto add = [&](const State &state, int from, int thread) {
        const auto entry = known.emplace(state, int(nodes.size()));
        if (entry.second) nodes.push_back({&entry.first->first, from, thread});
    };

    add(program.start(), -1, -1);
    for (int i = 0; i < int(nodes.size()); ++i) {
        if (int(nodes.size()) > maxStates) {
            check.complete = false;
            break;
        }
        const State &state = *nodes[i].state;
        int inside = 0;
        for (int t = 0; t < program.threads.size(); ++t) inside += program.isInside(state, t);
        check.mostInside = std::max(check.mostInside, inside);

        const Program::Verdict verdict = program.verdict(state);
        if (verdict.result == Program::Result::Running) {
            for (int t : program.runnable(state)) add(program.step(state, t), i, t);
            continue;
        }
        if (verdict.result == Program::Result::Correct) {
            check.canFinish = true;
            continue;
        }
        const bool isKnown = std::any_of(check.problems.cbegin(), check.problems.cend(),
                                         [&](const CheckResult::Problem &p) { return p.result == verdict.result; });
        if (isKnown) continue;
        QVector<int> order;
        for (int n = i; nodes[n].from >= 0; n = nodes[n].from) order.prepend(nodes[n].thread);
        check.problems.append({verdict.result, verdict.text, order});
    }
    check.states = int(nodes.size());

    for (int run = 0; run < randomRuns; ++run) {
        Scheduler scheduler(Scheduler::Order::Random, quint32(run));
        State state = program.start();
        Program::Verdict verdict = program.verdict(state);
        while (verdict.result == Program::Result::Running) {
            state = program.step(state, scheduler.next(program, state));
            verdict = program.verdict(state);
        }
        ++check.runs;
        check.correctRuns += verdict.result == Program::Result::Correct;
        check.wrongRuns += verdict.result == Program::Result::Wrong;
        check.deadlockRuns += verdict.result == Program::Result::Deadlock;
    }
    return check;
}
