#pragma once
#include "core/checker.h"
#include "core/progressmap.h"

#include <QWidget>
#include <memory>
#include <vector>

class QGridLayout;

// All versions of a program next to each other: each one checked in every possible order, with its map
class CompareView : public QWidget
{
    Q_OBJECT
public:
    explicit CompareView(QWidget *parent = nullptr);
    ~CompareView() override;

    // The map shows these two threads, or none if mapX is -1
    void setExample(const QString &example, int threads, int mapX, int mapY);

signals:
    void showProblem(const QString &version, const QVector<int> &order);
    void checked(const QString &summary);

private:
    struct Entry {
        std::unique_ptr<Program> program;
        std::unique_ptr<StateGraph> graph;
        std::unique_ptr<ProgressMap> map;
    };
    QGridLayout *grid;
    std::vector<Entry> entries;

    QWidget *createCard(const Entry &entry, const CheckResult &check, int mapSize);
};
