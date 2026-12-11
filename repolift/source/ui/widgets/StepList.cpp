/*
 * RepoLift — step list implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/widgets/StepList.hpp"

#include "core/Theme.hpp"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

#include <algorithm>

namespace rl {

namespace {
const QStringList& spinnerFrames()
{
    static const QStringList frames{QStringLiteral("⠋"), QStringLiteral("⠙"), QStringLiteral("⠹"),
                                    QStringLiteral("⠸"), QStringLiteral("⠼"), QStringLiteral("⠴"),
                                    QStringLiteral("⠦"), QStringLiteral("⠧"), QStringLiteral("⠇"),
                                    QStringLiteral("⠏")};
    return frames;
}
}

StepList::StepList(QWidget* parent)
    : QWidget(parent)
{
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(6);
    m_spinner.setInterval(90);
    connect(&m_spinner, &QTimer::timeout, this, &StepList::tickSpinner);
}

void StepList::setSteps(const QStringList& titles)
{
    for (Row& row : m_rows) {
        row.glyph->deleteLater();
        row.text->deleteLater();
    }
    m_rows.clear();
    while (QLayoutItem* item = m_layout->takeAt(0)) {
        if (QLayout* inner = item->layout()) {
            delete inner;
        }
        delete item;
    }

    for (const QString& title : titles) {
        auto* line = new QHBoxLayout();
        line->setSpacing(10);
        Row row;
        row.glyph = new QLabel(this);
        row.glyph->setFixedWidth(20);
        row.glyph->setAlignment(Qt::AlignCenter);
        row.text = new QLabel(title, this);
        row.text->setWordWrap(true);
        line->addWidget(row.glyph);
        line->addWidget(row.text, 1);
        m_layout->addLayout(line);
        m_rows.append(row);
        paintRow(m_rows.last());
    }
    m_spinner.stop();
}

void StepList::setStepTitle(int index, const QString& title)
{
    if (index >= 0 && index < m_rows.size()) {
        m_rows[index].text->setText(title);
    }
}

void StepList::resetStates()
{
    for (Row& row : m_rows) {
        row.state = State::Pending;
        paintRow(row);
    }
    m_spinner.stop();
}

void StepList::setState(int index, State state)
{
    if (index < 0 || index >= m_rows.size()) {
        return;
    }
    m_rows[index].state = state;
    paintRow(m_rows[index]);

    const bool anyRunning = std::any_of(m_rows.cbegin(), m_rows.cend(),
                                        [](const Row& row) { return row.state == State::Running; });
    if (anyRunning && !m_spinner.isActive()) {
        m_spinner.start();
    } else if (!anyRunning) {
        m_spinner.stop();
    }
}

void StepList::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::PaletteChange) {
        for (Row& row : m_rows) {
            paintRow(row);
        }
    }
    QWidget::changeEvent(event);
}

void StepList::tickSpinner()
{
    m_frame = (m_frame + 1) % static_cast<int>(spinnerFrames().size());
    for (Row& row : m_rows) {
        if (row.state == State::Running) {
            row.glyph->setText(spinnerFrames().at(m_frame));
        }
    }
}

void StepList::paintRow(Row& row)
{
    const QPalette& pal = palette();
    QColor color = theme::subtleText(pal);
    QString glyph;
    bool bold = false;
    switch (row.state) {
    case State::Pending:
        glyph = QStringLiteral("○");
        break;
    case State::Running:
        glyph = spinnerFrames().at(m_frame);
        color = theme::accent(pal);
        bold = true;
        break;
    case State::Done:
        glyph = QStringLiteral("✓");
        color = theme::success(pal);
        break;
    case State::Failed:
        glyph = QStringLiteral("✗");
        color = theme::danger(pal);
        bold = true;
        break;
    case State::Skipped:
        glyph = QStringLiteral("–");
        break;
    }
    row.glyph->setText(glyph);
    row.glyph->setStyleSheet(QStringLiteral("color: %1; font-weight: 700; background: transparent;").arg(theme::hex(color)));
    QFont font = row.text->font();
    font.setBold(bold);
    row.text->setFont(font);
    row.text->setStyleSheet(row.state == State::Pending || row.state == State::Skipped
                                ? QStringLiteral("color: %1; background: transparent;").arg(theme::hex(theme::subtleText(pal)))
                                : QStringLiteral("background: transparent;"));
}

} // namespace rl
