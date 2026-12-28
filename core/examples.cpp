#include "examples.h"

#include <algorithm>

namespace {
using Kind = SharedObject::Kind;

// --- Lines of code ---------------------------------------------------------

Line title(const QString &text) { return {text, {}, {}, {}, false, -1}; }
Line line(const QString &text, Action run) { return {text, std::move(run), {}, {}, false, -1}; }
Line work(const QString &text) { return line(text, [](Access &) {}); }

Line inside(Line l)
{
    l.inside = true;
    return l;
}

Line backTo(int target, Line l)
{
    l.next = target;
    return l;
}

// Only a heading: the loop itself is run by its last line, see loop()
Line repeat(int times) { return title(QString("  repeat %1 times:").arg(times)); }

// The last line of a loop that starts at the given line
Line loop(int first, int times, Line l)
{
    l.loopTo = first;
    l.loopTimes = times;
    return l;
}

// If the answer is no, goes on with the given line
Line when(const QString &text, Question question, int otherwise)
{
    return line(text, [=](Access &a) { if (!question(a)) a.jump(otherwise); });
}

// Checks again and again, without sleeping
Line spinWhile(const QString &text, Question question, int self)
{
    return line(text, [=](Access &a) { if (question(a)) a.jump(self); });
}

Choice always(int object) { return [object](const Access &) { return object; }; }

Line lock(const QString &text, Choice which)
{
    return {text, [which](Access &a) { a.setOwner(which(a), a.thread()); },
            [which](const Access &a) { return a.owner(which(a)) < 0 && !a.sharedBy(which(a)); }, which, false, -1};
}

Line unlock(const QString &text, Choice which)
{
    return line(text, [which](Access &a) { a.setOwner(which(a), -1); });
}

Line lockShared(const QString &text, int which)
{
    return {text, [which](Access &a) { a.setSharedBy(which, a.sharedBy(which) | 1 << a.thread()); },
            [which](const Access &a) { return a.owner(which) < 0; }, always(which), false, -1};
}

Line unlockShared(const QString &text, int which)
{
    return line(text, [which](Access &a) { a.setSharedBy(which, a.sharedBy(which) & ~(1 << a.thread())); });
}

Line acquire(const QString &text, int semaphore)
{
    return {text, [semaphore](Access &a) { a.set(semaphore, a.value(semaphore) - 1); },
            [semaphore](const Access &a) { return a.value(semaphore) > 0; }, always(semaphore), false, -1};
}

Line release(const QString &text, int semaphore)
{
    return line(text, [semaphore](Access &a) { a.set(semaphore, a.value(semaphore) + 1); });
}

Line waitFor(const QString &text, int condition, int lockToFree)
{
    return line(text, [=](Access &a) { a.sleepOn(condition, lockToFree); });
}

Line notifyOne(const QString &text, int condition) { return line(text, [=](Access &a) { a.wakeOne(condition); }); }
Line notifyAll(const QString &text, int condition) { return line(text, [=](Access &a) { a.wakeAll(condition); }); }

int insideNow(const Program &p, const State &s)
{
    int count = 0;
    for (int t = 0; t < p.threads.size(); ++t) count += p.isInside(s, t);
    return count;
}

// --- Examples --------------------------------------------------------------

Program counter(const QString &version, int threads)
{
    Program p;
    enum { kCounter, kMutex };
    p.objects = {{Kind::Variable, "counter", 0, 0}};
    p.threads.fill(0, threads);
    const Line read = line("    x = counter", [](Access &a) { a.setLocal(0, a.value(kCounter)); });
    const Line add = line("    x = x + 1", [](Access &a) { a.setLocal(0, a.local(0) + 1); });
    const Line write = line("    counter = x", [](Access &a) { a.set(kCounter, a.local(0)); });

    if (version == "Atomic") {
        p.about = "Reading, adding and writing happen as one step that nobody can interrupt.";
        p.roles = {{"Thread", {title("add():"), repeat(2),
                               loop(2, 2, inside(line("    counter.add(1)   // one step",
                                                      [](Access &a) { a.set(kCounter, a.value(kCounter) + 1); })))}, {}}};
    } else if (version == "Lock") {
        p.about = "Only the thread with the lock can use the counter, so nobody can read in between.";
        p.objects << SharedObject{Kind::Lock, "mutex", 0, 0};
        p.roles = {{"Thread", {title("add():"), repeat(2), lock("    lock(mutex)", always(kMutex)), inside(read),
                               inside(add), inside(write), loop(2, 2, unlock("    unlock(mutex)", always(kMutex)))}, {"x"}}};
    } else {
        p.about = "If two threads read the same value, one of the two additions gets lost.";
        p.roles = {{"Thread", {title("add():"), repeat(2), inside(read), inside(add), loop(2, 2, inside(write))}, {"x"}}};
    }
    p.wrongEnd = [threads](const Program &q, const State &s) {
        const int value = q.value(s, kCounter);
        return value == 2 * threads ? QString() : QString("Lost update: the counter is %1 instead of %2").arg(value).arg(2 * threads);
    };
    return p;
}

Program philosophers(const QString &version, int threads)
{
    Program p;
    p.ring = true;
    for (int i = 0; i < threads; ++i) p.objects << SharedObject{Kind::Lock, QString("fork %1").arg(i + 1), 0, 0};
    p.threads.fill(0, threads);
    const Choice left = [](const Access &a) { return a.thread(); };
    const Choice right = [threads](const Access &a) { return (a.thread() + 1) % threads; };
    const Choice lower = [=](const Access &a) { return std::min(left(a), right(a)); };
    const Choice higher = [=](const Access &a) { return std::max(left(a), right(a)); };
    const int table = threads;

    if (version == "Ordered") {
        p.about = "Everyone takes the fork with the lower number first, so they can't wait in a circle.";
        p.roles = {{"Philosopher", {title("philosopher():"), work("  think"), lock("  lock(lower fork)", lower),
                                    lock("  lock(higher fork)", higher), inside(work("  eat")),
                                    unlock("  unlock(higher fork)", higher), unlock("  unlock(lower fork)", lower)}, {}}};
    } else if (version == "Semaphore") {
        p.about = "One less than all may sit at the table, so someone always gets both forks.";
        p.objects << SharedObject{Kind::Semaphore, "seats", threads - 1, 0};
        p.roles = {{"Philosopher", {title("philosopher():"), work("  think"), acquire("  acquire(seats)", table),
                                    lock("  lock(left fork)", left), lock("  lock(right fork)", right),
                                    inside(work("  eat")), unlock("  unlock(right fork)", right),
                                    unlock("  unlock(left fork)", left), release("  release(seats)", table)}, {}}};
    } else {
        p.about = "If everyone takes the left fork at the same time, everyone waits for the right one forever.";
        p.roles = {{"Philosopher", {title("philosopher():"), work("  think"), lock("  lock(left fork)", left),
                                    lock("  lock(right fork)", right), inside(work("  eat")),
                                    unlock("  unlock(right fork)", right), unlock("  unlock(left fork)", left)}, {}}};
    }
    return p;
}

Program readersWriters(const QString &version, int threads)
{
    Program p;
    enum { kA, kB, kLock };
    p.objects = {{Kind::Variable, "a", 0, 0}, {Kind::Variable, "b", 0, 0}};
    p.threads = {1};
    while (p.threads.size() < threads) p.threads << 0;
    p.mapX = 0;   // the writer goes to the right, a reader up
    const Line readA = inside(line("  x = a", [](Access &a) { a.setLocal(0, a.value(kA)); }));
    const Line readB = inside(line("  y = b", [](Access &a) { a.setLocal(1, a.value(kB)); }));
    const Line use = work("  use x and y   // must be equal");
    const Line writeA = inside(line("  a = a + 1", [](Access &a) { a.set(kA, a.value(kA) + 1); }));
    const Line writeB = inside(line("  b = b + 1", [](Access &a) { a.set(kB, a.value(kB) + 1); }));
    int useLine = 4;

    if (version == "NoLock") {
        p.about = "A reader can look in the middle of a change and see a new a with an old b.";
        p.roles = {{"Reader", {title("reader():"), readA, readB, use}, {"x", "y"}},
                   {"Writer", {title("writer():"), writeA, writeB}, {}}};
        useLine = 3;
    } else if (version == "OneLock") {
        p.about = "Correct, but the readers have to wait for each other, although they change nothing.";
        p.objects << SharedObject{Kind::Lock, "mutex", 0, 0};
        const Line take = lock("  lock(mutex)", always(kLock)), give = unlock("  unlock(mutex)", always(kLock));
        p.roles = {{"Reader", {title("reader():"), take, readA, readB, use, give}, {"x", "y"}},
                   {"Writer", {title("writer():"), take, writeA, writeB, give}, {}}};
    } else {
        p.about = "Readers share the lock. A writer needs it alone.";
        p.objects << SharedObject{Kind::Lock, "rwlock", 0, 0};
        p.roles = {{"Reader", {title("reader():"), lockShared("  lockShared(rwlock)", kLock), readA, readB, use,
                               unlockShared("  unlockShared(rwlock)", kLock)}, {"x", "y"}},
                   {"Writer", {title("writer():"), lock("  lock(rwlock)", always(kLock)), writeA, writeB,
                               unlock("  unlock(rwlock)", always(kLock))}, {}}};
    }
    p.mistake = [useLine](const Program &q, const State &s) {
        for (int t = 1; t < q.threads.size(); ++t)
            if (!q.isDone(s, t) && q.lineOf(s, t) == useLine && q.local(s, t, 0) != q.local(s, t, 1))
                return QString("%1 sees x = %2 and y = %3, a mix of old and new")
                    .arg(q.threadName(t)).arg(q.local(s, t, 0)).arg(q.local(s, t, 1));
        return QString();
    };
    return p;
}

// Two threads keep each other out with nothing but shared variables
Program peterson(const QString &version, int)
{
    Program p;
    enum { kFlag, kTurn = 2 };
    p.objects = {{Kind::Variable, "flag[1]", 0, 0}, {Kind::Variable, "flag[2]", 0, 0}};
    p.threads = {0, 0};
    const Question otherWants = [](const Access &a) { return a.value(kFlag + 1 - a.thread()) != 0; };
    const Line raise = line("    flag[me] = 1", [](Access &a) { a.set(kFlag + a.thread(), 1); });
    const Line lower = loop(2, 2, line("    flag[me] = 0", [](Access &a) { a.set(kFlag + a.thread(), 0); }));
    const Line critical = inside(work("    critical section"));
    const QString check = "    while flag[other]: check again";

    if (version == "CheckFirst") {
        p.about = "Both can see that the other one isn't inside, and then both go in.";
        p.roles = {{"Thread", {title("enter():"), repeat(2), spinWhile(check, otherWants, 2), raise, critical, lower}, {}}};
    } else if (version == "SetFirst") {
        p.about = "Never both inside, but if both raise their flag, they wait for each other forever.";
        p.roles = {{"Thread", {title("enter():"), repeat(2), raise, spinWhile(check, otherWants, 3), critical, lower}, {}}};
    } else {
        p.about = "Whoever comes last lets the other one go first. This needs no lock at all.";
        p.objects << SharedObject{Kind::Variable, "turn", 1, 0};
        p.roles = {{"Thread", {title("enter():"), repeat(2), raise,
                               line("    turn = other", [](Access &a) { a.set(kTurn, 2 - a.thread()); }),
                               spinWhile("    while flag[other] and turn == other: check again",
                                         [=](const Access &a) { return otherWants(a) && a.value(kTurn) == 2 - a.thread(); }, 4),
                               critical, lower}, {}}};
    }
    p.mistake = [](const Program &q, const State &s) {
        return insideNow(q, s) < 2 ? QString() : QString("Both threads are in the critical section at the same time");
    };
    return p;
}

// Producers put items into a buffer with one place, consumers take them out
Program producerConsumer(const QString &version, int threads)
{
    Program p;
    enum { kBuffer, kMutex, kChanged, kNotFull = kChanged, kNotEmpty, kPlaces = kChanged, kItems };
    for (int t = 0; t < threads; ++t) p.threads << (t < threads / 2 ? 0 : 1);
    p.mapX = threads - 2;   // two consumers, or a producer and a consumer
    p.mapY = threads - 1;
    p.mistake = [](const Program &q, const State &s) {
        const int items = q.value(s, kBuffer);
        if (items < 0) return QString("A consumer took an item out of an empty buffer");
        return items > 1 ? QString("A producer put an item into a full buffer") : QString();
    };
    const Line take = lock("    lock(mutex)", always(kMutex));
    const Line give = loop(2, 2, unlock("    unlock(mutex)", always(kMutex)));
    const Line put = inside(line("    put an item", [](Access &a) { a.set(kBuffer, a.value(kBuffer) + 1); }));
    const Line get = inside(line("    take an item", [](Access &a) { a.set(kBuffer, a.value(kBuffer) - 1); }));
    p.objects = {{Kind::Buffer, "buffer", 0, 1}, {Kind::Lock, "mutex", 0, 0}};

    if (version == "Semaphores") {
        p.about = "One semaphore counts the free places, the other one the items. Nobody has to check anything.";
        p.objects << SharedObject{Kind::Semaphore, "places", 1, 0} << SharedObject{Kind::Semaphore, "items", 0, 0};
        p.roles = {{"Producer", {title("producer():"), repeat(2), acquire("    acquire(places)", kPlaces), take, put,
                                 unlock("    unlock(mutex)", always(kMutex)), loop(2, 2, release("    release(items)", kItems))}, {}},
                   {"Consumer", {title("consumer():"), repeat(2), acquire("    acquire(items)", kItems), take, get,
                                 unlock("    unlock(mutex)", always(kMutex)), loop(2, 2, release("    release(places)", kPlaces))}, {}}};
        return p;
    }

    const bool two = version == "TwoConditions", all = version == "NotifyAll" || version == "If";
    if (two)
        p.objects << SharedObject{Kind::Condition, "notFull", 0, 0} << SharedObject{Kind::Condition, "notEmpty", 0, 0};
    else
        p.objects << SharedObject{Kind::Condition, "changed", 0, 0};
    const int emptySleep = two ? kNotEmpty : kChanged;
    auto wake = [&](int condition) {
        const QString name = p.objects[condition].name;
        return inside(all ? notifyAll(QString("    notifyAll(%1)").arg(name), condition)
                          : notifyOne(QString("    notify(%1)").arg(name), condition));
    };
    // Waits while the buffer is full (or empty), checking again after waking up unless it says "if"
    auto role = [&](const QString &name, const QString &word, const QString &question, int blocked, int condition,
                    const Line &change, int wakes) {
        const Question mustWait = [=](const Access &a) { return a.value(kBuffer) == blocked; };
        const int awake = word == "if" ? 5 : 3;
        return Role{name, {title(name.toLower() + "():"), repeat(2), take,
                           inside(when("    " + word + " buffer is " + question + ":", mustWait, 5)),
                           inside(backTo(awake, waitFor(QString("      wait(%1)").arg(p.objects[condition].name), condition, kMutex))),
                           change, wake(wakes), give}, {}};
    };
    const QString word = version == "If" ? "if" : "while";
    p.roles = {role("Producer", word, "full", 1, kNotFull, put, emptySleep),
               role("Consumer", word, "empty", 0, emptySleep, get, kNotFull)};

    if (version == "NoCheck") {
        p.about = "The consumer waits without checking. If the producer was faster, its notify wakes nobody.";
        p.roles[1] = Role{"Consumer", {title("consumer():"), repeat(2), take,
                                       inside(waitFor("    wait(changed)", kChanged, kMutex)), get, wake(kChanged), give}, {}};
    } else if (version == "If") {
        p.about = "A thread that wakes up doesn't check again. Someone else may have been faster.";
    } else if (version == "NotifyOne") {
        p.about = "notify() can wake up a thread that can't do anything, while the right one sleeps on.";
    } else if (two) {
        p.about = "Producers and consumers sleep apart, so notify() always wakes up the right kind.";
    } else {
        p.about = "Everyone wakes up and checks again. Correct, but often for nothing.";
    }
    return p;
}

// --- List ------------------------------------------------------------------

struct Example {
    QString key, name, about;
    QVector<int> threads;
    QVector<Examples::Version> versions;
    Program (*create)(const QString &version, int threads);
};

const QVector<Example> &list()
{
    static const QVector<Example> examples = {
        {"Counter", "Shared Counter", "Several threads add to the same variable", {2, 3},
         {{"NoLock", "No lock"}, {"Lock", "With a lock"}, {"Atomic", "Atomic"}}, counter},
        {"ReadersWriters", "Readers–Writer", "One thread changes two values that belong together, the others read them", {2, 3, 4},
         {{"NoLock", "No lock"}, {"OneLock", "One lock for all"}, {"Shared", "Read-write lock"}}, readersWriters},
        {"Philosophers", "Dining Philosophers", "Everyone needs two locks and shares them with the neighbours", {5, 2, 3, 4},
         {{"LeftFirst", "Left fork first"}, {"Ordered", "Lower fork first"}, {"Semaphore", "One seat less"}}, philosophers},
        {"Peterson", "Peterson's Algorithm", "Two threads keep each other out without a lock", {2},
         {{"CheckFirst", "Check, then set"}, {"SetFirst", "Set, then check"}, {"Peterson", "Peterson"}}, peterson},
        {"ProducerConsumer", "Producer–Consumer", "Threads hand over items through a buffer with one place", {4, 2},
         {{"NoCheck", "Wait without checking"}, {"If", "if, notifyAll"}, {"NotifyOne", "while, notify"},
          {"NotifyAll", "while, notifyAll"}, {"TwoConditions", "Two conditions"}, {"Semaphores", "Two semaphores"}},
         producerConsumer},
    };
    return examples;
}

const Example &find(const QString &key)
{
    for (const Example &e : list())
        if (e.key == key) return e;
    return list().first();
}
}

QStringList Examples::keys()
{
    QStringList result;
    for (const Example &e : list()) result << e.key;
    return result;
}

QString Examples::displayName(const QString &example) { return find(example).name; }
QString Examples::about(const QString &example) { return find(example).about; }
QVector<int> Examples::threadCounts(const QString &example) { return find(example).threads; }
QVector<Examples::Version> Examples::versions(const QString &example) { return find(example).versions; }

Program Examples::create(const QString &example, const QString &version, int threads)
{
    const Example &e = find(example);
    Program p = e.create(version, threads);
    p.key = version;
    for (const Version &v : e.versions)
        if (v.key == version) p.name = v.name;
    return p;
}
