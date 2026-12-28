#pragma once
#include "core/simulation.h"

#include <QVector>
#include <QWidget>

// The run, one row per step. A column for every thread and every shared object:
// what each line did, and arrows for what it read and wrote. The top row shows everything as it is now.
class StepsView : public QWidget
{
    Q_OBJECT
public:
    explicit StepsView(QWidget *parent = nullptr);

    void setSimulation(const Simulation *simulation);   // not owned
    void setChoosing(bool on);                          // threads can be clicked to run
    void setSealed(int step, int cause);                // the step after which it can't end well, and the one that set it up
    void setRightInset(int px);
    void setShowObjects(bool on);                       // off when another view already shows them

    QSize sizeHint() const override { return QSize(560, 520); }
    QSize minimumSizeHint() const override { return QSize(300, 300); }

signals:
    void threadChosen(int thread);
    void stepClicked(int step);   // the state after this many steps

protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void leaveEvent(QEvent *) override;

private:
    struct Column {
        int thread = -1;   // or
        int object = -1;
        double left = 0, width = 0;
        double centre() const { return left + width / 2; }
    };

    const Simulation *simulation = nullptr;
    bool choosing = false;
    bool showObjects = true;
    int sealed = -1, cause = -1;
    int rightInset = 0;
    int first = 0;              // the first row on screen
    bool following = true;      // keeps the current step on screen
    int lastSteps = -1;
    int hoveredThread = -1;
    int hoveredRow = -1;

    const Program &program() const { return simulation->program(); }
    QVector<Column> columns() const;
    int columnOfThread(int thread, const QVector<Column> &cols) const;
    int columnOfObject(int object, const QVector<Column> &cols) const;
    int visibleRows() const;
    QRectF rowRect(int step) const;   // -1 if it isn't on screen
    void keepInView();

    void drawHeader(QPainter &p, const QVector<Column> &cols) const;
    void drawThreadCard(QPainter &p, const Column &c) const;
    void drawObjectCard(QPainter &p, const Column &c) const;
    void drawRow(QPainter &p, int step, const QVector<Column> &cols) const;
    QString objectText(const State &state, int object) const;
    QString nameFor(int thread, double width) const;   // shorter if there is little room
};
