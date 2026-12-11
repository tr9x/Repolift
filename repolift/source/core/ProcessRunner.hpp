/*
 * RepoLift — asynchronous QProcess runner with live output, progress parsing and callbacks.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

namespace rl {

class ActivityLog;

struct ProcessRequest {
    QString program;
    QStringList arguments;
    QString workingDirectory;
    QByteArray stdinData;
    QProcessEnvironment extraEnvironment;  ///< merged over the base environment
    int timeoutMs = 0;                     ///< 0 = no timeout
    qint64 maxOutputBytes = 0;             ///< 0 = unlimited; the process is killed when exceeded
    bool quiet = false;                    ///< no command / stdout echo; stderr only when the command fails
    bool parseProgress = false;            ///< parse git "NN%" progress lines from stderr
    QString taskTitle;                     ///< non-empty: shows busy state / progress in the UI
    QString displayCommand;                ///< optional override for the echoed command line
    QList<int> okExitCodes{0};
};

struct ProcessResult {
    bool started = false;
    bool timedOut = false;
    bool canceled = false;
    bool crashed = false;
    bool truncated = false;                ///< output exceeded maxOutputBytes and the process was stopped
    bool succeeded = false;
    int exitCode = -1;
    QString standardOutput;
    QString standardError;
    QString errorString;

    [[nodiscard]] QString combinedOutput() const;
    [[nodiscard]] QString firstErrorLine() const;
};

class ProcessRunner : public QObject {
    Q_OBJECT
public:
    using Callback = std::function<void(const ProcessResult&)>;

    explicit ProcessRunner(ActivityLog* log, QObject* parent = nullptr);
    ~ProcessRunner() override;

    /// Starts the process and returns immediately. `callback` runs in the GUI thread when the
    /// process ends; it is skipped when `context` was destroyed in the meantime.
    quint64 run(ProcessRequest request, QObject* context, Callback callback);

    void cancel(quint64 id);
    void cancelAll();

    [[nodiscard]] ActivityLog* log() const { return m_log; }

    [[nodiscard]] static QProcessEnvironment baseEnvironment();
    [[nodiscard]] static QString shellQuote(const QString& argument);
    [[nodiscard]] static bool programAvailable(const QString& program);

private:
    struct Job;

    void drain(const std::shared_ptr<Job>& job, bool isStderr);
    void flushPending(const std::shared_ptr<Job>& job);
    void emitLine(const std::shared_ptr<Job>& job, bool isStderr, QString line);
    void finish(const std::shared_ptr<Job>& job);

    ActivityLog* m_log;
    QHash<quint64, std::shared_ptr<Job>> m_jobs;
    quint64 m_nextId = 0;
};

} // namespace rl
