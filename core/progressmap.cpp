#include "progressmap.h"

#include <algorithm>

ProgressMap::ProgressMap(const Program &program, const StateGraph &graph, int threadX, int threadY)
    : program(&program)
    , xThread(threadX)
    , yThread(threadY)
{
    for (int i = 0; i < graph.size(); ++i) {
        const int x = program.position(graph.state(i), xThread), y = program.position(graph.state(i), yThread);
        if (!xs.contains(x)) xs << x;
        if (!ys.contains(y)) ys << y;
    }
    std::sort(xs.begin(), xs.end());
    std::sort(ys.begin(), ys.end());
    cells.resize(columns() * rows());

    for (int i = 0; i < graph.size(); ++i) {   // breadth first, so the first state found is a quickest one
        const QPoint at = pointOf(graph.state(i));
        Cell &c = cells[at.y() * columns() + at.x()];
        if (c.first < 0) c.first = i;
        ++c.states;
        c.doomed += graph.isDoomed(i);
        c.wrong += graph.result(i) == Program::Result::Wrong;
        c.deadlock += graph.result(i) == Program::Result::Deadlock;
        c.correct += graph.result(i) == Program::Result::Correct;
    }
}

QPoint ProgressMap::pointOf(const State &state) const
{
    const int x = int(xs.indexOf(program->position(state, xThread))), y = int(ys.indexOf(program->position(state, yThread)));
    return x < 0 || y < 0 ? QPoint(-1, -1) : QPoint(x, y);
}

int ProgressMap::lineOf(int thread, int position) const
{
    if (position >= Program::kDonePosition) return -1;
    return position % int(program->roleOf(thread).lines.size());
}

QString ProgressMap::labelOf(int thread, int position) const
{
    const int line = lineOf(thread, position);
    if (line < 0) return "done";
    return program->roleOf(thread).lines[line].text.section("//", 0, 0).trimmed();
}
