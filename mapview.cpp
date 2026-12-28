#include "mapview.h"
#include "palette.h"

#include <QFontDatabase>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <algorithm>
#include <cmath>

namespace {
constexpr double kTop = 30;
constexpr double kMaxCell = 58;
constexpr int kMaxLabel = 26;   // characters

QString shortLabel(const QString &text)
{
    return text.size() <= kMaxLabel ? text : text.left(kMaxLabel - 1).trimmed() + QString::fromUtf8("…");
}

QColor withAlpha(QColor c, int alpha)
{
    c.setAlpha(alpha);
    return c;
}
}

MapView::MapView(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
}

void MapView::setMap(const Program *p, const StateGraph *g, const ProgressMap *m)
{
    program = p;
    graph = g;
    map = m;
    hovered = {-1, -1};
    updateGeometry();
    update();
}

void MapView::setRun(const Simulation *s)
{
    run = s;
    update();
}

void MapView::setCompact(bool on)
{
    compact = on;
    setMouseTracking(!on);
    updateGeometry();
    update();
}

void MapView::setFog(bool on)
{
    fog = on;
    update();
}

void MapView::setChoosing(bool on)
{
    choosing = on;
    update();
}

void MapView::setSealed(int step)
{
    sealed = step;
    update();
}

void MapView::setRightInset(int px)
{
    rightInset = px;
    update();
}

QSize MapView::sizeHint() const { return compact ? QSize(170, 170) : QSize(520, 520); }
QSize MapView::minimumSizeHint() const { return compact ? QSize(90, 90) : QSize(320, 320); }

// --- Places ----------------------------------------------------------------

QFont MapView::labelFont() const
{
    QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    f.setPointSizeF(font().pointSizeF() * 0.85);
    return f;
}

double MapView::labelRoom() const
{
    const QFontMetricsF m(labelFont());
    double widest = 40;
    for (int x = 0; x < map->columns(); ++x) widest = std::max(widest, m.horizontalAdvance(shortLabel(map->labelX(x))));
    for (int y = 0; y < map->rows(); ++y) widest = std::max(widest, m.horizontalAdvance(shortLabel(map->labelY(y))));
    return widest + 12;
}

double MapView::cell() const
{
    if (!map) return 1;
    if (compact) return std::min(width() / double(map->columns()), height() / double(map->rows()));
    const double label = labelRoom();
    const double across = (width() - rightInset - label - 20) / map->columns(), down = (height() - kTop - label - 36) / map->rows();
    return std::clamp(std::min(across, down), 8.0, kMaxCell);
}

QRectF MapView::gridRect() const
{
    if (!map) return {};
    const double c = cell(), w = c * map->columns(), h = c * map->rows();
    if (compact) return QRectF((width() - w) / 2 + c / 2, (height() - h) / 2 + c / 2, w - c, h - c);
    const double label = labelRoom();
    const double left = label + 8 + std::max(0.0, (width() - rightInset - label - 20 - w) / 2);
    const double top = kTop + std::max(0.0, (height() - kTop - label - 36 - h) / 2);
    return QRectF(left + c / 2, top + c / 2, w - c, h - c);
}

// Thread X goes to the right, thread Y up
QPointF MapView::centre(int x, int y) const
{
    const QRectF g = gridRect();
    const double c = cell();
    return QPointF(g.left() + x * c, g.bottom() - y * c);
}

QPoint MapView::placeAt(const QPointF &pos) const
{
    if (!map) return {-1, -1};
    const QRectF g = gridRect();
    const double c = cell();
    const int x = int(std::floor((pos.x() - g.left()) / c + 0.5)), y = int(std::floor((g.bottom() - pos.y()) / c + 0.5));
    if (x < 0 || y < 0 || x >= map->columns() || y >= map->rows()) return {-1, -1};
    return {x, y};
}

QVector<QPair<int, QPoint>> MapView::nextPlaces() const
{
    QVector<QPair<int, QPoint>> list;
    if (!run || !map || run->isOver()) return list;
    const State &now = run->state();
    const QPoint here = map->pointOf(now);
    for (int t : {map->threadX(), map->threadY()}) {
        if (!program->canRun(now, t)) continue;
        const QPoint there = map->pointOf(program->step(now, t));
        if (there != here && there.x() >= 0) list.append({t, there});
    }
    return list;
}

QVector<QPoint> MapView::visited() const
{
    QVector<QPoint> list;
    for (int i = 0; run && map && i <= run->steps(); ++i) list << map->pointOf(run->state(i));
    return list;
}

bool MapView::isVisible(int x, int y, const QVector<QPoint> &seen) const
{
    if (!fog) return true;
    if (seen.contains(QPoint(x, y))) return true;
    if (!choosing) return false;
    for (const auto &next : nextPlaces())
        if (next.second == QPoint(x, y)) return true;
    return false;
}

QString MapView::describe(int x, int y) const
{
    const ProgressMap::Cell &c = map->cell(x, y);
    auto next = [](const QString &label) { return label == "done" ? QString("done") : "next: " + label; };
    QString text = QString("%1, %2\n%3, %4\n\n")
                       .arg(program->threadName(map->threadX()), next(map->labelX(x)), program->threadName(map->threadY()),
                            next(map->labelY(y)));
    if (c.states == 0) return text + "No order gets here: the threads can't both be this far at the same time.";
    if (c.deadlock) text += "Here the threads can get stuck: nobody can go on.\n";
    if (c.wrong) text += "Here it can go wrong.\n";
    if (c.correct) text += "Here the program can end correctly.\n";
    if (!c.deadlock && !c.wrong && !c.correct) {
        if (c.doomed == c.states)
            text += "Every order that gets here goes wrong: it's too late to save the run.\n";
        else if (c.doomed)
            text += "Some orders that get here go wrong, others don't: it depends on what happened before.\n";
        else
            text += "From here, every order can still end correctly.\n";
    }
    if (c.states > 1) text += QString("%1 different states here (shared values, other threads).\n").arg(c.states);
    return text + "\nClick to go there.";
}

// --- Drawing ---------------------------------------------------------------

void MapView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), compact ? Palette::kCanvas : Palette::kBackground);
    if (!map || map->columns() == 0) return;
    const QVector<QPoint> seen = visited();
    drawCells(p, seen);
    if (!compact) drawLabels(p);
    drawPath(p);
}

void MapView::drawCells(QPainter &p, const QVector<QPoint> &seen) const
{
    const double c = cell();
    const QRectF all(centre(0, map->rows() - 1) - QPointF(c / 2, c / 2), centre(map->columns() - 1, 0) + QPointF(c / 2, c / 2));
    p.fillRect(all, Palette::kPanel.darker(115));

    for (int x = 0; x < map->columns(); ++x) {
        for (int y = 0; y < map->rows(); ++y) {
            const QRectF r(centre(x, y) - QPointF(c / 2, c / 2), QSizeF(c, c));
            if (!isVisible(x, y, seen)) {
                p.fillRect(r, Palette::kCanvas);
                continue;
            }
            const ProgressMap::Cell &cl = map->cell(x, y);
            if (cl.states == 0) {   // a wall
                p.fillRect(r, Palette::kWall);
                p.save();
                p.setClipRect(r);
                p.setPen(QPen(Palette::kLine.darker(140), 1));
                for (double d = -c; d < c; d += std::max(5.0, c / 4)) p.drawLine(r.topLeft() + QPointF(d, 0), r.topLeft() + QPointF(d + c, c));
                p.restore();
            } else if (cl.wrong || cl.deadlock) {
                p.fillRect(r, Palette::kWrong);
            } else if (cl.doomed == cl.states) {
                p.fillRect(r, Palette::kLost);
            } else if (cl.doomed) {
                p.fillRect(r, withAlpha(Palette::kLost, 60));
            }
        }
    }

    // Lines through the places, then the marks
    p.setPen(QPen(withAlpha(Palette::kLine, 150), 1));
    for (int x = 0; x < map->columns(); ++x) p.drawLine(centre(x, 0), centre(x, map->rows() - 1));
    for (int y = 0; y < map->rows(); ++y) p.drawLine(centre(0, y), centre(map->columns() - 1, y));
    for (int x = 0; x < map->columns(); ++x) {
        for (int y = 0; y < map->rows(); ++y) {
            if (!isVisible(x, y, seen)) continue;
            const ProgressMap::Cell &cl = map->cell(x, y);
            const QPointF m = centre(x, y);
            const double s = std::min(c * 0.22, 7.0);
            if (c < 14 && !cl.correct) continue;   // too small for marks
            if (cl.deadlock) {
                p.setPen(QPen(Qt::white, std::max(1.5, c / 14), Qt::SolidLine, Qt::RoundCap));
                p.drawLine(m + QPointF(-s, -s), m + QPointF(s, s));
                p.drawLine(m + QPointF(-s, s), m + QPointF(s, -s));
            } else if (cl.wrong) {
                p.setPen(Qt::NoPen);
                p.setBrush(Qt::white);
                p.drawRoundedRect(QRectF(m.x() - s * 0.25, m.y() - s, s * 0.5, s * 1.3), 1, 1);
                p.drawEllipse(QPointF(m.x(), m.y() + s * 0.85), s * 0.28, s * 0.28);
            } else if (cl.correct) {
                p.setPen(Qt::NoPen);
                p.setBrush(Palette::kGood);
                p.drawEllipse(m, s, s);
            }
        }
    }
    if (!compact && hovered.x() >= 0) {
        p.setPen(QPen(Palette::kText, 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(centre(hovered.x(), hovered.y()) - QPointF(c / 2, c / 2), QSizeF(c, c)));
    }
}

void MapView::drawLabels(QPainter &p) const
{
    const double c = cell();
    const QRectF g = gridRect();
    const QPoint here = run ? map->pointOf(run->state()) : QPoint(-1, -1);
    QFont code = labelFont(), bold = font();
    code.setPointSizeF(std::min(code.pointSizeF(), std::max(6.5, c * 0.5)));
    bold.setBold(true);
    QFont codeBold = code;
    codeBold.setBold(true);
    const double room = labelRoom() - 4;

    for (int y = 0; y < map->rows(); ++y) {
        const bool now = y == here.y();
        p.setFont(now ? codeBold : code);
        p.setPen(now ? Palette::thread(map->threadY()) : Palette::kQuiet);
        p.drawText(QRectF(g.left() - c / 2 - 6 - room, centre(0, y).y() - c / 2, room, c), Qt::AlignRight | Qt::AlignVCenter,
                   shortLabel(map->labelY(y)));
    }
    double longest = 0;
    for (int x = 0; x < map->columns(); ++x) {
        const bool now = x == here.x();
        p.save();
        p.translate(centre(x, 0).x(), g.bottom() + c / 2 + 6);
        p.rotate(90);
        p.setFont(now ? codeBold : code);
        p.setPen(now ? Palette::thread(map->threadX()) : Palette::kQuiet);
        const QString text = shortLabel(map->labelX(x));
        longest = std::max(longest, QFontMetricsF(p.font()).horizontalAdvance(text));
        p.drawText(QRectF(0, -c / 2, room, c), Qt::AlignLeft | Qt::AlignVCenter, text);
        p.restore();
    }

    // Who goes where
    p.setFont(bold);
    p.setPen(Palette::thread(map->threadY()));
    p.drawText(QRectF(g.left() - c / 2 - 6 - room, g.top() - c / 2 - kTop, room + 200, kTop - 4), Qt::AlignLeft | Qt::AlignBottom,
               QString::fromUtf8("↑ ") + program->threadName(map->threadY()));
    p.setPen(Palette::thread(map->threadX()));
    p.drawText(QRectF(g.left() - c / 2, g.bottom() + c / 2 + 10 + longest, g.width() + c, 24), Qt::AlignRight | Qt::AlignVCenter,
               program->threadName(map->threadX()) + QString::fromUtf8(" →"));
}

void MapView::drawPath(QPainter &p) const
{
    if (!run) return;
    const double c = cell(), width = compact ? 2 : std::clamp(c / 9, 2.5, 4.5);
    p.setBrush(Qt::NoBrush);
    for (int i = 1; i <= run->knownSteps(); ++i) {
        const QPoint a = map->pointOf(run->state(i - 1)), b = map->pointOf(run->state(i));
        if (a == b || a.x() < 0 || b.x() < 0) continue;
        if (fog && i > run->steps()) continue;
        QColor color = Palette::thread(run->threadOf(i - 1));
        if (i > run->steps()) color.setAlpha(70);
        p.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(centre(a.x(), a.y()), centre(b.x(), b.y()));
    }
    p.setPen(Qt::NoPen);
    p.setBrush(Palette::kQuiet);
    p.drawEllipse(centre(0, 0), width * 1.2, width * 1.2);

    if (sealed >= 0 && sealed < run->steps()) {
        const QPoint s = map->pointOf(run->state(sealed + 1));
        p.setPen(QPen(Palette::kSealed, 3));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(centre(s.x(), s.y()), c * 0.36 + 3, c * 0.36 + 3);
    }
    const QPoint here = map->pointOf(run->state());
    if (here.x() >= 0) {
        p.setPen(QPen(Qt::white, 2.5));
        p.setBrush(Palette::kBackground);
        p.drawEllipse(centre(here.x(), here.y()), std::max(4.0, c * 0.2), std::max(4.0, c * 0.2));
    }
    if (!choosing) return;
    for (const auto &next : nextPlaces()) {
        const QColor color = Palette::thread(next.first);
        const bool over = hovered == next.second;
        p.setPen(QPen(color, 2.5));
        p.setBrush(over ? color : withAlpha(color, 60));
        p.drawEllipse(centre(next.second.x(), next.second.y()), std::max(5.0, c * 0.24), std::max(5.0, c * 0.24));
    }
}

// --- Mouse -----------------------------------------------------------------

void MapView::mouseMoveEvent(QMouseEvent *event)
{
    if (!map || compact) return;
    const QPoint place = placeAt(event->pos());
    if (place != hovered) {
        hovered = place;
        update();
    }
    if (place.x() < 0 || !isVisible(place.x(), place.y(), visited())) {
        QToolTip::hideText();
        unsetCursor();
        return;
    }
    QString text = describe(place.x(), place.y());
    for (const auto &next : nextPlaces())
        if (next.second == place && choosing) text = QString("Let %1 run its next line").arg(program->threadName(next.first));
    setCursor(map->cell(place.x(), place.y()).states ? Qt::PointingHandCursor : Qt::ArrowCursor);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QToolTip::showText(event->globalPosition().toPoint(), text, this);
#else
    QToolTip::showText(event->globalPos(), text, this);
#endif
}

void MapView::mousePressEvent(QMouseEvent *event)
{
    if (!map || compact || event->button() != Qt::LeftButton) return;
    const QPoint place = placeAt(event->pos());
    if (place.x() < 0) return;
    if (choosing) {
        for (const auto &next : nextPlaces())
            if (next.second == place) {
                emit threadChosen(next.first);
                return;
            }
    }
    if (!fog && map->cell(place.x(), place.y()).states) emit pointClicked(place.x(), place.y());
}

void MapView::leaveEvent(QEvent *)
{
    hovered = {-1, -1};
    QToolTip::hideText();
    update();
}
