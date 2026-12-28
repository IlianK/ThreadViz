#pragma once
#include "core/simulation.h"

#include <QVector>
#include <QWidget>

// The threads and everything they share: who holds what, and who waits for what.
class ThreadView : public QWidget
{
    Q_OBJECT
public:
    explicit ThreadView(QWidget *parent = nullptr);

    void setSimulation(const Simulation *simulation);   // not owned
    void setChoosing(bool on);                          // the user decides who runs next
    void setRightInset(int px);
    void setShowVerdict(bool on) { showVerdict = on; }

signals:
    void threadChosen(int thread);

protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;

private:
    const Simulation *simulation = nullptr;
    bool choosing = false;
    int rightInset = 0;
    int hovered = -1;
    bool showVerdict = true;

    const Program &program() const { return simulation->program(); }
    QRectF area() const;
    QRectF threadRect(int thread) const;
    QRectF objectRect(int object) const;
    int threadAt(const QPoint &pos) const;

    void drawConnection(QPainter &p, int thread, int object, const QVector<int> &circle) const;
    void drawThread(QPainter &p, int thread, const QVector<int> &circle) const;
    void drawObject(QPainter &p, int object) const;
    void drawVerdict(QPainter &p) const;
};
