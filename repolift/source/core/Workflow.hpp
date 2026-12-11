/*
 * RepoLift — sequential asynchronous workflow (a chain of steps that finish via callbacks).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QList>
#include <QObject>
#include <QString>

#include <functional>

namespace rl {

/// Runs steps one after another. Each step starts asynchronous work and must call next()
/// (success) or fail() (error) exactly once when that work is finished.
class Workflow : public QObject {
    Q_OBJECT
public:
    using Step = std::function<void(Workflow&)>;

    explicit Workflow(QObject* parent = nullptr);

    void addStep(const QString& title, Step step);
    void start();

    void next();
    void fail(const QString& message);
    void cancel();

    [[nodiscard]] int stepCount() const { return static_cast<int>(m_steps.size()); }
    [[nodiscard]] int currentIndex() const { return m_index; }
    [[nodiscard]] bool isRunning() const { return m_running; }
    [[nodiscard]] QString stepTitle(int index) const;

signals:
    void stepStarted(int index, const QString& title);
    void stepFinished(int index, bool ok);
    void finished(bool ok, const QString& errorMessage);

private:
    struct Entry {
        QString title;
        Step run;
    };

    void advance();

    QList<Entry> m_steps;
    int m_index = -1;
    bool m_running = false;
};

} // namespace rl
