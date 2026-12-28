#pragma once
#include <QColor>
#include <QStringList>
#include <QVector>
#include <QWidget>

// Shows the code of every role. Coloured dots mark the line that each thread runs next,
// and the line that was run last is highlighted.
class CodeView : public QWidget
{
    Q_OBJECT
public:
    struct Section {
        QString title;
        QStringList lines;
    };
    struct Marker {
        int section;
        int line;
        QColor color;
    };

    explicit CodeView(QWidget *parent = nullptr);

    void setCode(const QVector<Section> &sections);
    void setMarkers(const QVector<Marker> &markers);
    void setCurrentLine(int section, int line);   // -1 = no highlight

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QVector<Section> sections;
    QVector<Marker> markers;
    int currentSection = -1;
    int currentLine = -1;
    QFont codeFont;
    QFont titleFont;
};
