#pragma once
#include "program.h"

#include <QVector>

// Decides which thread runs next, like the operating system does
class Scheduler
{
public:
    enum class Order {
        Random,
        TakeTurns,    // one line each
        OneByOne      // each thread runs until it has to wait
    };

    explicit Scheduler(Order order = Order::Random, quint32 seed = 1) : order(order), state(seed * 2654435761u + 1) {}

    int next(const Program &program, const State &current);   // -1 if no thread can run

private:
    Order order;
    quint32 state;
    int last = -1;
};
