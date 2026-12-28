#include "simulation.h"

Simulation::Simulation(Program program)
    : code(std::move(program))
    , states{code.start()}
{
}

void Simulation::setOrder(Scheduler::Order newKind, quint32 newSeed)
{
    kind = newKind;
    seed = newSeed;
    given.clear();
    restart();
}

void Simulation::follow(const QVector<int> &newOrder)
{
    given = newOrder;
    restart();
}

void Simulation::restart()
{
    scheduler = Scheduler(kind, seed);
    states.resize(1);
    order.clear();
    effects.clear();
    at = 0;
}

void Simulation::add(int thread)
{
    Effect effect;
    states.push_back(code.step(state(), thread, &effect));
    order << thread;
    effects << effect;
    ++at;
}

bool Simulation::next()
{
    if (isOver()) return false;
    if (at < knownSteps()) {
        ++at;
        return true;
    }
    add(at < given.size() ? given[at] : scheduler.next(code, state()));
    return true;
}

// Choosing a thread starts a new order from here; the old steps after it are forgotten
bool Simulation::run(int thread)
{
    if (isOver() || !code.canRun(state(), thread)) return false;
    states.resize(size_t(at) + 1);
    order.resize(at);
    effects.resize(at);
    add(thread);
    return true;
}

bool Simulation::back()
{
    if (at == 0) return false;
    --at;
    return true;
}

void Simulation::goTo(int step) { at = qBound(0, step, knownSteps()); }
