#pragma once
#include "core/progressmap.h"
#include "core/simulation.h"

#include <QPoint>
#include <QWidget>

// The progress graph: one thread goes to the right, the other one up. Every order is a path.
// Coloured places show where it goes wrong, and the run so far is drawn as a path.
class MapView : public QWidget
{
    Q_OBJECT
public:
    explicit MapView(QWidget *parent = nullptr);

    // Not owned. The run may be null, for a small map without a path.
    void setMap(const Program *program, const StateGraph *graph, const ProgressMap *map);
    void setRun(const Simulation *simulation);
    void setCompact(bool on);            // small, without labels: for Compare all
    void setFog(bool on);                // only the places that the run has been to
    void setChoosing(bool on);           // the next places can be clicked
    void setSealed(int step);            // the step after which the run can't end correctly, or -1
    void setRightInset(int px);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void threadChosen(int thread);
    void pointClicked(int x, int y);     // any place, to go there

protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;

private:
    const Program *program = nullptr;
    const StateGraph *graph = nullptr;
    const ProgressMap *map = nullptr;
    const Simulation *run = nullptr;
    bool compact = false;
    bool fog = false;
    bool choosing = false;
    int sealed = -1;
    int rightInset = 0;
    QPoint hovered{-1, -1};

    QFont labelFont() const;
    double labelRoom() const;                 // the longest label, plus a little
    double cell() const;
    QRectF gridRect() const;                  // from the centre of the first place to the centre of the last
    QPointF centre(int x, int y) const;
    QPoint placeAt(const QPointF &pos) const;
    QVector<QPair<int, QPoint>> nextPlaces() const;   // thread and where it would go
    QVector<QPoint> visited() const;
    bool isVisible(int x, int y, const QVector<QPoint> &seen) const;
    QString describe(int x, int y) const;

    void drawCells(QPainter &p, const QVector<QPoint> &seen) const;
    void drawLabels(QPainter &p) const;
    void drawPath(QPainter &p) const;
};
