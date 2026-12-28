#include "codeview.h"

#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetrics>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>

namespace {
constexpr int kPadding = 14;
constexpr int kGutter = 26;       // space for line numbers
constexpr int kDots = 70;         // space for the dots of five threads

const QColor kBackground(26, 28, 36, 240);
const QColor kBorder(60, 64, 80);
const QColor kText(215, 220, 230);
const QColor kLineNumber(100, 106, 122);
const QColor kKeyword(198, 120, 221);
const QColor kFunction(97, 175, 239);
const QColor kNumber(209, 154, 102);
const QColor kHighlight(78, 130, 245, 70);
const QColor kHighlightBar(78, 130, 245);

// First installed coding font that really is monospaced
QFont pickCodeFont()
{
    const QStringList preferred = {"JetBrains Mono", "Fira Code", "Fira Mono", "Ubuntu Mono",
                                   "DejaVu Sans Mono", "Liberation Mono"};
    for (const QString &family : preferred) {
        QFont f(family, 10);
        const QFontInfo info(f);
        if (info.family().compare(family, Qt::CaseInsensitive) == 0 && info.fixedPitch())
            return f;
    }
    QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    f.setStyleHint(QFont::Monospace);
    f.setPointSize(10);
    return f;
}

int indentLevel(const QString &line)
{
    int spaces = 0;
    while (spaces < line.size() && line[spaces] == ' ') ++spaces;
    return spaces / 2;
}

QColor tokenColor(const QString &token, const QString &line, int end)
{
    static const QSet<QString> keywords = {
        "while", "if", "repeat", "times", "and", "or", "not"};
    if (keywords.contains(token)) return kKeyword;
    if (token[0].isDigit()) return kNumber;
    if (token[0].isLetter() && end < line.size() && line[end] == '(') return kFunction;
    return kText;
}
}

CodeView::CodeView(QWidget *parent)
    : QWidget(parent)
    , codeFont(pickCodeFont())
    , titleFont(font())
{
    titleFont.setBold(true);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
}

void CodeView::setCode(const QVector<Section> &newSections)
{
    sections = newSections;
    markers.clear();
    currentSection = currentLine = -1;
    updateGeometry();
    update();
}

void CodeView::setMarkers(const QVector<Marker> &newMarkers)
{
    markers = newMarkers;
    update();
}

void CodeView::setCurrentLine(int section, int line)
{
    currentSection = section;
    currentLine = line;
    update();
}

QSize CodeView::sizeHint() const
{
    const QFontMetrics fm(codeFont);
    const int indent = fm.horizontalAdvance(QStringLiteral("    "));
    int widest = 0;
    for (const Section &section : sections)
        for (const QString &l : section.lines)
            widest = qMax(widest, kGutter + indentLevel(l) * indent + fm.horizontalAdvance(l.trimmed()));
    return QSize(widest + kDots + 2 * kPadding, 200);
}

QSize CodeView::minimumSizeHint() const
{
    return QSize(sizeHint().width(), 100);
}

void CodeView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), kBackground);
    p.fillRect(QRect(0, 0, 1, height()), kBorder);
    p.setRenderHints(QPainter::TextAntialiasing | QPainter::Antialiasing);

    const QFontMetrics fm(codeFont), tfm(titleFont);
    const int lineH = fm.height() + 8;
    const int indent = fm.horizontalAdvance(QStringLiteral("    "));
    static const QRegularExpression tokenRe(QStringLiteral("[A-Za-z_][A-Za-z0-9_]*|\\d+|\\s+|."));

    int y = kPadding;
    for (int s = 0; s < sections.size(); ++s) {
        p.setFont(titleFont);
        p.setPen(kText);
        p.drawText(kPadding, y + tfm.ascent(), sections[s].title);
        y += tfm.height() + 8;

        p.setFont(codeFont);
        const QStringList &lines = sections[s].lines;
        for (int i = 0; i < lines.size(); ++i) {
            if (s == currentSection && i == currentLine) {
                p.fillRect(QRect(0, y, width(), lineH), kHighlight);
                p.fillRect(QRect(0, y, 3, lineH), kHighlightBar);
            }
            const int baseline = y + (lineH + fm.ascent() - fm.descent()) / 2;
            const QString full = lines[i].trimmed();
            const int commentAt = full.indexOf(QStringLiteral("//"));
            const QString text = commentAt < 0 ? full : full.left(commentAt);
            p.setPen(kLineNumber);
            p.drawText(kPadding, baseline, QString::number(i + 1));

            // Draw token by token with simple syntax colours
            int x = kPadding + kGutter + indentLevel(lines[i]) * indent;
            auto it = tokenRe.globalMatch(text);
            while (it.hasNext()) {
                const auto m = it.next();
                const QString tok = m.captured();
                p.setPen(tokenColor(tok, text, m.capturedEnd()));
                p.drawText(x, baseline, tok);
                x += fm.horizontalAdvance(tok);
            }
            if (commentAt >= 0) {
                p.setPen(kLineNumber);
                p.drawText(x, baseline, full.mid(commentAt));
            }

            int dot = width() - kPadding - 4;
            p.setPen(Qt::NoPen);
            for (int m = markers.size() - 1; m >= 0; --m) {
                if (markers[m].section != s || markers[m].line != i) continue;
                p.setBrush(markers[m].color);
                p.drawEllipse(QPointF(dot, y + lineH / 2.0), 4.5, 4.5);
                dot -= 12;
            }
            y += lineH;
        }
        y += 18;
    }
}
