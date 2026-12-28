#pragma once
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>
#include <vector>

// Everything that can change while a program runs, as small numbers. Equal states are the same situation.
using State = std::vector<signed char>;

class Program;

// Something the threads share
struct SharedObject {
    enum class Kind { Variable, Lock, Semaphore, Buffer, Condition };
    Kind kind;
    QString name;
    int initial = 0;
    int size = 0;   // places in a buffer
};

// What a line of code can do: it belongs to one thread and changes the state
class Access
{
public:
    Access(const Program &program, State &state, int thread) : program(program), state(state), me(thread) {}
    void record(QVector<int> *readLog, QVector<int> *writeLog, QVector<int> *localLog)
    {
        reads = readLog;
        writes = writeLog;
        locals = localLog;
    }

    int thread() const { return me; }
    int value(int object) const;
    void set(int object, int value);
    int local(int index) const;
    void setLocal(int index, int value);
    void jump(int line) { target = line; }   // otherwise the next line follows

    int owner(int lock) const;        // the thread that holds it alone, or -1
    int sharedBy(int lock) const;     // one bit for every thread that holds it together with others
    void setOwner(int lock, int thread);
    void setSharedBy(int lock, int threads);

    void sleepOn(int condition, int lock);
    void wakeOne(int condition);
    void wakeAll(int condition);

private:
    friend class Program;
    const Program &program;
    State &state;
    int me;
    int target = -1;
    QVector<int> *reads = nullptr;    // the shared objects that the line looks at
    QVector<int> *writes = nullptr;   // and the ones it changes
    QVector<int> *locals = nullptr;   // the thread's own variables that it sets
    void read(int object) const;
    void wrote(int object);
};

using Action = std::function<void(Access &)>;
using Question = std::function<bool(const Access &)>;
using Choice = std::function<int(const Access &)>;

// One line of code runs as one step that nobody can interrupt
struct Line {
    QString text;
    Action run;               // empty for lines that only give a name, like "reader():"
    Question ready;           // empty = can always run
    Choice waitsFor;          // the object that decides whether it's ready
    bool inside = false;      // part of the critical section
    int next = -1;            // the line that follows, if it isn't the one below
    int loopTo = -1;          // the last line of a loop: goes back to this line ...
    int loopTimes = 0;        // ... until the loop has run this many times
};

// What one step did: what it looked at and changed, in words
struct Effect {
    int thread = -1;
    int line = -1;
    QVector<int> reads, writes;   // shared objects
    QStringList changes;          // like "x = 1" or "takes mutex"
};

// Threads with the same role run the same code
struct Role {
    QString name;
    QVector<Line> lines;
    QStringList locals;   // names of the thread's own variables, to show them
};

class Program
{
public:
    static constexpr int kLocals = 3;   // the last one counts rounds and is never shown

    enum class Status {
        Ready,
        Spinning,   // can run, but only checks the same thing again
        Waiting,    // for a lock or a semaphore
        Asleep,     // until another thread wakes it up
        Done
    };

    enum class Result { Running, Correct, Wrong, Deadlock };
    struct Verdict {
        Result result = Result::Running;
        QString text;
    };

    QString key, name, about;
    QVector<SharedObject> objects;
    QVector<Role> roles;
    QVector<int> threads;                                    // the role of every thread
    bool ring = false;                                       // threads sit around a table
    int mapX = 0, mapY = 1;                                  // the two threads that the map shows first
    std::function<QString(const Program &, const State &)> mistake;   // what is wrong right now, or empty
    std::function<QString(const Program &, const State &)> wrongEnd;  // what is wrong once all are done, or empty

    static constexpr int kDonePosition = 10000;

    State start() const;
    State step(const State &state, int thread, Effect *effect = nullptr) const;   // only for threads that can run
    QStringList changes(const State &before, const State &after, int thread, const QVector<int> &setLocals = {},
                        const QVector<int> &written = {}) const;
    int position(const State &state, int thread) const;     // how far it is: its line, counted over every round

    QString threadName(int thread) const;
    const Role &roleOf(int thread) const { return roles[threads[thread]]; }
    int lineOf(const State &state, int thread) const;        // the next one to run
    bool isDone(const State &state, int thread) const;
    bool canRun(const State &state, int thread) const;
    bool isInside(const State &state, int thread) const;     // in the critical section, and not asleep there
    Status status(const State &state, int thread) const;
    int waitsFor(const State &state, int thread) const;      // an object, or -1
    bool holds(const State &state, int thread, int object) const;
    int value(const State &state, int object) const;
    int local(const State &state, int thread, int index) const;
    QVector<int> runnable(const State &state) const;
    QVector<int> sleepers(const State &state, int condition) const;   // in the order they fell asleep
    QVector<int> circle(const State &state) const;           // threads that wait for each other in a circle
    Verdict verdict(const State &state) const;

private:
    friend class Access;
    int slotOf(int object) const;
    int threadSlot(int thread) const;
    bool isFree(const State &state, int lock) const;
    int lockOfWait(const State &state, int thread) const;
    static int after(const Line &line, int number) { return line.next >= 0 ? line.next : number + 1; }
};
