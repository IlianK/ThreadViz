#pragma once
#include "program.h"

#include <QVector>
#include <unordered_map>
#include <string_view>

struct HashState {
    size_t operator()(const State &s) const
    {
        return std::hash<std::string_view>()({reinterpret_cast<const char *>(s.data()), s.size()});
    }
};

// Every state that a program can get into, in any order, and how they hang together.
// It knows from which states the program can still end correctly.
class StateGraph
{
public:
    explicit StateGraph(const Program &program, int maxStates = 300000);

    bool isComplete() const { return complete; }
    int size() const { return int(states.size()); }
    const State &state(int index) const { return *states[size_t(index)]; }
    int find(const State &state) const;                       // -1 if it was never reached
    Program::Result result(int index) const { return results[size_t(index)]; }

    // No order at all leads from here to a correct end. Only known if the graph is complete.
    bool isDoomed(int index) const { return complete && !canEndWell[size_t(index)]; }
    bool isDoomed(const State &s) const;

    QVector<int> orderTo(int index) const;                    // a shortest way from the start: who runs at each step

private:
    bool complete = true;
    std::unordered_map<State, int, HashState> known;
    std::vector<const State *> states;
    std::vector<Program::Result> results;
    std::vector<int> from, thread;                            // the first way to each state, breadth first
    std::vector<bool> canEndWell;
};
