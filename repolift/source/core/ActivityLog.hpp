/*
 * RepoLift — central activity log: console lines, busy state and progress for the UI.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>

namespace rl {

enum class LogKind { Command, Stdout, Stderr, Info, Success, Warning, Error, Progress };

/// Receives everything that happens in the background (commands, output, API calls)
/// and republishes it as signals. The console drawer and the progress strip listen to it.
class ActivityLog : public QObject {
    Q_OBJECT
public:
    explicit ActivityLog(QObject* parent = nullptr);

    void command(const QString& text);
    void out(const QString& text);
    void err(const QString& text);
    void info(const QString& text);
    void success(const QString& text);
    void warning(const QString& text);
    void error(const QString& text);
    /// A line that is updated in place (e.g. git "Writing objects: 45%").
    void progressLine(const QString& text);

    /// Starts a long-running task; returns an id that must be passed to endTask().
    [[nodiscard]] int beginTask(const QString& title);
    void endTask(int id, bool ok);

    /// percent: 0..100 for a determinate bar, -1 for "busy / unknown".
    void setProgress(int percent, const QString& label = {});

    [[nodiscard]] bool isBusy() const { return !m_order.isEmpty(); }
    [[nodiscard]] QString currentTitle() const;

signals:
    void entry(rl::LogKind kind, const QString& text);
    void busyChanged(bool busy, const QString& title);
    void progressChanged(int percent, const QString& label);
    void taskFinished(const QString& title, bool ok);

private:
    QHash<int, QString> m_titles;
    QList<int> m_order;
    int m_nextId = 1;
};

} // namespace rl
