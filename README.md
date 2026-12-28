# ThreadViz

A desktop app (Qt Widgets, C++17) that shows how threads, locks and deadlocks work. It runs small concurrent programs one line at a time, so you can see who holds which lock, who waits for whom, and why a program that usually works sometimes doesn't. It also knows every order the threads can run in, so it can show you on a map where a run goes wrong, and from which step on it can't be saved any more.

![Two threads add to a counter without a lock: the map shows the path of this run, the steps show who read and wrote what](docs/images/lost-update.png)


## Programs

| Program | What it shows | Versions |
|---|---|---|
| **Shared Counter** | lost updates | no lock, with a lock, atomic |
| **Readers–Writer** | half-finished changes | no lock, one lock for all, read-write lock |
| **Dining Philosophers** | deadlock | left fork first, lower fork first, one seat less |
| **Peterson's Algorithm** | mutual exclusion without a lock | check then set, set then check, Peterson |
| **Producer–Consumer** | condition variables, lost wakeups | wait without checking, if, notify, notifyAll, two conditions, two semaphores |

With three or more philosophers they sit at a round table, and the arrows show who waits for whose fork.

![Five philosophers in a deadlock: each one holds a fork and waits for the next](docs/images/deadlock.png)

## The map

The map is a progress graph: each column is a line of the first thread, each row a line of the second one. A step of the first thread moves right, a step of the second one moves up, so the run is a path from the bottom left to the top right. With more than two threads, pick the two that are shown; the others run too, without moving the point.

The colour of a place comes from every state the program can be in there. When the path enters a dark red place, the run is lost, even though nothing has gone wrong yet. Below, the producer took the lock first, so its notify will wake nobody, and the consumer will sleep forever.

![A lost wakeup: after the first step, the run can't end correctly any more](docs/images/lost-wakeup.png)

## Compare all

Running a program a thousand times doesn't prove that it's correct. With two philosophers, the left-fork version gets stuck in only about 38% of the random runs. So the app also visits every state that the program can get into, whatever the order. If one of them is wrong, **Show it** plays the shortest way there.

![Three versions of the dining philosophers, each with its map: only the first one can deadlock](docs/images/compare-all.png)

## Break it

You decide who runs next, and the map stays dark except for the places you have been. Make the program go wrong in as few steps as you can; the app tells you the shortest way and keeps your best score. **Give up** shows the shortest way, or that there is none.

![Peterson's algorithm, broken in four steps](docs/images/break-it.png)

## Build and run

Requires CMake and Qt 6 (Widgets), tested with Qt 6.4. The code is also written for Qt 5.15, but not tested with it. On Ubuntu / Pop!_OS:

```bash
sudo apt install cmake g++ qt6-base-dev libqt6svg6
```

```bash
cmake -S . -B build/Release -DCMAKE_BUILD_TYPE=Release
cmake --build build/Release -j
./build/Release/ThreadViz
```

## Tests

```bash
ctest --test-dir build/Release --output-on-failure
```

They check every order of every program: the broken versions fail the way they're meant to, and the correct ones never do. A second test clicks through the window to make sure that it doesn't crash.

## How it works

The threads are simulated, so every run can be repeated and taken back. Each line of pseudocode is one step that nobody can interrupt. Real processors and compilers can also reorder reads and writes, which ThreadViz doesn't show. Peterson's algorithm, for example, needs atomic variables in real code.

All shared values and the position of every thread together form one state. The check starts at the beginning and follows every thread that can run, until there are no new states. Then it searches backwards from every state that ended correctly: whatever it doesn't reach can't end well any more. The map groups the states by the line each of its two threads is on.

To add a program, describe its shared objects and its lines in `core/examples.cpp` and add it to the list there. For a button in the sidebar, add it to `kGroups` in `mainwindow.cpp`.


## License

ThreadViz is free software, licensed under the
[GNU General Public License v3.0](LICENSE). You may use, change and share it;
if you distribute a program based on it, that program must also be released
under the GPLv3 with its source code.
