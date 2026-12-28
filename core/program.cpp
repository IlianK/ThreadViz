#include "program.h"

#include <algorithm>

namespace {
// What is stored for every thread, in this order
enum { kLine, kAsleepOn, kWakesWith, kFirstLocal, kThreadSize = kFirstLocal + Program::kLocals };
}

// --- Where things are in a state -------------------------------------------

// Locks need two numbers: who holds it alone, and who shares it. Conditions keep a queue of threads.
int Program::slotOf(int object) const
{
    int slot = 0;
    for (int i = 0; i < object; ++i) {
        if (objects[i].kind == SharedObject::Kind::Lock)
            slot += 2;
        else
            slot += objects[i].kind == SharedObject::Kind::Condition ? int(threads.size()) : 1;
    }
    return slot;
}

int Program::threadSlot(int thread) const { return slotOf(int(objects.size())) + thread * kThreadSize; }

State Program::start() const
{
    State state(size_t(threadSlot(int(threads.size()))), 0);
    for (int i = 0; i < objects.size(); ++i)
        if (objects[i].kind != SharedObject::Kind::Lock && objects[i].kind != SharedObject::Kind::Condition)
            state[slotOf(i)] = char(objects[i].initial);
    for (int t = 0; t < threads.size(); ++t) {   // the first line that does something; line 0 is the name
        const QVector<Line> &lines = roleOf(t).lines;
        int first = 1;
        while (first + 1 < lines.size() && !lines[first].run) ++first;
        state[threadSlot(t) + kLine] = char(first);
    }
    return state;
}

// --- Access ----------------------------------------------------------------

void Access::read(int object) const
{
    if (reads && !reads->contains(object)) reads->append(object);
}

void Access::wrote(int object)
{
    if (writes && !writes->contains(object)) writes->append(object);
}

int Access::value(int object) const
{
    read(object);
    return state[program.slotOf(object)];
}

void Access::set(int object, int value)
{
    wrote(object);
    state[program.slotOf(object)] = char(value);
}
int Access::local(int index) const { return state[program.threadSlot(me) + kFirstLocal + index]; }
void Access::setLocal(int index, int value)
{
    if (locals && !locals->contains(index)) locals->append(index);
    state[program.threadSlot(me) + kFirstLocal + index] = char(value);
}
int Access::owner(int lock) const { return state[program.slotOf(lock)] - 1; }
int Access::sharedBy(int lock) const { return state[program.slotOf(lock) + 1]; }
void Access::setOwner(int lock, int thread)
{
    wrote(lock);
    state[program.slotOf(lock)] = char(thread + 1);
}

void Access::setSharedBy(int lock, int threads)
{
    wrote(lock);
    state[program.slotOf(lock) + 1] = char(threads);
}

void Access::sleepOn(int condition, int lock)
{
    wrote(condition);
    const int queue = program.slotOf(condition), slot = program.threadSlot(me);
    for (int i = 0; i < program.threads.size(); ++i) {
        if (state[queue + i]) continue;
        state[queue + i] = char(me + 1);
        break;
    }
    state[slot + kAsleepOn] = char(condition + 1);
    state[slot + kWakesWith] = char(lock + 1);
    setOwner(lock, -1);
}

// The one that has slept longest. It can go on once it has the lock again.
void Access::wakeOne(int condition)
{
    wrote(condition);
    const int queue = program.slotOf(condition), count = int(program.threads.size());
    if (!state[queue]) return;
    state[program.threadSlot(state[queue] - 1) + kAsleepOn] = 0;
    for (int i = 0; i < count; ++i)
        state[queue + i] = i + 1 < count ? state[queue + i + 1] : 0;
}

void Access::wakeAll(int condition)
{
    while (state[program.slotOf(condition)]) wakeOne(condition);
}

// --- Running ---------------------------------------------------------------

State Program::step(const State &before, int thread, Effect *effect) const
{
    State state = before;
    const int slot = threadSlot(thread);
    const int number = state[slot + kLine];
    const Line &line = roleOf(thread).lines[number];
    Access access(*this, state, thread);
    QVector<int> setLocals;
    if (effect) {
        *effect = Effect{thread, number, {}, {}, {}};
        access.record(&effect->reads, &effect->writes, &setLocals);
    }

    if (state[slot + kWakesWith]) {   // woken up: take the lock back and go on
        access.setOwner(state[slot + kWakesWith] - 1, thread);
        state[slot + kWakesWith] = 0;
        state[slot + kLine] = char(after(line, number));
    } else {
        line.run(access);
        if (!state[slot + kAsleepOn]) {
            int next = after(line, number);
            if (access.target >= 0) {
                next = access.target;
            } else if (line.loopTo >= 0) {   // the end of a loop: once more, or on to the line after it
                const int round = access.local(kLocals - 1) + 1;
                if (round < line.loopTimes) {
                    access.setLocal(kLocals - 1, round);
                    next = line.loopTo;
                } else {
                    next = number + 1;
                }
            }
            state[slot + kLine] = char(next);
            if (isDone(state, thread))
                for (int i = 0; i < kLocals; ++i) access.setLocal(i, 0);
        }
    }
    if (effect) effect->changes = changes(before, state, thread, setLocals, effect->writes);
    return state;
}

// In words, what a step of this thread changed
QStringList Program::changes(const State &before, const State &after, int thread, const QVector<int> &setLocals,
                             const QVector<int> &written) const
{
    using Kind = SharedObject::Kind;
    QStringList list;
    const QStringList &locals = roleOf(thread).locals;
    for (int i = 0; !isDone(after, thread) && i < locals.size(); ++i)
        if (local(before, thread, i) != local(after, thread, i) || setLocals.contains(i))
            list << QString("%1 = %2").arg(locals[i]).arg(local(after, thread, i));

    bool woke = false, notified = false;
    for (int o = 0; o < objects.size(); ++o) {
        const SharedObject &object = objects[o];
        const int was = value(before, o), now = value(after, o);
        switch (object.kind) {
        case Kind::Variable:
            if (was != now || written.contains(o)) list << QString("%1 = %2").arg(object.name).arg(now);
            break;
        case Kind::Semaphore:
            if (now < was) list << QString("takes one of %1 (%2 left)").arg(object.name).arg(now);
            if (now > was) list << QString("gives back one of %1").arg(object.name);
            break;
        case Kind::Buffer:
            if (now > was) list << (now > object.size ? QString("puts an item, but it's full") : QString("puts an item"));
            if (now < was) list << (now < 0 ? QString("takes an item that isn't there") : QString("takes an item"));
            break;
        case Kind::Lock: {
            const bool had = holds(before, thread, o), has = holds(after, thread, o);
            const bool shared = after[slotOf(o) + 1] >> thread & 1 || before[slotOf(o) + 1] >> thread & 1;
            if (!had && has) list << (shared ? "shares " : "takes ") + object.name;
            if (had && !has) list << (shared ? "leaves " : "frees ") + object.name;
            break;
        }
        case Kind::Condition:
            for (int i = 0; i < threads.size(); ++i)
                notified |= before[slotOf(o) + i] != after[slotOf(o) + i];
            break;
        }
    }
    const int asleepOn = after[threadSlot(thread) + kAsleepOn] - 1;
    if (asleepOn >= 0 && !before[threadSlot(thread) + kAsleepOn]) list.prepend("sleeps on " + objects[asleepOn].name);
    for (int t = 0; t < threads.size(); ++t) {
        if (t == thread || !before[threadSlot(t) + kAsleepOn] || after[threadSlot(t) + kAsleepOn]) continue;
        list << "wakes " + threadName(t);
        woke = true;
    }
    const Line &line = roleOf(thread).lines[lineOf(before, thread)];
    if (!woke && asleepOn < 0 && (notified || line.text.contains("notify"))) list << "wakes nobody";
    if (list.isEmpty() && before == after) list << "checks again";
    return list;
}

int Program::position(const State &state, int thread) const
{
    if (isDone(state, thread)) return kDonePosition;
    return local(state, thread, kLocals - 1) * int(roleOf(thread).lines.size()) + lineOf(state, thread);
}

QString Program::threadName(int thread) const
{
    const int role = threads[thread];
    int number = 1;
    for (int t = 0; t < thread; ++t) number += threads[t] == role;
    return threads.count(role) > 1 ? QString("%1 %2").arg(roles[role].name).arg(number) : roles[role].name;
}

int Program::lineOf(const State &state, int thread) const { return state[threadSlot(thread) + kLine]; }
bool Program::isDone(const State &state, int thread) const { return lineOf(state, thread) >= roleOf(thread).lines.size(); }

bool Program::isFree(const State &state, int lock) const { return !state[slotOf(lock)] && !state[slotOf(lock) + 1]; }
int Program::lockOfWait(const State &state, int thread) const { return state[threadSlot(thread) + kWakesWith] - 1; }

bool Program::canRun(const State &state, int thread) const
{
    if (isDone(state, thread) || state[threadSlot(thread) + kAsleepOn]) return false;
    if (lockOfWait(state, thread) >= 0) return isFree(state, lockOfWait(state, thread));
    const Line &line = roleOf(thread).lines[lineOf(state, thread)];
    return !line.ready || line.ready(Access(*this, const_cast<State &>(state), thread));
}

bool Program::isInside(const State &state, int thread) const
{
    return !isDone(state, thread) && lockOfWait(state, thread) < 0 && roleOf(thread).lines[lineOf(state, thread)].inside;
}

Program::Status Program::status(const State &state, int thread) const
{
    if (isDone(state, thread)) return Status::Done;
    if (state[threadSlot(thread) + kAsleepOn]) return Status::Asleep;
    if (!canRun(state, thread)) return Status::Waiting;
    return step(state, thread) == state ? Status::Spinning : Status::Ready;
}

int Program::waitsFor(const State &state, int thread) const
{
    if (isDone(state, thread)) return -1;
    if (const int condition = state[threadSlot(thread) + kAsleepOn]) return condition - 1;
    if (canRun(state, thread)) return -1;
    if (lockOfWait(state, thread) >= 0) return lockOfWait(state, thread);
    return roleOf(thread).lines[lineOf(state, thread)].waitsFor(Access(*this, const_cast<State &>(state), thread));
}

bool Program::holds(const State &state, int thread, int object) const
{
    if (objects[object].kind != SharedObject::Kind::Lock) return false;
    const int slot = slotOf(object);
    return state[slot] == thread + 1 || (state[slot + 1] >> thread & 1);
}

int Program::value(const State &state, int object) const { return state[slotOf(object)]; }
int Program::local(const State &state, int thread, int index) const { return state[threadSlot(thread) + kFirstLocal + index]; }

QVector<int> Program::runnable(const State &state) const
{
    QVector<int> list;
    for (int t = 0; t < threads.size(); ++t)
        if (canRun(state, t)) list << t;
    return list;
}

QVector<int> Program::sleepers(const State &state, int condition) const
{
    QVector<int> list;
    for (int i = 0; i < threads.size() && state[slotOf(condition) + i]; ++i) list << state[slotOf(condition) + i] - 1;
    return list;
}

// --- What is going on ------------------------------------------------------

QVector<int> Program::circle(const State &state) const
{
    for (int first = 0; first < threads.size(); ++first) {
        QVector<int> path;
        int thread = first;
        while (thread >= 0 && !path.contains(thread)) {
            path << thread;
            const int object = status(state, thread) == Status::Waiting ? waitsFor(state, thread) : -1;
            thread = -1;
            for (int t = 0; object >= 0 && t < threads.size(); ++t)
                if (holds(state, t, object)) thread = t;
        }
        if (thread == first) return path;
    }
    return {};
}

Program::Verdict Program::verdict(const State &state) const
{
    if (mistake) {
        const QString text = mistake(*this, state);
        if (!text.isEmpty()) return {Result::Wrong, text};
    }
    bool allDone = true, anyCanRun = false, anyMoves = false;
    QStringList asleep;
    for (int t = 0; t < threads.size(); ++t) {
        const Status s = status(state, t);
        allDone &= s == Status::Done;
        anyCanRun |= s == Status::Ready || s == Status::Spinning;
        anyMoves |= s == Status::Ready;
        if (s == Status::Asleep) asleep << threadName(t);
    }
    if (allDone) {
        const QString text = wrongEnd ? wrongEnd(*this, state) : QString();
        return text.isEmpty() ? Verdict{Result::Correct, "All threads finished, and the result is correct"}
                              : Verdict{Result::Wrong, text};
    }
    if (anyMoves) return {};
    if (anyCanRun) return {Result::Deadlock, "Deadlock: the threads keep checking, but nothing can change any more"};
    if (!circle(state).isEmpty())
        return {Result::Deadlock, "Deadlock: every thread in the circle waits for a lock that the next one holds"};
    if (asleep.isEmpty()) return {Result::Deadlock, "Deadlock: every thread waits, and nobody can go on"};
    if (asleep.size() == 1)
        return {Result::Deadlock, QString("Deadlock: %1 is asleep, and nobody is left to wake it up").arg(asleep.first())};
    return {Result::Deadlock, QString("Deadlock: %1 threads are asleep, and nobody is left to wake them up").arg(asleep.size())};
}
