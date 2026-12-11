/*
 * RepoLift — central activity log implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "core/ActivityLog.hpp"

namespace rl {

ActivityLog::ActivityLog(QObject* parent)
    : QObject(parent)
{
}

void ActivityLog::command(const QString& text) { emit entry(LogKind::Command, text); }
void ActivityLog::out(const QString& text) { emit entry(LogKind::Stdout, text); }
void ActivityLog::err(const QString& text) { emit entry(LogKind::Stderr, text); }
void ActivityLog::info(const QString& text) { emit entry(LogKind::Info, text); }
void ActivityLog::success(const QString& text) { emit entry(LogKind::Success, text); }
void ActivityLog::warning(const QString& text) { emit entry(LogKind::Warning, text); }
void ActivityLog::error(const QString& text) { emit entry(LogKind::Error, text); }
void ActivityLog::progressLine(const QString& text) { emit entry(LogKind::Progress, text); }

int ActivityLog::beginTask(const QString& title)
{
    const int id = m_nextId++;
    m_titles.insert(id, title);
    m_order.append(id);
    emit busyChanged(true, title);
    emit progressChanged(-1, title);
    return id;
}

void ActivityLog::endTask(int id, bool ok)
{
    if (!m_titles.contains(id)) {
        return;
    }
    const QString title = m_titles.take(id);
    m_order.removeAll(id);
    emit taskFinished(title, ok);
    if (m_order.isEmpty()) {
        emit busyChanged(false, QString());
        emit progressChanged(0, QString());
    } else {
        emit busyChanged(true, currentTitle());
        emit progressChanged(-1, currentTitle());
    }
}

void ActivityLog::setProgress(int percent, const QString& label)
{
    if (!isBusy()) {
        return;
    }
    emit progressChanged(percent < 0 ? -1 : qMin(percent, 100), label.isEmpty() ? currentTitle() : label);
}

QString ActivityLog::currentTitle() const
{
    return m_order.isEmpty() ? QString() : m_titles.value(m_order.last());
}

} // namespace rl
