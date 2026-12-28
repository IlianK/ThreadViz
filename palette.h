#pragma once
#include "core/program.h"

#include <QColor>

namespace Palette {
const QColor kBackground(30, 32, 40);
const QColor kPanel(42, 45, 57);
const QColor kLine(74, 79, 98);
const QColor kText(225, 229, 238);
const QColor kQuiet(160, 166, 180);
const QColor kReady(62, 67, 84);
const QColor kWaiting(205, 72, 72);
const QColor kAsleep(52, 78, 128);
const QColor kGood(47, 158, 91);
const QColor kWrong(205, 72, 72);
const QColor kWall(20, 21, 27);          // on the map: no order gets there
const QColor kLost(150, 48, 52);         // every order from here goes wrong
const QColor kSealed(226, 136, 48);      // the run can't end correctly any more
const QColor kCanvas(24, 26, 33);

// Easy to tell apart, also for colour-blind people
inline QColor thread(int index)
{
    static const QColor colors[] = {{106, 170, 245}, {240, 176, 60}, {143, 95, 224}, {122, 220, 198}, {224, 64, 127}};
    return colors[index % 5];
}

inline QString statusName(Program::Status status)
{
    switch (status) {
    case Program::Status::Ready:    return "ready";
    case Program::Status::Spinning: return "checks again";
    case Program::Status::Waiting:  return "waiting";
    case Program::Status::Asleep:   return "asleep";
    case Program::Status::Done:     return "done";
    }
    return QString();
}
}
