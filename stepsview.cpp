#include "stepsview.h"
#include "palette.h"

#include <QFontDatabase>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

using Status = Program::Status;
using Kind = SharedObject::Kind;

namespace {
constexpr double kHeader = 112;
constexpr double kRow = 40;
constexpr double kGutter = 30;

QColor withAlpha(QColor c, int alpha)
{
    c.setAlpha(alpha);
    return c;
}

QColor dim(const QColor &c, double f) { return QColor::fromRgbF(c.redF() * f, c.greenF() * f, c.blueF() * f); }

void arrow(QPainter &p, const QPointF &from, const QPointF &to, const QColor &color, double width)
{
    p.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap));
    const double length = std::hypot(to.x() - from.x(), to.y() - from.y());
    if (length < 4) return;
    const QPointF unit = (to - from) / length;
    p.drawLine(from, to - unit * 6);
    const double angle = std::atan2(unit.y(), unit.x());
    auto wing = [&](double turn) { return to - QPointF(std::cos(angle + turn), std::sin(angle + turn)) * 9; };
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawPolygon(QPolygonF{to, wing(0.5), wing(-0.5)});
}

// What the line says, without the comment and the indentation
QString codeOf(const QString &line) { return line.section("//", 0, 0).trimmed(); }
}

StepsView::StepsView(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
}

void StepsView::setSimulation(const Simulation *s)
{
    simulation = s;
    first = 0;
    following = true;
    hoveredThread = hoveredRow = -1;
    update();
}

void StepsView::setChoosing(bool on)
{
    choosing = on;
    update();
}

void StepsView::setSealed(int step, int causeStep)
{
    sealed = step;
    cause = causeStep;
    update();
}

void StepsView::setRightInset(int px)
{
    rightInset = px;
    update();
}

void StepsView::setShowObjects(bool on)
{
    showObjects = on;
    update();
}

// "Consumer 2" becomes "C2" in a narrow column
QString StepsView::nameFor(int thread, double width) const
{
    const QString name = program().threadName(thread);
    if (width >= 125 || program().threads.size() < 3) return name;
    const QString number = name.section(' ', -1);
    return name.left(1) + (number != name ? number : QString());
}

// --- Places ----------------------------------------------------------------

// Half of the threads on the left, the shared objects in the middle, the other half on the right
QVector<StepsView::Column> StepsView::columns() const
{
    QVector<Column> list;
    if (!simulation) return list;
    const int threads = int(program().threads.size()), leftHalf = (threads + 1) / 2;
    const int objects = showObjects ? int(program().objects.size()) : 0;
    const double room = width() - rightInset - kGutter - 10;
    const double unit = room / (threads * 1.45 + objects * 0.9);
    double x = kGutter + 4;
    auto add = [&](int thread, int object, double share) {
        Column c;
        c.thread = thread;
        c.object = object;
        c.left = x;
        c.width = unit * share;
        x += c.width;
        list << c;
    };
    for (int t = 0; t < leftHalf; ++t) add(t, -1, 1.45);
    for (int o = 0; o < objects; ++o) add(-1, o, 0.9);
    for (int t = leftHalf; t < threads; ++t) add(t, -1, 1.45);
    return list;
}

int StepsView::columnOfThread(int thread, const QVector<Column> &cols) const
{
    for (int i = 0; i < cols.size(); ++i)
        if (cols[i].thread == thread) return i;
    return -1;
}

int StepsView::columnOfObject(int object, const QVector<Column> &cols) const
{
    for (int i = 0; i < cols.size(); ++i)
        if (cols[i].object == object) return i;
    return -1;
}

int StepsView::visibleRows() const { return std::max(1, int((height() - kHeader - 10) / kRow)); }

QRectF StepsView::rowRect(int step) const
{
    if (step < first || step >= first + visibleRows()) return {};
    return QRectF(0, kHeader + 8 + (step - first) * kRow, width() - rightInset, kRow);
}

void StepsView::keepInView()
{
    const int current = simulation->steps() - 1, rows = visibleRows();
    const int last = std::max(0, simulation->knownSteps() - rows);
    if (simulation->steps() != lastSteps) following = true;   // it moved on: show where it is
    lastSteps = simulation->steps();
    if (following) {
        if (current >= first + rows) first = current - rows + 1;
        if (current < first) first = std::max(0, current);
    }
    first = std::clamp(first, 0, last);
}

// --- Drawing ---------------------------------------------------------------

void StepsView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), Palette::kBackground);
    if (!simulation) return;
    keepInView();
    const QVector<Column> cols = columns();

    // Column backgrounds, so the eye can follow them down
    for (const Column &c : cols)
        if (c.object >= 0) p.fillRect(QRectF(c.left + 2, kHeader, c.width - 4, height() - kHeader), Palette::kCanvas);

    for (int step = first; step < std::min(simulation->knownSteps(), first + visibleRows()); ++step) drawRow(p, step, cols);
    if (simulation->knownSteps() == 0) {
        p.setPen(Palette::kQuiet);
        p.drawText(QRectF(0, kHeader + 10, width() - rightInset, 60), Qt::AlignCenter,
                   choosing ? "Nothing has run yet. Click a thread to run its next line."
                            : "Nothing has run yet. Press Step or Play.");
    }
    drawHeader(p, cols);
}

void StepsView::drawHeader(QPainter &p, const QVector<Column> &cols) const
{
    p.fillRect(QRectF(0, 0, width(), kHeader), Palette::kBackground);
    for (const Column &c : cols) {
        if (c.thread >= 0)
            drawThreadCard(p, c);
        else
            drawObjectCard(p, c);
    }
    p.setPen(QPen(Palette::kLine, 1));
    p.drawLine(QPointF(0, kHeader + 2), QPointF(width() - rightInset, kHeader + 2));
    p.setPen(Palette::kQuiet);
    QFont small = font();
    small.setPointSizeF(small.pointSizeF() * 0.85);
    p.setFont(small);
    p.drawText(QRectF(0, kHeader - 18, kGutter, 16), Qt::AlignCenter, "Step");
}

void StepsView::drawThreadCard(QPainter &p, const Column &c) const
{
    const State &state = simulation->state();
    const int t = c.thread;
    const Status status = program().status(state, t);
    const QColor color = Palette::thread(t);
    const QRectF r(c.left + 3, 6, c.width - 6, kHeader - 26);
    const bool canChoose = choosing && !simulation->isOver() && program().canRun(state, t);

    QColor fill = program().isInside(state, t) ? dim(color, 0.42) : Palette::kPanel;
    if (canChoose && hoveredThread == t) fill = fill.lighter(135);
    p.setPen(canChoose ? QPen(color, 2) : simulation->lastThread() == t ? QPen(Qt::white, 1.5) : QPen(Palette::kLine, 1));
    p.setBrush(fill);
    p.drawRoundedRect(r, 7, 7);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawEllipse(QRectF(r.left() + 8, r.top() + 10, 11, 11));

    QFont bold = font(), small = font(), code = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    bold.setBold(true);
    small.setPointSizeF(small.pointSizeF() * 0.88);
    code.setPointSizeF(small.pointSizeF());
    auto text = [&](double top, const QFont &f, const QColor &col, const QString &s, double left = 0) {
        p.setFont(f);
        p.setPen(col);
        const double room = r.width() - 16 - left;
        p.drawText(QRectF(r.left() + 8 + left, r.top() + top, room, 18), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetricsF(f).elidedText(s, Qt::ElideRight, room));
    };
    text(6, bold, status == Status::Done ? Palette::kQuiet : Palette::kText, nameFor(t, c.width), 16);
    if (canChoose && r.width() > 150) {
        p.setFont(small);
        p.setPen(color);
        p.drawText(QRectF(r.right() - 60, r.top() + 6, 54, 18), Qt::AlignRight | Qt::AlignVCenter, QString("key %1").arg(t + 1));
    }

    QString about;
    QColor aboutColor = Palette::kQuiet;
    switch (status) {
    case Status::Ready: about = program().isInside(state, t) ? "inside the critical section" : "ready"; break;
    case Status::Spinning: about = "checks again and again"; aboutColor = QColor(245, 130, 130); break;
    case Status::Waiting:
        about = "waits for " + program().objects[program().waitsFor(state, t)].name;
        aboutColor = QColor(245, 130, 130);
        break;
    case Status::Asleep:
        about = "asleep on " + program().objects[program().waitsFor(state, t)].name;
        aboutColor = QColor(140, 170, 230);
        break;
    case Status::Done: about = "done"; aboutColor = QColor(95, 205, 140); break;
    }
    text(26, small, aboutColor, about);

    const QStringList &locals = program().roleOf(t).locals;
    QStringList values;
    for (int i = 0; status != Status::Done && i < locals.size(); ++i)
        values << QString("%1 = %2").arg(locals[i]).arg(program().local(state, t, i));
    if (!values.isEmpty()) text(44, code, Palette::kText, values.join("   "));
    if (status != Status::Done)
        text(62, code, Palette::kQuiet, "next: " + codeOf(program().roleOf(t).lines[program().lineOf(state, t)].text));
}

void StepsView::drawObjectCard(QPainter &p, const Column &c) const
{
    const State &state = simulation->state();
    const SharedObject &o = program().objects[c.object];
    const QRectF r(c.left + 3, 6, c.width - 6, kHeader - 26);
    p.setPen(QPen(Palette::kLine, 1));
    p.setBrush(Palette::kCanvas);
    p.drawRoundedRect(r, 7, 7);

    QFont small = font(), big = font();
    small.setPointSizeF(small.pointSizeF() * 0.88);
    big.setPointSizeF(big.pointSizeF() * 1.7);
    big.setBold(true);
    p.setFont(small);
    p.setPen(Palette::kQuiet);
    p.drawText(QRectF(r.left(), r.top() + 4, r.width(), 18), Qt::AlignCenter, QFontMetricsF(small).elidedText(o.name, Qt::ElideRight, r.width() - 6));
    const QPointF mid(r.center().x(), r.top() + 46);
    const QRectF below(r.left() + 2, r.bottom() - 22, r.width() - 4, 18);
    const int value = program().value(state, c.object);

    switch (o.kind) {
    case Kind::Variable:
        p.setFont(big);
        p.setPen(Palette::kText);
        p.drawText(QRectF(r.left(), mid.y() - 20, r.width(), 40), Qt::AlignCenter, QString::number(value));
        return;
    case Kind::Lock: {
        QVector<int> holders;
        for (int t = 0; t < program().threads.size(); ++t)
            if (program().holds(state, t, c.object)) holders << t;
        const QColor color = holders.isEmpty() ? Palette::kLine : holders.size() > 1 ? Palette::kText : Palette::thread(holders.first());
        p.setPen(QPen(color, 3.5));
        p.setBrush(Qt::NoBrush);
        const QRectF shackle(mid.x() - 9, mid.y() - 22, 18, 22);
        p.drawArc(shackle, 0, 180 * 16);
        p.drawLine(QPointF(shackle.left(), shackle.center().y()), QPointF(shackle.left(), mid.y() - 6));
        if (!holders.isEmpty()) p.drawLine(QPointF(shackle.right(), shackle.center().y()), QPointF(shackle.right(), mid.y() - 6));
        p.setPen(Qt::NoPen);
        p.setBrush(holders.isEmpty() ? Palette::kPanel : color);
        p.drawRoundedRect(QRectF(mid.x() - 14, mid.y() - 6, 28, 21), 4, 4);
        p.setFont(small);
        p.setPen(holders.isEmpty() ? Palette::kQuiet : Palette::kText);
        const QString who = holders.isEmpty() ? QString("free") : holders.size() > 1 ? QString("%1 readers").arg(holders.size())
                                                                                      : nameFor(holders.first(), r.width());
        p.drawText(below, Qt::AlignCenter, QFontMetricsF(small).elidedText(who, Qt::ElideRight, below.width()));
        return;
    }
    case Kind::Semaphore: {
        const int total = std::max(o.initial, 1);
        for (int i = 0; i < std::max(total, value); ++i) {
            const double x = mid.x() + (i - (std::max(total, value) - 1) / 2.0) * 20;
            p.setPen(QPen(Palette::kQuiet, 1.5));
            p.setBrush(i < value ? Palette::kText : Qt::transparent);
            p.drawEllipse(QPointF(x, mid.y()), 7, 7);
        }
        p.setFont(small);
        p.setPen(Palette::kQuiet);
        p.drawText(below, Qt::AlignCenter, QString("%1 left").arg(value));
        return;
    }
    case Kind::Buffer: {
        const int places = std::max(o.size, std::max(value, 1));
        for (int i = 0; i < places; ++i) {
            const double x = mid.x() + (i - (places - 1) / 2.0) * 30;
            const bool extra = i >= o.size;
            p.setPen(QPen(extra ? Palette::kWrong : Palette::kLine, 1.5));
            p.setBrush(i < value ? (extra ? Palette::kWrong : QColor(250, 205, 80)) : Palette::kPanel);
            p.drawRoundedRect(QRectF(x - 12, mid.y() - 12, 24, 24), 4, 4);
        }
        p.setFont(small);
        p.setPen(value < 0 || value > o.size ? QColor(245, 130, 130) : Palette::kQuiet);
        p.drawText(below, Qt::AlignCenter, value < 0 ? QString("%1 items!").arg(value) : value == 1 ? QString("1 item") : QString("%1 items").arg(value));
        return;
    }
    case Kind::Condition: {
        const QVector<int> sleepers = program().sleepers(state, c.object);
        for (int i = 0; i < sleepers.size(); ++i) {
            const double x = mid.x() + (i - (sleepers.size() - 1) / 2.0) * 18;
            p.setPen(Qt::NoPen);
            p.setBrush(Palette::thread(sleepers[i]));
            p.drawEllipse(QPointF(x, mid.y()), 7, 7);
        }
        p.setFont(small);
        p.setPen(Palette::kQuiet);
        p.drawText(below, Qt::AlignCenter, sleepers.isEmpty() ? QString("nobody asleep") : QString("%1 asleep").arg(sleepers.size()));
        return;
    }
    }
}

// How an object looks in a row, after a step
QString StepsView::objectText(const State &state, int object) const
{
    const SharedObject &o = program().objects[object];
    const int value = program().value(state, object);
    switch (o.kind) {
    case Kind::Variable: return QString::number(value);
    case Kind::Semaphore: return QString("%1 left").arg(value);
    case Kind::Buffer: return value == 1 ? QString("1 item") : QString("%1 items").arg(value);
    case Kind::Lock: {
        int holders = 0;
        for (int t = 0; t < program().threads.size(); ++t) holders += program().holds(state, t, object);
        return holders > 1 ? QString("%1 share").arg(holders) : holders ? QString("taken") : QString("free");
    }
    case Kind::Condition: {
        const int count = int(program().sleepers(state, object).size());
        return count ? QString("%1 asleep").arg(count) : QString("nobody asleep");
    }
    }
    return QString();
}

void StepsView::drawRow(QPainter &p, int step, const QVector<Column> &cols) const
{
    const QRectF row = rowRect(step);
    if (row.isNull()) return;
    const bool future = step >= simulation->steps(), current = step == simulation->steps() - 1;
    const int alpha = future ? 80 : 255;
    const State &before = simulation->state(step), &after = simulation->state(step + 1);
    const Effect &effect = simulation->effect(step);
    const int runner = simulation->threadOf(step);

    if (current) p.fillRect(row.adjusted(0, 1, 0, -1), Palette::kPanel);
    if (step == hoveredRow) p.fillRect(row.adjusted(0, 1, 0, -1), withAlpha(Palette::kPanel.lighter(130), 120));
    if (step == sealed) {
        p.fillRect(row.adjusted(0, 1, 0, -1), withAlpha(Palette::kSealed, 55));
        p.fillRect(QRectF(row.left(), row.top() + 1, 4, row.height() - 2), Palette::kSealed);
    }
    if (step == cause) {
        p.setPen(QPen(withAlpha(Palette::kSealed, 200), 1.5, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(row.adjusted(1, 2, -2, -2));
    }

    QFont small = font(), code = QFontDatabase::systemFont(QFontDatabase::FixedFont), bold = font();
    small.setPointSizeF(small.pointSizeF() * 0.88);
    code.setPointSizeF(small.pointSizeF());
    bold.setBold(true);
    p.setFont(small);
    p.setPen(withAlpha(current ? Palette::kText : Palette::kQuiet, alpha));
    p.drawText(QRectF(0, row.top(), kGutter, row.height()), Qt::AlignCenter, QString::number(step + 1));

    // The other threads: a line down their column that shows what they are doing
    for (const Column &c : cols) {
        if (c.thread < 0 || c.thread == runner) continue;
        const Status status = program().status(before, c.thread);
        const QPointF top(c.centre(), row.top()), bottom(c.centre(), row.bottom());
        if (status == Status::Done) continue;
        if (program().isInside(before, c.thread)) {
            p.setPen(QPen(withAlpha(Palette::thread(c.thread), alpha * 2 / 3), 6, Qt::SolidLine, Qt::FlatCap));
        } else if (status == Status::Waiting || status == Status::Spinning) {
            QPen pen(withAlpha(Palette::kWaiting, alpha), 2.5, Qt::DashLine, Qt::FlatCap);
            p.setPen(pen);
        } else if (status == Status::Asleep) {
            p.setPen(QPen(withAlpha(QColor(110, 145, 220), alpha), 2.5, Qt::DotLine, Qt::FlatCap));
        } else {
            p.setPen(QPen(withAlpha(Palette::kLine, alpha), 1.5));
        }
        p.drawLine(top, bottom);
    }

    // The thread that ran: its line, and what it changed
    const int rc = columnOfThread(runner, cols);
    if (rc < 0) return;
    const Column &c = cols[rc];
    const QColor color = Palette::thread(runner);
    const QRectF box(c.left + 4, row.top() + 3, c.width - 8, row.height() - 6);
    p.setPen(QPen(withAlpha(color, alpha), 1.2));
    p.setBrush(withAlpha(dim(color, 0.32), alpha));
    p.drawRoundedRect(box, 5, 5);
    const Line &line = program().roleOf(runner).lines[effect.line];
    p.setFont(code);
    p.setPen(withAlpha(Palette::kText, alpha));
    p.drawText(box.adjusted(7, 1, -6, -box.height() / 2), Qt::AlignLeft | Qt::AlignVCenter,
               QFontMetricsF(code).elidedText(codeOf(line.text), Qt::ElideRight, box.width() - 13));
    QString changed = effect.changes.join(", ");
    for (int t = 0; t < program().threads.size(); ++t) changed.replace(program().threadName(t), nameFor(t, c.width));
    p.setFont(small);
    p.setPen(withAlpha(color.lighter(125), alpha));
    p.drawText(box.adjusted(7, box.height() / 2 - 1, -6, 0), Qt::AlignLeft | Qt::AlignVCenter,
               QFontMetricsF(small).elidedText(changed, Qt::ElideRight, box.width() - 13));

    // Arrows to what it wrote, and from what it read
    QVector<int> touched = effect.writes;
    for (int o : effect.reads)
        if (!touched.contains(o)) touched << o;
    for (int i = 0; i < touched.size(); ++i) {
        const int o = touched[i];
        const int oc = columnOfObject(o, cols);
        if (oc < 0) continue;
        const Column &target = cols[oc];
        const bool wrote = effect.writes.contains(o);
        const double y = row.center().y() + (i - (touched.size() - 1) / 2.0) * 7;
        const double side = target.centre() > c.centre() ? 1 : -1;
        const QPointF threadEdge(side > 0 ? box.right() : box.left(), y);
        const QPointF objectEdge(target.centre() - side * (target.width / 2 - 8), y);
        const QColor arrowColor = withAlpha(wrote ? color : Palette::kQuiet, alpha);
        if (wrote)
            arrow(p, threadEdge, objectEdge, arrowColor, 2);
        else
            arrow(p, objectEdge, threadEdge, arrowColor, 1.5);

        const QString text = objectText(wrote ? after : before, o);
        p.setFont(wrote ? bold : small);
        const QFontMetricsF m(p.font());
        const double w = std::min(target.width - 10, m.horizontalAdvance(text) + 12);
        const QRectF chip(target.centre() - w / 2, row.center().y() - 10, w, 20);
        p.setPen(Qt::NoPen);
        p.setBrush(withAlpha(wrote ? dim(color, 0.5) : Palette::kPanel, alpha));
        p.drawRoundedRect(chip, 4, 4);
        p.setPen(withAlpha(wrote ? Palette::kText : Palette::kQuiet, alpha));
        p.drawText(chip, Qt::AlignCenter, m.elidedText(text, Qt::ElideRight, chip.width() - 4));
    }
}

// --- Mouse -----------------------------------------------------------------

void StepsView::mouseMoveEvent(QMouseEvent *event)
{
    if (!simulation) return;
    int thread = -1, row = -1;
    const QPointF pos = event->pos();
    if (pos.y() < kHeader) {
        for (const Column &c : columns())
            if (c.thread >= 0 && pos.x() >= c.left && pos.x() < c.left + c.width) thread = c.thread;
    } else {
        const int step = first + int((pos.y() - kHeader - 8) / kRow);
        if (step >= first && step < simulation->knownSteps() && pos.y() >= kHeader + 8) row = step;
    }
    const bool canChoose = thread >= 0 && choosing && !simulation->isOver() && program().canRun(simulation->state(), thread);
    setCursor(canChoose || row >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    setToolTip(row >= 0 ? QString("Go back to the state after step %1").arg(row + 1)
               : canChoose ? QString("Let %1 run its next line").arg(program().threadName(thread))
                           : QString());
    if (thread != hoveredThread || row != hoveredRow) {
        hoveredThread = thread;
        hoveredRow = row;
        update();
    }
}

void StepsView::mousePressEvent(QMouseEvent *event)
{
    if (!simulation || event->button() != Qt::LeftButton) return;
    if (hoveredRow >= 0) {
        emit stepClicked(hoveredRow + 1);
        return;
    }
    if (hoveredThread >= 0 && choosing && program().canRun(simulation->state(), hoveredThread)) emit threadChosen(hoveredThread);
}

void StepsView::wheelEvent(QWheelEvent *event)
{
    if (!simulation) return;
    const int rows = event->angleDelta().y() > 0 ? -2 : 2;
    first = std::clamp(first + rows, 0, std::max(0, simulation->knownSteps() - visibleRows()));
    following = first + visibleRows() >= simulation->steps();
    update();
}

void StepsView::leaveEvent(QEvent *)
{
    hoveredThread = hoveredRow = -1;
    update();
}
