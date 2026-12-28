#include "stategraph.h"

StateGraph::StateGraph(const Program &program, int maxStates)
{
    std::vector<std::vector<int>> before;   // where each state can be reached from
    auto add = [&](const State &s, int previous, int who) {
        const auto entry = known.emplace(s, int(states.size()));
        if (entry.second) {
            states.push_back(&entry.first->first);
            from.push_back(previous);
            thread.push_back(who);
            before.emplace_back();
        }
        if (previous >= 0) before[size_t(entry.first->second)].push_back(previous);
    };

    add(program.start(), -1, -1);
    for (size_t i = 0; i < states.size(); ++i) {
        if (int(states.size()) > maxStates) {
            complete = false;
            break;
        }
        const State current = *states[i];
        results.push_back(program.verdict(current).result);
        if (results.back() != Program::Result::Running) continue;
        for (int t : program.runnable(current)) add(program.step(current, t), int(i), t);
    }
    while (results.size() < states.size()) results.push_back(Program::Result::Running);

    // Backwards from every correct end
    canEndWell.assign(states.size(), false);
    std::vector<int> todo;
    for (size_t i = 0; i < states.size(); ++i)
        if (results[i] == Program::Result::Correct) {
            canEndWell[i] = true;
            todo.push_back(int(i));
        }
    while (!todo.empty()) {
        const int i = todo.back();
        todo.pop_back();
        for (int b : before[size_t(i)]) {
            if (canEndWell[size_t(b)]) continue;
            canEndWell[size_t(b)] = true;
            todo.push_back(b);
        }
    }
}

int StateGraph::find(const State &s) const
{
    const auto it = known.find(s);
    return it == known.end() ? -1 : it->second;
}

bool StateGraph::isDoomed(const State &s) const
{
    const int index = find(s);
    return index >= 0 && isDoomed(index);
}

QVector<int> StateGraph::orderTo(int index) const
{
    QVector<int> order;
    for (int i = index; i >= 0 && from[size_t(i)] >= 0; i = from[size_t(i)]) order.prepend(thread[size_t(i)]);
    return order;
}
