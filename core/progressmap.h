#pragma once
#include "stategraph.h"

#include <QPoint>
#include <QVector>

// The progress graph of two threads: one goes to the right, the other one up.
// Every point is how far both have come; every order of the program is a path through it.
// Other threads may run as well, without moving the point.
class ProgressMap
{
public:
    // What can be the case at one point, counted over every state there
    struct Cell {
        int states = 0;
        int doomed = 0;     // states from which no order ends correctly
        int wrong = 0;      // states where a mistake has just happened
        int deadlock = 0;   // states where nothing can go on
        int correct = 0;    // correct ends
        int first = -1;     // the state there that is quickest to reach
    };

    ProgressMap(const Program &program, const StateGraph &graph, int threadX, int threadY);

    int threadX() const { return xThread; }
    int threadY() const { return yThread; }
    int columns() const { return int(xs.size()); }
    int rows() const { return int(ys.size()); }
    const Cell &cell(int x, int y) const { return cells[y * columns() + x]; }
    QPoint pointOf(const State &state) const;              // (-1, -1) if it isn't on the map

    // The line that the thread runs next at this place on its axis; -1 when it's done
    int lineAtX(int x) const { return lineOf(xThread, xs.value(x)); }
    int lineAtY(int y) const { return lineOf(yThread, ys.value(y)); }
    QString labelX(int x) const { return labelOf(xThread, xs.value(x)); }
    QString labelY(int y) const { return labelOf(yThread, ys.value(y)); }

private:
    const Program *program;
    int xThread, yThread;
    QVector<int> xs, ys;   // the positions that occur, in order
    QVector<Cell> cells;

    int lineOf(int thread, int position) const;
    QString labelOf(int thread, int position) const;
};
