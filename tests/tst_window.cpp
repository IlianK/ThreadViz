#include "mainwindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSlider>
#include <QStandardPaths>
#include <QtTest>

// Uses the window like a person would. Nothing is compared here: it must just never crash.
class TestWindow : public QObject
{
    Q_OBJECT

private:
    static QString nameOf(QWidget *w)
    {
        if (auto *b = qobject_cast<QAbstractButton *>(w)) return b->text();
        return w->metaObject()->className();
    }

    // Everything that can be clicked or changed, in a fixed order
    static QList<QWidget *> controls(MainWindow &window)
    {
        QList<QWidget *> list;
        for (QWidget *w : window.findChildren<QWidget *>())
            if (qobject_cast<QPushButton *>(w) || qobject_cast<QComboBox *>(w) || qobject_cast<QCheckBox *>(w)
                || qobject_cast<QSlider *>(w) || w->inherits("ThreadView") || w->inherits("MapView") || w->inherits("StepsView"))
                list << w;
        return list;
    }

    static void use(QWidget *w, QRandomGenerator &random)
    {
        if (!w->isVisible() || !w->isEnabled()) return;
        if (auto *button = qobject_cast<QAbstractButton *>(w)) {
            button->click();
        } else if (auto *combo = qobject_cast<QComboBox *>(w)) {
            if (combo->count() < 2) return;
            combo->setCurrentIndex((combo->currentIndex() + 1 + int(random.bounded(combo->count() - 1))) % combo->count());
        } else if (auto *slider = qobject_cast<QSlider *>(w)) {
            slider->setValue(int(random.bounded(101)));
        } else {
            const QPoint at(int(random.bounded(qMax(1, w->width()))), int(random.bounded(qMax(1, w->height()))));
            QTest::mouseMove(w, at);
            QTest::mouseClick(w, Qt::LeftButton, Qt::NoModifier, at);
        }
    }

private slots:
    // Scores from the game go to a test folder, not to the real settings
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    // Each control is the first thing used in a new window
    void everyControlFirst()
    {
        QRandomGenerator random(1);
        const int count = int(MainWindow().findChildren<QWidget *>().size());
        for (int i = 0; i < count; ++i) {
            MainWindow window;
            const QList<QWidget *> list = controls(window);
            if (i >= list.size()) return;
            window.show();
            qInfo().noquote() << "First:" << nameOf(list[i]);
            use(list[i], random);
            QTest::qWait(20);
        }
    }

    void randomUse()
    {
        for (quint32 seed = 1; seed <= 6; ++seed) {
            QRandomGenerator random(seed);
            MainWindow window;
            window.show();
            for (int i = 0; i < 250; ++i) {
                const QList<QWidget *> list = controls(window);
                use(list[random.bounded(int(list.size()))], random);
                QTest::qWait(random.bounded(10) == 0 ? 120 : 2);
            }
        }
    }
};

QTEST_MAIN(TestWindow)
#include "tst_window.moc"
