#include "scheduler.h"

int Scheduler::next(const Program &program, const State &current)
{
    const QVector<int> choices = program.runnable(current);
    if (choices.isEmpty()) return -1;

    if (order == Order::Random) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        if (!state) state = 1;
        return last = choices[int(state % quint32(choices.size()))];
    }
    // A thread that only checks again would block everyone else forever
    if (order == Order::OneByOne && choices.contains(last) && program.status(current, last) == Program::Status::Ready)
        return last;
    for (int t : choices)
        if (t > last) return last = t;
    return last = choices.first();
}
