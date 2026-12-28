#include "threadview.h"
#include "palette.h"

#include <QFontDatabase>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

using Status = Program::Status;
using Kind = SharedObject::Kind;

namespace {
constexpr double kThreadHeight = 78;
constexpr double kObjectHeight = 62;
constexpr double kBanner = 34;

// Where a line from the middle of the rectangle leaves it
QPointF edgeOf(const QRectF &r, const QPointF &towards)
{
    const QPointF c = r.center(), d = towards - c;
    if (d.isNull()) return c;
    const double scale = std::min(std::abs(d.x()) < 1e-6 ? 1e9 : r.width() / 2 / std::abs(d.x()),
                                  std::abs(d.y()) < 1e-6 ? 1e9 : r.height() / 2 / std::abs(d.y()));
    return c + d * scale;
}

void drawArrowHead(QPainter &p, const QPointF &from, const QPointF &to, const QColor &color)
{
    const double angle = std::atan2(to.y() - from.y(), to.x() - from.x());
    auto wing = [&](double turn) { return to - QPointF(std::cos(angle + turn), std::sin(angle + turn)) * 11; };
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawPolygon(QPolygonF{to, wing(0.45), wing(-0.45)});
}
}

ThreadView::ThreadView(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(420, 400);
    setMouseTracking(true);
}

void ThreadView::setSimulation(const Simulation *s)
{
    simulation = s;
    hovered = -1;
    update();
}

void ThreadView::setChoosing(bool on)
{
    choosing = on;
    hovered = -1;
    unsetCursor();
    update();
}

void ThreadView::setRightInset(int px)
{
    rightInset = px;
    update();
}

// --- Places ----------------------------------------------------------------

QRectF ThreadView::area() const
{
    return QRectF(12, 12, width() - rightInset - 24, height() - 24 - (showVerdict ? kBanner : 0));
}

// In a ring, thread i sits between object i and object i + 1. Otherwise threads are above and objects below.
QRectF ThreadView::threadRect(int thread) const
{
    const QRectF a = area();
    const int count = int(program().threads.size());
    const double w = qMin(172.0, (program().ring ? a.width() / 3.2 : a.width() / count) - 12);
    QPointF c;
    if (program().ring) {
        const double angle = 2 * M_PI * (thread + 0.5) / count - M_PI / 2;
        c = a.center() + QPointF(std::cos(angle) * (a.width() - w) / 2, std::sin(angle) * (a.height() - kThreadHeight) / 2);
    } else {
        c = QPointF(a.left() + a.width() * (thread + 0.5) / count, a.top() + a.height() * 0.2);
    }
    return QRectF(c.x() - w / 2, c.y() - kThreadHeight / 2, w, kThreadHeight);
}

QRectF ThreadView::objectRect(int object) const
{
    const QRectF a = area();
    const int threads = int(program().threads.size()), count = int(program().objects.size());
    if (program().ring) {
        const double w = 70, h = 42;
        if (object >= threads) return QRectF(a.center().x() - 60, a.center().y() - kObjectHeight / 2, 120, kObjectHeight);
        const double angle = 2 * M_PI * object / threads - M_PI / 2, cardWidth = threadRect(0).width();
        const QPointF c = a.center() + QPointF(std::cos(angle) * (a.width() - cardWidth) * 0.31, std::sin(angle) * (a.height() - kThreadHeight) * 0.34);
        return QRectF(c.x() - w / 2, c.y() - h / 2, w, h);
    }
    const double w = qMin(150.0, a.width() / count - 16);
    const QPointF c(a.left() + a.width() * (object + 0.5) / count, a.top() + a.height() * 0.78);
    return QRectF(c.x() - w / 2, c.y() - kObjectHeight / 2, w, kObjectHeight);
}

int ThreadView::threadAt(const QPoint &pos) const
{
    for (int t = 0; simulation && t < program().threads.size(); ++t)
        if (threadRect(t).contains(pos)) return t;
    return -1;
}

// --- Drawing ---------------------------------------------------------------

void ThreadView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), Palette::kBackground);
    if (!simulation) return;

    const QVector<int> circle = program().circle(simulation->state());
    for (int t = 0; t < program().threads.size(); ++t) {
        for (int o = 0; o < program().objects.size(); ++o)
            if (program().holds(simulation->state(), t, o)) drawConnection(p, t, o, circle);
        const int wanted = program().waitsFor(simulation->state(), t);
        if (wanted >= 0) drawConnection(p, t, wanted, circle);
    }
    for (int o = 0; o < program().objects.size(); ++o) drawObject(p, o);
    for (int t = 0; t < program().threads.size(); ++t) drawThread(p, t, circle);
    if (showVerdict) drawVerdict(p);
}

// Solid from a lock to its holder; dashed from a waiting thread to what it waits for
void ThreadView::drawConnection(QPainter &p, int thread, int object, const QVector<int> &circle) const
{
    const QRectF t = threadRect(thread), o = objectRect(object);
    const QPointF a = edgeOf(t, o.center()), b = edgeOf(o, t.center());
    p.setBrush(Qt::NoBrush);
    if (program().holds(simulation->state(), thread, object)) {
        p.setPen(QPen(Palette::thread(thread), 3.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
        return;
    }
    const bool asleep = program().status(simulation->state(), thread) == Status::Asleep;
    const QColor color = asleep ? Palette::kAsleep.lighter(150) : Palette::kWaiting;
    QPen pen(color, circle.contains(thread) ? 3.5 : 2.2);
    pen.setDashPattern({3, 2.5});
    p.setPen(pen);
    const QPointF back = (a - b) / std::max(1.0, std::hypot(a.x() - b.x(), a.y() - b.y())) * 9;
    p.drawLine(a, b + back);
    drawArrowHead(p, a, b, color);
}

void ThreadView::drawThread(QPainter &p, int thread, const QVector<int> &circle) const
{
    const State &state = simulation->state();
    const Status status = program().status(state, thread);
    const QRectF r = threadRect(thread);
    const QColor color = Palette::thread(thread);
    const bool canChoose = choosing && !simulation->isOver() && program().canRun(state, thread);

    p.setPen(circle.contains(thread)                     ? QPen(Palette::kWaiting, 3)
             : simulation->lastThread() == thread        ? QPen(Qt::white, 2)
             : canChoose                                 ? QPen(color, 2)
                                                         : QPen(Palette::kLine, 1));
    QColor fill = Palette::kPanel;
    if (program().isInside(state, thread)) fill = QColor::fromRgbF(color.redF() * 0.42, color.greenF() * 0.42, color.blueF() * 0.42);
    if (hovered == thread && canChoose) fill = fill.lighter(130);
    p.setBrush(fill);
    p.drawRoundedRect(r, 8, 8);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawRoundedRect(QRectF(r.left() + 9, r.top() + 11, 12, 12), 6, 6);

    const bool isDone = status == Status::Done;
    QFont bold = font(), small = font(), code = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    bold.setBold(true);
    small.setPointSizeF(small.pointSizeF() * 0.88);
    code.setPointSizeF(small.pointSizeF());
    const double left = r.left() + 28, width = r.width() - 36;
    auto text = [&](double top, const QFont &f, const QColor &c, const QString &s, double from, double room) {
        p.setFont(f);
        p.setPen(c);
        p.drawText(QRectF(from, r.top() + top, room, 20), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetricsF(f).elidedText(s, Qt::ElideRight, room));
    };
    text(7, bold, isDone ? Palette::kQuiet : Palette::kText, program().threadName(thread), left, width);

    QString about = Palette::statusName(status);
    if (status == Status::Waiting) about = "waits for " + program().objects[program().waitsFor(state, thread)].name;
    const QStringList &locals = program().roleOf(thread).locals;
    QStringList values;
    for (int i = 0; !isDone && i < locals.size(); ++i) values << QString("%1 = %2").arg(locals[i]).arg(program().local(state, thread, i));
    if (!values.isEmpty()) about += QString::fromUtf8("  ·  ") + values.join(", ");
    const QColor aboutColor = status == Status::Waiting || status == Status::Spinning ? QColor(245, 130, 130)
                              : status == Status::Asleep                              ? QColor(140, 170, 230)
                              : isDone                                                ? QColor(95, 205, 140)
                                                                                      : Palette::kQuiet;
    text(29, small, aboutColor, about, r.left() + 10, r.width() - 18);

    if (isDone) return;
    const Line &line = program().roleOf(thread).lines[program().lineOf(state, thread)];
    text(50, code, Palette::kText, line.text.section("//", 0, 0).trimmed(), r.left() + 10, r.width() - 18);
}

void ThreadView::drawObject(QPainter &p, int object) const
{
    const State &state = simulation->state();
    const SharedObject &o = program().objects[object];
    const QRectF r = objectRect(object);
    int holder = -1, sharing = 0;
    for (int t = 0; t < program().threads.size(); ++t) {
        if (!program().holds(state, t, object)) continue;
        holder = t;
        ++sharing;
    }
    const QColor border = sharing > 1 ? Palette::kText : holder >= 0 ? Palette::thread(holder) : Palette::kLine;
    p.setPen(QPen(border, holder >= 0 ? 2.5 : 1.2));
    p.setBrush(QColor(22, 24, 31));
    p.drawRoundedRect(r, o.kind == Kind::Lock ? 14 : 4, o.kind == Kind::Lock ? 14 : 4);

    QFont bold = font(), small = font();
    bold.setBold(true);
    small.setPointSizeF(small.pointSizeF() * 0.88);
    const QRectF top(r.left(), r.top() + r.height() * 0.08, r.width(), r.height() * 0.42);
    const QRectF bottom(r.left(), r.top() + r.height() * 0.48, r.width(), r.height() * 0.42);
    p.setFont(small);
    p.setPen(Palette::kQuiet);
    p.drawText(top, Qt::AlignCenter, o.name);

    if (o.kind == Kind::Buffer) {   // its places, filled or not
        const int items = program().value(state, object);
        for (int i = 0; i < std::max(o.size, items); ++i) {
            const double x = r.center().x() + (i - (std::max(o.size, items) - 1) / 2.0) * 26;
            p.setPen(QPen(Palette::kLine, 1.2));
            p.setBrush(i < items ? QColor(250, 205, 80) : QColor(42, 45, 57));
            p.drawRoundedRect(QRectF(x - 10, bottom.center().y() - 10, 20, 20), 3, 3);
        }
        return;
    }
    QString text;
    if (o.kind == Kind::Variable) text = QString::number(program().value(state, object));
    if (o.kind == Kind::Semaphore) text = QString("%1 of %2 free").arg(program().value(state, object)).arg(o.initial);
    if (o.kind == Kind::Lock) text = sharing > 1 ? QString("%1 readers").arg(sharing) : holder >= 0 ? "taken" : "free";
    if (o.kind == Kind::Condition) {
        int asleep = 0;
        for (int t = 0; t < program().threads.size(); ++t)
            asleep += program().status(state, t) == Status::Asleep && program().waitsFor(state, t) == object;
        text = asleep ? QString("%1 asleep").arg(asleep) : QString("nobody");
    }
    p.setFont(o.kind == Kind::Variable ? bold : small);
    p.setPen(Palette::kText);
    p.drawText(bottom, Qt::AlignCenter, text);
}

void ThreadView::drawVerdict(QPainter &p) const
{
    const Program::Verdict verdict = simulation->verdict();
    const QRectF r(12, height() - kBanner - 6, width() - rightInset - 24, kBanner - 4);
    QString text = verdict.text;
    p.setPen(Qt::NoPen);
    if (verdict.result == Program::Result::Running) {
        if (!choosing) return;
        text = "Click a thread to run its next line";
        p.setBrush(Palette::kPanel);
    } else {
        p.setBrush(verdict.result == Program::Result::Correct ? Palette::kGood : Palette::kWrong.darker(125));
    }
    p.drawRoundedRect(r, 6, 6);
    QFont f = font();
    f.setBold(verdict.result != Program::Result::Running);
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(r.adjusted(8, 0, -8, 0), Qt::AlignCenter, QFontMetricsF(f).elidedText(text, Qt::ElideRight, r.width() - 16));
}

// --- Choosing a thread -----------------------------------------------------

void ThreadView::mouseMoveEvent(QMouseEvent *event)
{
    const int thread = choosing ? threadAt(event->pos()) : -1;
    if (thread == hovered) return;
    hovered = thread;
    setCursor(thread >= 0 && program().canRun(simulation->state(), thread) ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
}

void ThreadView::mousePressEvent(QMouseEvent *event)
{
    const int thread = threadAt(event->pos());
    if (choosing && thread >= 0 && event->button() == Qt::LeftButton) emit threadChosen(thread);
}

void ThreadView::leaveEvent(QEvent *)
{
    hovered = -1;
    update();
}
