/*
 * RepoLift — sequential asynchronous workflow implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "core/Workflow.hpp"

#include <QTimer>

namespace rl {

Workflow::Workflow(QObject* parent)
    : QObject(parent)
{
}

void Workflow::addStep(const QString& title, Step step)
{
    m_steps.append({title, std::move(step)});
}

QString Workflow::stepTitle(int index) const
{
    return (index >= 0 && index < m_steps.size()) ? m_steps.at(index).title : QString();
}

void Workflow::start()
{
    if (m_running) {
        return;
    }
    m_index = -1;
    m_running = true;
    advance();
}

void Workflow::next()
{
    if (!m_running) {
        return;
    }
    emit stepFinished(m_index, true);
    advance();
}

void Workflow::fail(const QString& message)
{
    if (!m_running) {
        return;
    }
    m_running = false;
    emit stepFinished(m_index, false);
    emit finished(false, message);
}

void Workflow::cancel()
{
    if (!m_running) {
        return;
    }
    m_running = false;
    emit stepFinished(m_index, false);
    emit finished(false, tr("Cancelled."));
}

void Workflow::advance()
{
    ++m_index;
    if (m_index >= m_steps.size()) {
        m_running = false;
        emit finished(true, QString());
        return;
    }
    emit stepStarted(m_index, m_steps.at(m_index).title);
    // Defer to the event loop: keeps the stack flat and lets the UI repaint between steps.
    QTimer::singleShot(0, this, [this, index = m_index] {
        if (m_running && index == m_index) {
            m_steps.at(index).run(*this);
        }
    });
}

} // namespace rl
