#pragma once
#include "core/progressmap.h"
#include "core/simulation.h"

#include <QHash>
#include <QMainWindow>
#include <memory>

class CodeDrawer;
class CompareView;
class MapView;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QSlider;
class QStackedWidget;
class QTimer;
class StepsView;
class ThreadView;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    enum class Mode { Watch, Compare, Game };
    enum class Order { Random, TakeTurns, OneByOne, Choose };   // same order as in the list

    QString example;
    std::unique_ptr<Simulation> simulation;
    std::unique_ptr<StateGraph> graph;
    std::unique_ptr<ProgressMap> map;
    QTimer *timer;
    Mode mode = Mode::Watch;
    bool showsProblem = false;   // follows an order from the check
    bool gaveUp = false;         // in the game
    bool scored = false;         // this break has been counted
    int shortestBreak = -1;      // steps, worked out when needed

    QStackedWidget *pages = nullptr;
    QStackedWidget *picture = nullptr;
    QHBoxLayout *hostLayout = nullptr;
    MapView *mapView = nullptr;
    ThreadView *tableView = nullptr;
    StepsView *stepsView = nullptr;
    CodeDrawer *codeDrawer = nullptr;
    CompareView *compareView = nullptr;
    QLabel *verdictLabel = nullptr;
    QWidget *legend = nullptr;
    QWidget *mapLegend = nullptr;

    QHash<QPushButton *, QString> exampleButtons;   // button -> example key
    QPushButton *compareButton = nullptr;
    QPushButton *gameButton = nullptr;
    QComboBox *threadsCombo = nullptr;
    QComboBox *orderCombo = nullptr;
    QComboBox *pairCombo = nullptr;
    QLabel *pairLabel = nullptr;
    QComboBox *versionCombo = nullptr;
    QPushButton *newOrderButton = nullptr;
    QPushButton *restartButton = nullptr;
    QPushButton *backButton = nullptr;
    QPushButton *playButton = nullptr;
    QPushButton *pauseButton = nullptr;
    QPushButton *stepButton = nullptr;
    QPushButton *giveUpButton = nullptr;
    QLabel *speedLabel = nullptr;
    QSlider *speedSlider = nullptr;
    QLabel *stepLabel = nullptr;
    QLabel *aboutLabel = nullptr;
    QLabel *bestLabel = nullptr;

    QWidget *createSidebar();
    QWidget *createToolbar();
    QWidget *createStatsRow();
    QWidget *createLegend();

    void selectExample(const QString &key);
    void fillThreadPairs();
    void load();                 // the chosen example, version and number of threads
    void loadMap();              // for the chosen pair of threads
    bool showsMap() const;
    void setMode(Mode m);
    void showProblem(const QString &version, const QVector<int> &order);
    void newOrder();
    void play();
    void pause();
    void runThread(int thread);
    void goToPlace(int x, int y);
    void giveUp();
    void refresh();
    void onSpeedChanged(int value);
    bool isChoosing() const;
    int sealedStep() const;      // the step after which the run can't end correctly, or -1
    int causeOf(int step) const; // an earlier step of another thread that touched the same things
    QString bestKey() const;
    void scoreBreak();
};
