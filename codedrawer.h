#pragma once
#include "codeview.h"

#include <QWidget>

class QAbstractButton;
class QPropertyAnimation;

// Collapsible panel that slides over the right edge of its host widget;
// it reports the width it covers, so the content can make room for it.
class CodeDrawer : public QWidget
{
    Q_OBJECT
public:
    explicit CodeDrawer(QWidget *host);

    void setCode(const QVector<CodeView::Section> &sections);
    CodeView *code() const { return view; }

    bool isExpanded() const { return expanded; }
    void setExpanded(bool expand, bool animate = true);
    int coveredWidth() const;   // how much of the host's right edge it covers when settled

signals:
    void coveredWidthChanged(int width);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QWidget *host;
    CodeView *view;
    QAbstractButton *handle;
    QPropertyAnimation *slide;
    bool expanded = true;

    int panelWidth() const;
    int lastCovered = -1;
    QPoint targetPos() const;
    void notifyCovered();
    void relayout();
};
