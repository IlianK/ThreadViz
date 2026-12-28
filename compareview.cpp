#include "compareview.h"
#include "mapview.h"
#include "palette.h"
#include "core/examples.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
// How the random runs ended, as one bar
class OutcomeBar : public QWidget
{
public:
    OutcomeBar(const CheckResult &check, QWidget *parent) : QWidget(parent), check(check) { setFixedHeight(20); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const double good = width() * double(check.correctRuns) / std::max(1, check.runs);
        p.fillRect(rect(), Palette::kWrong.darker(115));
        p.fillRect(QRectF(0, 0, good, height()), Palette::kGood);
        p.setPen(Qt::white);
        const int percent = qRound(100.0 * check.correctRuns / std::max(1, check.runs));
        if (good > 50) p.drawText(QRectF(8, 0, good - 8, height()), Qt::AlignLeft | Qt::AlignVCenter, QString("%1%").arg(percent));
        if (width() - good > 50)
            p.drawText(QRectF(good, 0, width() - good - 8, height()), Qt::AlignRight | Qt::AlignVCenter, QString("%1%").arg(100 - percent));
    }

private:
    CheckResult check;
};

QString shortName(Program::Result result)
{
    switch (result) {
    case Program::Result::Wrong:    return "Can go wrong";
    case Program::Result::Deadlock: return "Can deadlock";
    default:                        return "Always correct";
    }
}

QString number(int n) { return QLocale(QLocale::English).toString(n); }
}

CompareView::CompareView(QWidget *parent)
    : QWidget(parent)
    , grid(new QGridLayout(this))
{
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(10);
}

CompareView::~CompareView() = default;

void CompareView::setExample(const QString &example, int threads, int mapX, int mapY)
{
    qDeleteAll(findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly));
    entries.clear();
    const QVector<Examples::Version> versions = Examples::versions(example);
    int correct = 0;
    const int columns = versions.size() == 4 ? 2 : 3;
    for (int i = 0; i < versions.size(); ++i) {
        Entry entry;
        entry.program = std::make_unique<Program>(Examples::create(example, versions[i].key, threads));
        if (mapX >= 0) {
            entry.graph = std::make_unique<StateGraph>(*entry.program);
            entry.map = std::make_unique<ProgressMap>(*entry.program, *entry.graph, mapX, mapY);
        }
        const CheckResult check = Checker::check(*entry.program);
        correct += check.isCorrect();
        entries.push_back(std::move(entry));
        grid->addWidget(createCard(entries.back(), check, versions.size() <= 3 ? 210 : 150), i / columns, i % columns);
    }
    for (int c = 0; c < 3; ++c) grid->setColumnStretch(c, c < columns ? 1 : 0);
    emit checked(QString("%1 of %2 versions are correct in every possible order").arg(correct).arg(versions.size()));
}

QWidget *CompareView::createCard(const Entry &entry, const CheckResult &check, int mapSize)
{
    const Program &program = *entry.program;
    auto *card = new QWidget(this);
    card->setObjectName("card");
    card->setAttribute(Qt::WA_StyledBackground);
    card->setStyleSheet("#card { background: #1e2028; border-radius: 8px; } QLabel { color: #e1e5ee; }");
    auto *v = new QVBoxLayout(card);
    v->setContentsMargins(14, 12, 14, 12);
    v->setSpacing(7);

    auto *header = new QHBoxLayout;
    auto *name = new QLabel("<b>" + program.name.toHtmlEscaped() + "</b>", card);
    QFont f = name->font();
    f.setPointSizeF(f.pointSizeF() * 1.12);
    name->setFont(f);
    auto *badge = new QLabel(shortName(check.isCorrect() ? Program::Result::Correct : check.problems.value(0).result), card);
    badge->setStyleSheet(QString("padding: 2px 9px; border-radius: 9px; font-weight: bold; color: white; background: %1;")
                             .arg(check.isCorrect() ? "#2f9e5b" : "#b03c3c"));
    header->addWidget(name);
    header->addStretch();
    header->addWidget(badge);
    v->addLayout(header);

    auto addText = [&](const QString &text, bool quiet) {
        auto *l = new QLabel(text, card);
        l->setWordWrap(true);
        if (quiet) l->setStyleSheet("color: #a0a6b4;");
        v->addWidget(l);
        return l;
    };
    addText(program.about, false);

    // The map and the numbers side by side, or one below the other if there is room
    QBoxLayout *body = mapSize > 150 ? static_cast<QBoxLayout *>(new QVBoxLayout) : new QHBoxLayout;
    body->setSpacing(12);
    if (entry.map) {
        auto *map = new MapView(card);
        map->setCompact(true);
        map->setMap(entry.program.get(), entry.graph.get(), entry.map.get());
        map->setFixedSize(mapSize, mapSize);
        map->setToolTip(QString("Every order of %1 (right) and %2 (up).\nRed: from here it goes wrong. Hatched: no order gets here.")
                            .arg(program.threadName(entry.map->threadX()), program.threadName(entry.map->threadY())));
        body->addWidget(map, 0, mapSize > 150 ? Qt::AlignHCenter : Qt::AlignTop);
    }
    auto *numbers = new QVBoxLayout;
    numbers->setSpacing(6);
    auto *runs = new QLabel(QString("%1 random runs").arg(number(check.runs)), card);
    runs->setStyleSheet("color: #a0a6b4;");
    numbers->addWidget(runs);
    numbers->addWidget(new OutcomeBar(check, card));
    QString facts = QString("Every order: %1 states").arg(number(check.states));
    if (check.mostInside > 0)
        facts += QString("\nUp to %1 thread%2 in the critical section at once").arg(check.mostInside).arg(check.mostInside == 1 ? "" : "s");
    auto *factLabel = new QLabel(facts, card);
    factLabel->setWordWrap(true);
    factLabel->setStyleSheet("color: #a0a6b4;");
    numbers->addWidget(factLabel);
    numbers->addStretch();
    body->addLayout(numbers, 1);
    v->addLayout(body);

    if (!check.problems.isEmpty()) {
        const CheckResult::Problem problem = check.problems.first();
        addText(problem.text, false);
        auto *show = new QPushButton(QString("Show it (%1 steps)").arg(problem.order.size()), card);
        show->setMinimumHeight(32);
        show->setToolTip("Watch the shortest order that goes wrong");
        const QString version = program.key;
        connect(show, &QPushButton::clicked, this, [this, version, problem] { emit showProblem(version, problem.order); });
        v->addWidget(show);
    }
    v->addStretch();
    return card;
}
