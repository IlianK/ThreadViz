#include "mainwindow.h"
#include "codedrawer.h"
#include "compareview.h"
#include "mapview.h"
#include "palette.h"
#include "stepsview.h"
#include "threadview.h"
#include "core/checker.h"
#include "core/examples.h"

#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QRandomGenerator>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QtMath>
#include <algorithm>

namespace {
const char *kSelectedStyle = "background-color: #4e6ef2; color: white; font-weight: bold;";

struct Group {
    const char *label;
    const char *tip;
    QStringList keys;
};
const QVector<Group> kGroups = {
    {"Shared data", "Several threads use the same variables", {"Counter", "ReadersWriters"}},
    {"Locks", "Only one thread may be somewhere at a time", {"Philosophers", "Peterson"}},
    {"Waiting for others", "Threads sleep until another one wakes them up", {"ProducerConsumer"}},
};

// The icon in the colour of the button's text, so it's visible on light and dark desktops
QIcon tinted(const QString &file, const QColor &color, bool mirrored)
{
    QPixmap pixmap = QIcon(file).pixmap(QSize(50, 50));
    QPainter p(&pixmap);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.fillRect(pixmap.rect(), color);
    p.end();
    return QIcon(mirrored ? pixmap.transformed(QTransform::fromScale(-1, 1)) : pixmap);
}

QPushButton *toolButton(const QString &text, const QString &icon, QWidget *parent, bool mirrored = false)
{
    auto *b = new QPushButton(tinted(":/icons/icons/" + icon, parent->palette().color(QPalette::ButtonText), mirrored), text, parent);
    b->setIconSize(QSize(25, 25));
    b->setMinimumSize(90, 36);
    b->setMaximumHeight(36);
    return b;
}

QLabel *groupLabel(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    QFont f = l->font();
    f.setBold(true);
    l->setFont(f);
    l->setAlignment(Qt::AlignCenter);
    return l;
}

// A small sample for the legend
enum class Sample { Fill, Hatch, Dashed, Dotted, Bar };
QPixmap swatch(const QColor &c, Sample kind)
{
    QPixmap pm(16, 14);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    switch (kind) {
    case Sample::Fill:
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRoundedRect(QRectF(1.5, 0.5, 13, 13), 2, 2);
        break;
    case Sample::Hatch:
        p.fillRect(QRectF(1.5, 0.5, 13, 13), Palette::kWall);
        p.setPen(QPen(Palette::kLine, 1));
        for (int d = -12; d < 14; d += 4) p.drawLine(QPointF(1.5 + d, 0.5), QPointF(14.5 + d, 13.5));
        p.setPen(QPen(Palette::kLine, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(1.5, 0.5, 13, 13));
        break;
    case Sample::Dashed:
    case Sample::Dotted:
        p.setPen(QPen(c, 2.5, kind == Sample::Dashed ? Qt::DashLine : Qt::DotLine, Qt::FlatCap));
        p.drawLine(QPointF(8, 0), QPointF(8, 14));
        break;
    case Sample::Bar:
        p.setPen(QPen(c, 6, Qt::SolidLine, Qt::FlatCap));
        p.drawLine(QPointF(8, 0), QPointF(8, 14));
        break;
    }
    return pm;
}
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle("ThreadViz");
    timer = new QTimer(this);
    timer->setTimerType(Qt::PreciseTimer);
    connect(timer, &QTimer::timeout, this, [this] {
        simulation->next();
        if (simulation->isOver()) pause();
        refresh();
    });

    auto *central = new QWidget(this);
    auto *columns = new QHBoxLayout(central);
    columns->setContentsMargins(9, 9, 9, 0);
    columns->setSpacing(12);

    // The map (or the table) and the steps sit in a host that the pseudocode drawer slides over
    pages = new QStackedWidget(central);
    auto *watch = new QWidget(pages);
    auto *watchLayout = new QVBoxLayout(watch);
    watchLayout->setContentsMargins(0, 0, 0, 0);
    watchLayout->setSpacing(6);
    auto *host = new QWidget(watch);
    hostLayout = new QHBoxLayout(host);
    hostLayout->setContentsMargins(0, 0, 0, 0);
    hostLayout->setSpacing(8);
    picture = new QStackedWidget(host);
    mapView = new MapView(picture);
    tableView = new ThreadView(picture);
    tableView->setShowVerdict(false);
    picture->addWidget(mapView);
    picture->addWidget(tableView);
    stepsView = new StepsView(host);
    hostLayout->addWidget(picture, 5);
    hostLayout->addWidget(stepsView, 6);
    codeDrawer = new CodeDrawer(host);
    codeDrawer->code()->setToolTip("The line that was run last is highlighted.\nEach dot is a thread, next to the line it runs next.");
    codeDrawer->setExpanded(false, false);

    verdictLabel = new QLabel(watch);
    verdictLabel->setAlignment(Qt::AlignCenter);
    verdictLabel->setMinimumHeight(32);
    QSizePolicy keep = verdictLabel->sizePolicy();
    keep.setRetainSizeWhenHidden(true);
    keep.setHorizontalPolicy(QSizePolicy::Ignored);
    verdictLabel->setSizePolicy(keep);
    watchLayout->addWidget(host, 1);
    watchLayout->addWidget(verdictLabel);
    compareView = new CompareView(pages);
    pages->addWidget(watch);
    pages->addWidget(compareView);

    auto *right = new QVBoxLayout;
    right->setSpacing(6);
    right->addWidget(createToolbar());
    right->addWidget(createStatsRow());
    right->addWidget(pages, 1);
    right->addWidget(legend = createLegend());
    columns->addWidget(createSidebar());
    columns->addLayout(right, 1);
    setCentralWidget(central);

    connect(codeDrawer, &CodeDrawer::coveredWidthChanged, this, [this](int w) { hostLayout->setContentsMargins(0, 0, w, 0); });
    hostLayout->setContentsMargins(0, 0, codeDrawer->coveredWidth(), 0);
    connect(mapView, &MapView::threadChosen, this, &MainWindow::runThread);
    connect(mapView, &MapView::pointClicked, this, &MainWindow::goToPlace);
    connect(tableView, &ThreadView::threadChosen, this, &MainWindow::runThread);
    connect(stepsView, &StepsView::threadChosen, this, &MainWindow::runThread);
    connect(stepsView, &StepsView::stepClicked, this, [this](int step) {
        pause();
        simulation->goTo(step);
        refresh();
    });
    connect(compareView, &CompareView::showProblem, this, &MainWindow::showProblem);
    connect(compareView, &CompareView::checked, this, [this](const QString &s) { statusBar()->showMessage(s); });

    onSpeedChanged(speedSlider->value());
    selectExample("Counter");
    resize(1280, 800);
}

// --- Sidebar ---------------------------------------------------------------

QWidget *MainWindow::createSidebar()
{
    auto *content = new QWidget;
    auto *v = new QVBoxLayout(content);
    v->setContentsMargins(0, 0, 4, 0);
    v->setSpacing(5);

    auto *title = new QLabel("ThreadViz", content);
    QFont f = title->font();
    f.setPointSize(15);
    f.setBold(true);
    title->setFont(f);
    title->setAlignment(Qt::AlignCenter);
    v->addWidget(title);

    for (const Group &group : kGroups) {
        QLabel *label = groupLabel(group.label, content);
        label->setToolTip(group.tip);
        v->addWidget(label);
        for (const QString &key : group.keys) {
            auto *b = new QPushButton(Examples::displayName(key), content);
            b->setToolTip(Examples::about(key));
            exampleButtons.insert(b, key);
            connect(b, &QPushButton::clicked, this, [this, key] { selectExample(key); });
            v->addWidget(b);
        }
    }

    v->addWidget(groupLabel("Compare", content));
    compareButton = new QPushButton("Compare all", content);
    compareButton->setToolTip("All versions side by side, each checked in every possible order");
    v->addWidget(compareButton);
    v->addWidget(groupLabel("Game", content));
    gameButton = new QPushButton("Break it", content);
    gameButton->setToolTip("You decide who runs next. Make the program go wrong in as few steps as you can");
    v->addWidget(gameButton);
    for (QPushButton *b : {compareButton, gameButton}) {
        b->setCheckable(true);
        b->setStyleSheet(QString("QPushButton:checked { %1 }").arg(kSelectedStyle));
    }
    connect(compareButton, &QPushButton::clicked, this, [this](bool on) { setMode(on ? Mode::Compare : Mode::Watch); });
    connect(gameButton, &QPushButton::clicked, this, [this](bool on) { setMode(on ? Mode::Game : Mode::Watch); });

    v->addSpacing(6);
    auto *options = new QWidget(content);
    auto *grid = new QGridLayout(options);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setVerticalSpacing(5);
    grid->addWidget(groupLabel("Options", options), 0, 0, 1, 2);
    threadsCombo = new QComboBox(options);
    threadsCombo->setToolTip("How many threads take part");
    connect(threadsCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] {
        fillThreadPairs();
        load();
    });
    grid->addWidget(new QLabel("Threads", options), 1, 0);
    grid->addWidget(threadsCombo, 1, 1);
    orderCombo = new QComboBox(options);
    orderCombo->addItems({"Random", "Take turns", "One by one", "You choose"});
    orderCombo->setToolTip("Who runs next, after every line.\n"
                           "Take turns: one line each. One by one: each thread runs until it has to wait.\n"
                           "You choose: click a thread, or one of the circles on the map.");
    connect(orderCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] { newOrder(); });
    grid->addWidget(new QLabel("Order", options), 2, 0);
    grid->addWidget(orderCombo, 2, 1);
    pairCombo = new QComboBox(options);
    pairCombo->setToolTip("The two threads on the map. The others run too, without moving the point.");
    connect(pairCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] {
        loadMap();
        refresh();
    });
    grid->addWidget(pairLabel = new QLabel("Map", options), 3, 0);
    grid->addWidget(pairCombo, 3, 1);
    grid->setColumnStretch(1, 1);
    v->addWidget(options);
    v->addStretch();

    auto *scroll = new QScrollArea(this);
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFixedWidth(196);
    return scroll;
}

// --- Toolbar, numbers and legend -------------------------------------------

QWidget *MainWindow::createToolbar()
{
    auto *row = new QWidget(this);
    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(6);

    versionCombo = new QComboBox(row);
    versionCombo->setMinimumHeight(36);
    versionCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    versionCombo->setToolTip("Different versions of the same program. Some of them are broken.");
    connect(versionCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] { load(); });

    newOrderButton = toolButton("New order", "shuffle-svgrepo-com.svg", row);
    newOrderButton->setToolTip("Start again, with the threads in another random order");
    restartButton = toolButton("Restart", "restart-svgrepo-com.svg", row);
    restartButton->setToolTip("Start again in the same order");
    backButton = toolButton("Back", "rewind-forward-svgrepo-com.svg", row, true);
    backButton->setToolTip("Take back one step");
    playButton = toolButton("Play", "play-svgrepo-com.svg", row);
    pauseButton = toolButton("Pause", "pause-svgrepo-com.svg", row);
    stepButton = toolButton("Step", "rewind-forward-svgrepo-com.svg", row);
    stepButton->setToolTip("One thread runs one line");
    giveUpButton = new QPushButton("Give up", row);
    giveUpButton->setMinimumSize(90, 36);
    giveUpButton->setToolTip("Show the shortest way to break it, or that there is none");

    connect(newOrderButton, &QPushButton::clicked, this, &MainWindow::newOrder);
    connect(restartButton, &QPushButton::clicked, this, [this] {
        pause();
        if (mode == Mode::Game) {
            newOrder();
            return;
        }
        simulation->restart();
        refresh();
    });
    connect(backButton, &QPushButton::clicked, this, [this] {
        pause();
        simulation->back();
        refresh();
    });
    connect(playButton, &QPushButton::clicked, this, &MainWindow::play);
    connect(pauseButton, &QPushButton::clicked, this, [this] {
        pause();
        refresh();
    });
    connect(stepButton, &QPushButton::clicked, this, [this] {
        pause();
        simulation->next();
        refresh();
    });
    connect(giveUpButton, &QPushButton::clicked, this, &MainWindow::giveUp);

    h->addWidget(versionCombo);
    for (QPushButton *b : {newOrderButton, restartButton, playButton, pauseButton, backButton, stepButton, giveUpButton})
        h->addWidget(b);
    h->addStretch();
    return row;
}

QWidget *MainWindow::createStatsRow()
{
    auto *row = new QWidget(this);
    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(10);
    h->addWidget(speedLabel = new QLabel("Speed", row));
    speedSlider = new QSlider(Qt::Horizontal, row);
    speedSlider->setRange(0, 100);
    speedSlider->setValue(30);
    speedSlider->setFixedWidth(180);
    connect(speedSlider, &QSlider::valueChanged, this, &MainWindow::onSpeedChanged);
    h->addWidget(speedSlider);
    stepLabel = new QLabel(row);
    stepLabel->setMinimumWidth(95);
    stepLabel->setAlignment(Qt::AlignCenter);
    h->addWidget(stepLabel);
    bestLabel = new QLabel(row);
    h->addWidget(bestLabel);
    aboutLabel = new QLabel(row);
    aboutLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    h->addWidget(aboutLabel, 1);
    return row;
}

QWidget *MainWindow::createLegend()
{
    auto *box = new QWidget(this);
    auto *row = new QHBoxLayout(box);
    row->setContentsMargins(0, 2, 0, 4);
    row->setSpacing(5);
    auto add = [&](QWidget *parent, QHBoxLayout *layout, const QPixmap &icon, const QString &text, const QString &tip) {
        auto *i = new QLabel(parent);
        i->setPixmap(icon);
        auto *t = new QLabel(text, parent);
        i->setToolTip(tip);
        t->setToolTip(tip);
        layout->addWidget(i);
        layout->addWidget(t);
        layout->addSpacing(10);
    };

    mapLegend = new QWidget(box);
    auto *m = new QHBoxLayout(mapLegend);
    m->setContentsMargins(0, 0, 0, 0);
    m->setSpacing(5);
    m->addWidget(new QLabel("Map:", mapLegend));
    add(mapLegend, m, swatch(Palette::kWall, Sample::Hatch), "Can't get there", "No order gets both threads this far at the same time");
    add(mapLegend, m, swatch(Palette::kLost, Sample::Fill), "Too late", "Every order that gets here ends wrong");
    add(mapLegend, m, swatch(QColor(Palette::kLost.red(), Palette::kLost.green(), Palette::kLost.blue(), 60), Sample::Fill),
        "Depends", "Some orders that get here end wrong, others don't");
    add(mapLegend, m, swatch(Palette::kWrong, Sample::Fill), "Goes wrong", "Here it goes wrong, or the threads get stuck");
    add(mapLegend, m, swatch(Palette::kSealed, Sample::Fill), "No way back", "The step after which this run can't end correctly");
    row->addWidget(mapLegend);
    row->addSpacing(8);
    row->addWidget(new QLabel("Steps:", box));
    add(box, row, swatch(Palette::kWaiting, Sample::Dashed), "Waits", "Waits for a lock, or checks again and again");
    add(box, row, swatch(QColor(110, 145, 220), Sample::Dotted), "Asleep", "Sleeps until another thread wakes it up");
    add(box, row, swatch(Palette::thread(0), Sample::Bar), "Critical section", "Inside the part that only one may run at a time");
    row->addStretch();
    return box;
}

// --- What is on screen -----------------------------------------------------

bool MainWindow::isChoosing() const
{
    return mode == Mode::Game || (orderCombo->currentIndex() == int(Order::Choose) && !showsProblem);
}

bool MainWindow::showsMap() const
{
    const Program &program = simulation->program();
    return !(program.ring && program.threads.size() >= 3);
}

void MainWindow::selectExample(const QString &key)
{
    example = key;
    for (auto it = exampleButtons.cbegin(); it != exampleButtons.cend(); ++it)
        it.key()->setStyleSheet(it.value() == key ? kSelectedStyle : "");
    {
        const QSignalBlocker b1(versionCombo), b2(threadsCombo);
        versionCombo->clear();
        for (const Examples::Version &v : Examples::versions(key)) versionCombo->addItem(v.name, v.key);
        QVector<int> counts = Examples::threadCounts(key);
        const int usual = counts.first();
        std::sort(counts.begin(), counts.end());
        threadsCombo->clear();
        for (int n : counts) threadsCombo->addItem(QString::number(n), n);
        threadsCombo->setCurrentIndex(threadsCombo->findData(usual));
        threadsCombo->setEnabled(counts.size() > 1);
    }
    fillThreadPairs();
    load();
}

// Every pair of threads, for the map; the program says which one is the most interesting
void MainWindow::fillThreadPairs()
{
    const QSignalBlocker blocker(pairCombo);
    const Program program = Examples::create(example, versionCombo->currentData().toString(), threadsCombo->currentData().toInt());
    pairCombo->clear();
    for (int a = 0; a < program.threads.size(); ++a)
        for (int b = a + 1; b < program.threads.size(); ++b)
            pairCombo->addItem(QString::fromUtf8("%1 → / %2 ↑").arg(program.threadName(a), program.threadName(b)), QPoint(a, b));
    pairCombo->setCurrentIndex(std::max(0, pairCombo->findData(QPoint(program.mapX, program.mapY))));
}

void MainWindow::load()
{
    timer->stop();
    const int threads = threadsCombo->currentData().toInt();
    auto next = std::make_unique<Simulation>(Examples::create(example, versionCombo->currentData().toString(), threads));
    mapView->setRun(nullptr);
    mapView->setMap(nullptr, nullptr, nullptr);
    stepsView->setSimulation(next.get());
    tableView->setSimulation(next.get());
    simulation = std::move(next);
    graph = std::make_unique<StateGraph>(simulation->program());
    shortestBreak = -1;
    loadMap();

    QVector<CodeView::Section> sections;
    for (const Role &role : simulation->program().roles) {
        QStringList lines;
        for (const Line &l : role.lines) lines << l.text;
        sections.append({role.name, lines});
    }
    codeDrawer->setCode(sections);
    newOrder();
    if (mode == Mode::Compare) setMode(Mode::Compare);
}

void MainWindow::loadMap()
{
    if (!simulation) return;
    const QPoint pair = pairCombo->currentData().toPoint();
    map = std::make_unique<ProgressMap>(simulation->program(), *graph, pair.x(), pair.y());
    mapView->setMap(&simulation->program(), graph.get(), map.get());
    mapView->setRun(simulation.get());
    picture->setCurrentIndex(showsMap() ? 0 : 1);
    // The table shows the forks itself; many threads need more room for their steps
    stepsView->setShowObjects(showsMap());
    const bool crowded = showsMap() && simulation->program().threads.size() > 2;
    hostLayout->setStretch(0, crowded ? 4 : 5);
    hostLayout->setStretch(1, crowded ? 7 : 6);
}

void MainWindow::setMode(Mode m)
{
    pause();
    mode = m;
    compareButton->setChecked(m == Mode::Compare);
    gameButton->setChecked(m == Mode::Game);
    pages->setCurrentIndex(m == Mode::Compare ? 1 : 0);
    if (m == Mode::Compare) {
        const QPoint pair = pairCombo->currentData().toPoint();
        compareView->setExample(example, threadsCombo->currentData().toInt(), showsMap() ? pair.x() : -1, pair.y());
    } else {
        statusBar()->clearMessage();
    }
    if (m != Mode::Compare) newOrder();
    refresh();
}

// The shortest order that goes wrong, from Compare all
void MainWindow::showProblem(const QString &version, const QVector<int> &order)
{
    // Not from within the click: the card with the button is about to be replaced
    QTimer::singleShot(0, this, [this, version, order] {
        mode = Mode::Watch;
        compareButton->setChecked(false);
        pages->setCurrentIndex(0);
        versionCombo->setCurrentIndex(versionCombo->findData(version));
        load();
        showsProblem = true;
        simulation->follow(order);
        play();
        statusBar()->showMessage(QString("The shortest order that goes wrong: %1 steps").arg(order.size()));
    });
}

void MainWindow::newOrder()
{
    timer->stop();
    showsProblem = gaveUp = scored = false;
    const auto kind = orderCombo->currentIndex() == int(Order::TakeTurns)  ? Scheduler::Order::TakeTurns
                      : orderCombo->currentIndex() == int(Order::OneByOne) ? Scheduler::Order::OneByOne
                                                                           : Scheduler::Order::Random;
    simulation->setOrder(kind, QRandomGenerator::global()->generate());
    if (mode != Mode::Compare) statusBar()->clearMessage();
    refresh();
}

void MainWindow::play()
{
    if (simulation->isOver()) simulation->restart();
    timer->start();
    refresh();
}

void MainWindow::pause() { timer->stop(); }

void MainWindow::runThread(int thread)
{
    if (!isChoosing() || timer->isActive() || gaveUp) return;
    if (simulation->run(thread)) scored = false;
    refresh();
}

// Clicked on the map: go to the first time this run was there, or along a shortest way
void MainWindow::goToPlace(int x, int y)
{
    if (mode == Mode::Game && !simulation->isOver() && !gaveUp) return;
    pause();
    for (int step = 0; step <= simulation->knownSteps(); ++step)
        if (map->pointOf(simulation->state(step)) == QPoint(x, y)) {
            simulation->goTo(step);
            refresh();
            return;
        }
    const QVector<int> order = graph->orderTo(map->cell(x, y).first);
    showsProblem = true;
    simulation->follow(order);
    while (simulation->steps() < order.size() && simulation->next()) {}
    statusBar()->showMessage(QString("A shortest way there: %1 steps").arg(order.size()));
    refresh();
}

void MainWindow::giveUp()
{
    pause();
    gaveUp = true;
    const CheckResult check = Checker::check(simulation->program(), 0);
    if (check.problems.isEmpty()) {
        statusBar()->showMessage(QString("Nobody can break this version: none of its %1 states goes wrong, in any order")
                                     .arg(QLocale(QLocale::English).toString(check.states)));
        refresh();
        return;
    }
    simulation->follow(check.problems.first().order);
    timer->start();
    statusBar()->showMessage(QString("The shortest way to break it: %1 steps").arg(check.problems.first().order.size()));
    refresh();
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    const int thread = event->key() - Qt::Key_1;
    if (thread >= 0 && thread < 9 && thread < simulation->program().threads.size() && mode != Mode::Compare) {
        runThread(thread);
        return;
    }
    QMainWindow::keyPressEvent(event);
}

// --- Whether it can still end well -----------------------------------------

int MainWindow::sealedStep() const
{
    if (!graph->isComplete()) return -1;
    for (int i = 1; i <= simulation->steps(); ++i)
        if (graph->isDoomed(simulation->state(i)) && !graph->isDoomed(simulation->state(i - 1))) return i - 1;
    return -1;
}

int MainWindow::causeOf(int step) const
{
    if (step < 0) return -1;
    const Effect &sealed = simulation->effect(step);
    QVector<int> touched = sealed.reads + sealed.writes;
    for (int i = step - 1; i >= 0; --i) {
        if (simulation->threadOf(i) == simulation->threadOf(step)) continue;
        const Effect &e = simulation->effect(i);
        for (int o : e.reads + e.writes)
            if (touched.contains(o)) return i;
    }
    return -1;
}

QString MainWindow::bestKey() const
{
    return QString("best/%1/%2/%3").arg(example, simulation->program().key).arg(simulation->program().threads.size());
}

void MainWindow::scoreBreak()
{
    if (scored || gaveUp || mode != Mode::Game) return;
    scored = true;
    QSettings settings("ThreadViz", "ThreadViz");
    const int best = settings.value(bestKey(), 0).toInt();
    if (best == 0 || simulation->steps() < best) settings.setValue(bestKey(), simulation->steps());
}

// --- Refresh ---------------------------------------------------------------

void MainWindow::refresh()
{
    const bool comparing = mode == Mode::Compare, game = mode == Mode::Game, running = timer->isActive();
    const Program &program = simulation->program();
    const State &state = simulation->state();
    const Program::Verdict verdict = simulation->verdict();
    const bool broken = verdict.result == Program::Result::Wrong || verdict.result == Program::Result::Deadlock;
    if (game && broken) scoreBreak();

    // Toolbar
    versionCombo->setVisible(!comparing);
    for (QPushButton *b : {newOrderButton, playButton, pauseButton, stepButton}) b->setVisible(!comparing && !game);
    for (QPushButton *b : {restartButton, backButton}) b->setVisible(!comparing);
    giveUpButton->setVisible(game);
    giveUpButton->setEnabled(!gaveUp && !broken);
    for (QWidget *w : {static_cast<QWidget *>(speedLabel), static_cast<QWidget *>(speedSlider), static_cast<QWidget *>(stepLabel)})
        w->setVisible(!comparing);
    speedLabel->setVisible(!comparing && !game);
    speedSlider->setVisible(!comparing && !game);
    legend->setVisible(!comparing);
    mapLegend->setVisible(showsMap());
    orderCombo->setEnabled(!comparing && !game);
    pairCombo->setVisible(showsMap() && pairCombo->count() > 1);
    pairLabel->setVisible(pairCombo->isVisible());
    newOrderButton->setEnabled(showsProblem || orderCombo->currentIndex() == int(Order::Random));
    playButton->setEnabled(!running && !isChoosing());
    pauseButton->setEnabled(running);
    backButton->setEnabled(simulation->steps() > 0 && !running);
    stepButton->setEnabled(!simulation->isOver() && !isChoosing());

    // Numbers and goal
    stepLabel->setText(game ? QString("Your steps: %1").arg(simulation->steps()) : QString("Step: %1").arg(simulation->steps()));
    bestLabel->setVisible(game);
    if (game) {
        const int best = QSettings("ThreadViz", "ThreadViz").value(bestKey(), 0).toInt();
        bestLabel->setText(best ? QString("Your best: %1").arg(best) : QString());
        aboutLabel->setText("Break it: you decide who runs next. Make it go wrong in as few steps as you can.");
    } else {
        aboutLabel->setText(comparing ? Examples::about(example) : program.about);
    }
    aboutLabel->setToolTip(aboutLabel->text());

    // Can it still end well?
    const int sealed = comparing ? -1 : sealedStep();
    const int cause = causeOf(sealed);
    QString banner, color;
    if (verdict.result == Program::Result::Correct) {
        banner = verdict.text;
        color = "#2f9e5b";
        if (game && !gaveUp) banner = "It ended correctly. Go back and try another order, or give up.";
    } else if (broken) {
        banner = verdict.text;
        color = "#a83a3a";
        if (game && !gaveUp) {
            if (shortestBreak < 0) {
                shortestBreak = 0;
                for (const auto &problem : Checker::check(program, 0).problems)
                    if (!shortestBreak || problem.order.size() < shortestBreak) shortestBreak = int(problem.order.size());
            }
            banner = QString("Broken in %1 steps! The shortest way takes %2.   %3").arg(simulation->steps()).arg(shortestBreak).arg(verdict.text);
        }
    } else if (sealed >= 0) {
        banner = QString("Step %1 sealed it: whatever the threads do now, this run can't end correctly").arg(sealed + 1);
        if (cause >= 0) banner += QString(" (together with step %1)").arg(cause + 1);
        color = "#b0651f";
    } else if (isChoosing() && !running) {
        banner = QString("Choose who runs next: click a thread, a circle on the map, or press 1–%1").arg(program.threads.size());
        color = "#2a2d39";
    }
    verdictLabel->setVisible(!banner.isEmpty());
    verdictLabel->setText(banner);
    verdictLabel->setToolTip(banner);
    verdictLabel->setStyleSheet(QString("QLabel { background: %1; color: white; border-radius: 6px; padding: 4px 10px; font-weight: bold; }").arg(color));

    // Views
    const bool fog = game && !broken && !gaveUp && verdict.result != Program::Result::Correct;
    mapView->setFog(fog);
    mapView->setChoosing(isChoosing() && !running && !simulation->isOver());
    mapView->setSealed(sealed);
    mapView->update();
    stepsView->setChoosing(isChoosing() && !running);
    stepsView->setSealed(sealed, cause);
    tableView->setChoosing(isChoosing() && !running);
    tableView->update();

    QVector<CodeView::Marker> markers;
    for (int t = 0; t < program.threads.size(); ++t)
        if (!program.isDone(state, t)) markers.append({program.threads[t], program.lineOf(state, t), Palette::thread(t)});
    codeDrawer->code()->setMarkers(markers);
    const int last = simulation->lastThread();
    codeDrawer->code()->setCurrentLine(last < 0 ? -1 : program.threads[last],
                                       last < 0 ? -1 : simulation->effect(simulation->steps() - 1).line);
}

// 1 to 60 steps per second, exponential so both ends are usable
void MainWindow::onSpeedChanged(int value)
{
    const double sps = qPow(60.0, value / 100.0);
    timer->setInterval(qRound(1000 / sps));
    speedSlider->setToolTip(QString("%1 steps per second").arg(sps, 0, 'f', 1));
}
