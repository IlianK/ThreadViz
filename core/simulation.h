#pragma once
#include "program.h"
#include "scheduler.h"

#include <QVector>

// One run of a program. It remembers every step, so it can also go back.
class Simulation
{
public:
    explicit Simulation(Program program);

    const Program &program() const { return code; }
    void setOrder(Scheduler::Order order, quint32 seed);
    void follow(const QVector<int> &order);       // runs these threads first, e.g. to show a problem

    bool next();                                  // lets the scheduler choose; false if nothing can run
    bool run(int thread);                         // runs one line of this thread, if it can
    bool back();
    void goTo(int step);                          // a step that was already made
    void restart();                               // the same order again

    int steps() const { return at; }              // made so far
    int knownSteps() const { return int(order.size()); }
    const State &state(int step) const { return states[step]; }
    const State &state() const { return states[at]; }
    int threadOf(int step) const { return order[step]; }   // the one that runs from this step to the next
    const Effect &effect(int step) const { return effects[step]; }   // what that step did
    int lastThread() const { return at > 0 ? order[at - 1] : -1; }
    Program::Verdict verdict() const { return code.verdict(state()); }
    bool isOver() const { return verdict().result != Program::Result::Running; }

private:
    Program code;
    Scheduler::Order kind = Scheduler::Order::Random;
    quint32 seed = 1;
    Scheduler scheduler;
    QVector<int> given;
    std::vector<State> states;
    QVector<int> order;
    QVector<Effect> effects;
    int at = 0;

    void add(int thread);
};
