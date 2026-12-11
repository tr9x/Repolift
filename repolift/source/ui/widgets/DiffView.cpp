/*
 * RepoLift — diff viewer implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/widgets/DiffView.hpp"

#include "core/Theme.hpp"

#include <QEvent>
#include <QFontDatabase>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextEdit>

namespace rl {

namespace {
constexpr int kMaxColouredBlocks = 20000;

bool isMetaLine(const QString& line)
{
    return line.startsWith(QLatin1String("+++ ")) || line.startsWith(QLatin1String("--- "))
           || line.startsWith(QLatin1String("diff --git")) || line.startsWith(QLatin1String("index "))
           || line.startsWith(QLatin1String("new file")) || line.startsWith(QLatin1String("deleted file"))
           || line.startsWith(QLatin1String("similarity")) || line.startsWith(QLatin1String("rename "))
           || line.startsWith(QLatin1String("old mode")) || line.startsWith(QLatin1String("new mode"))
           || line.startsWith(QLatin1String("Binary files"));
}
}

DiffView::DiffView(QWidget* parent)
    : QPlainTextEdit(parent)
{
    setObjectName(QStringLiteral("DiffView"));
    setReadOnly(true);
    setUndoRedoEnabled(false);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
}

void DiffView::setDiffText(const QString& text)
{
    m_text = text;
    setPlainText(text);
    applyBands();
    moveCursor(QTextCursor::Start);
}

void DiffView::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::PaletteChange && !m_text.isEmpty()) {
        applyBands();
    }
    QPlainTextEdit::changeEvent(event);
}

void DiffView::applyBands()
{
    const QPalette& pal = palette();
    const QColor addedBackground = theme::withAlpha(theme::success(pal), 46);
    const QColor removedBackground = theme::withAlpha(theme::danger(pal), 46);
    const QColor hunkBackground = theme::withAlpha(theme::accent(pal), 34);

    QList<QTextEdit::ExtraSelection> selections;
    int blockCount = 0;
    for (QTextBlock block = document()->firstBlock(); block.isValid() && blockCount < kMaxColouredBlocks;
         block = block.next(), ++blockCount) {
        const QString line = block.text();
        QTextEdit::ExtraSelection selection;
        if (isMetaLine(line)) {
            selection.format.setForeground(theme::subtleText(pal));
            selection.format.setFontWeight(QFont::DemiBold);
        } else if (line.startsWith(QLatin1String("@@"))) {
            selection.format.setBackground(hunkBackground);
            selection.format.setForeground(theme::accent(pal));
        } else if (line.startsWith(QLatin1Char('+'))) {
            selection.format.setBackground(addedBackground);
        } else if (line.startsWith(QLatin1Char('-'))) {
            selection.format.setBackground(removedBackground);
        } else {
            continue;
        }
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.cursor = QTextCursor(block);
        selections.append(selection);
    }
    setExtraSelections(selections);
}

} // namespace rl
