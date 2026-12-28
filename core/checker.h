#pragma once
#include "program.h"

#include <QVector>

// Tries every order in which the threads can run, and a number of random ones
struct CheckResult {
    struct Problem {
        Program::Result result;
        QString text;
        QVector<int> order;   // the shortest way there: which thread runs at each step
    };
    bool complete = true;              // false if there were too many states
    int states = 0;
    int mostInside = 0;                // threads in the critical section at the same time
    bool canFinish = false;            // at least one order ends correctly
    QVector<Problem> problems;         // the shortest one of each kind

    int runs = 0;                      // random orders, and how they ended
    int correctRuns = 0, wrongRuns = 0, deadlockRuns = 0;

    bool isCorrect() const { return complete && problems.isEmpty(); }
};

namespace Checker {
CheckResult check(const Program &program, int randomRuns = 1000, int maxStates = 1000000);
}
