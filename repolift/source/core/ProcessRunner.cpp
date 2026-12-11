/*
 * RepoLift — asynchronous QProcess runner implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "core/ProcessRunner.hpp"

#include "core/ActivityLog.hpp"

#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

namespace rl {

namespace {

const QRegularExpression& progressPattern()
{
    static const QRegularExpression re(QStringLiteral(
        R"(^(?:remote:\s*)?(Enumerating objects|Counting objects|Compressing objects|Writing objects|)"
        R"(Receiving objects|Resolving deltas|Updating files|Filtering content|Unpacking objects|)"
        R"(Checking out files)[^\d]*(\d{1,3})%)"));
    return re;
}

} // namespace

QString ProcessResult::combinedOutput() const
{
    QString text = standardOutput;
    if (!standardError.isEmpty()) {
        if (!text.isEmpty() && !text.endsWith(QLatin1Char('\n'))) {
            text += QLatin1Char('\n');
        }
        text += standardError;
    }
    return text.trimmed();
}

QString ProcessResult::firstErrorLine() const
{
    const QStringList lines = (standardError.isEmpty() ? standardOutput : standardError)
                                  .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty() && !trimmed.startsWith(QLatin1String("hint:"))) {
            return trimmed;
        }
    }
    return errorString;
}

struct ProcessRunner::Job {
    quint64 id = 0;
    ProcessRequest request;
    QPointer<QProcess> process;
    QPointer<QObject> context;
    bool hasContext = false;
    Callback callback;
    ProcessResult result;
    QByteArray outAll;
    QByteArray errAll;
    QByteArray outPending;
    QByteArray errPending;
    QStringList quietErrorLines;
    int taskId = 0;
    bool done = false;
};

ProcessRunner::ProcessRunner(ActivityLog* log, QObject* parent)
    : QObject(parent)
    , m_log(log)
{
}

ProcessRunner::~ProcessRunner()
{
    cancelAll();
}

QProcessEnvironment ProcessRunner::baseEnvironment()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    // English messages are required by ErrorTranslator; UTF-8 keeps file names intact.
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
    env.remove(QStringLiteral("LANGUAGE"));
    env.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    env.insert(QStringLiteral("GIT_OPTIONAL_LOCKS"), QStringLiteral("0"));
    env.insert(QStringLiteral("GIT_PAGER"), QStringLiteral("cat"));
    env.insert(QStringLiteral("PAGER"), QStringLiteral("cat"));
    return env;
}

QString ProcessRunner::shellQuote(const QString& argument)
{
    static const QRegularExpression safe(QStringLiteral(R"(^[A-Za-z0-9_@%+=:,./-]+$)"));
    if (!argument.isEmpty() && safe.match(argument).hasMatch()) {
        return argument;
    }
    QString escaped = argument;
    escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

bool ProcessRunner::programAvailable(const QString& program)
{
    return !QStandardPaths::findExecutable(program).isEmpty();
}

quint64 ProcessRunner::run(ProcessRequest request, QObject* context, Callback callback)
{
    auto job = std::make_shared<Job>();
    job->id = ++m_nextId;
    job->request = std::move(request);
    job->context = context;
    job->hasContext = context != nullptr;
    job->callback = std::move(callback);
    m_jobs.insert(job->id, job);

    const ProcessRequest& req = job->request;
    if (!req.quiet) {
        QString shown = req.displayCommand;
        if (shown.isEmpty()) {
            QStringList parts{shellQuote(req.program)};
            for (const QString& arg : req.arguments) {
                parts << shellQuote(arg);
            }
            shown = parts.join(QLatin1Char(' '));
        }
        m_log->command(QStringLiteral("$ ") + shown);
    }
    if (!req.taskTitle.isEmpty()) {
        job->taskId = m_log->beginTask(req.taskTitle);
    }

    job->process = new QProcess(this);
    QProcess* process = job->process;
    QProcessEnvironment env = baseEnvironment();
    env.insert(req.extraEnvironment);
    process->setProcessEnvironment(env);
    if (!req.workingDirectory.isEmpty()) {
        process->setWorkingDirectory(req.workingDirectory);
    }

    connect(process, &QProcess::readyReadStandardOutput, this, [this, job] { drain(job, false); });
    connect(process, &QProcess::readyReadStandardError, this, [this, job] { drain(job, true); });
    connect(process, &QProcess::started, this, [job] {
        job->result.started = true;
        if (!job->request.stdinData.isEmpty() && job->process) {
            job->process->write(job->request.stdinData);
        }
        if (job->process) {
            job->process->closeWriteChannel();
        }
    });
    connect(process, &QProcess::errorOccurred, this, [this, job](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            job->result.errorString = job->process ? job->process->errorString() : QString();
            finish(job);
        }
    });
    connect(process, &QProcess::finished, this, [this, job](int exitCode, QProcess::ExitStatus status) {
        drain(job, false);
        drain(job, true);
        job->result.exitCode = exitCode;
        job->result.crashed = (status == QProcess::CrashExit);
        finish(job);
    });

    if (req.timeoutMs > 0) {
        auto* timer = new QTimer(process);
        timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, process, [job] {
            job->result.timedOut = true;
            if (job->process) {
                job->process->kill();
            }
        });
        timer->start(req.timeoutMs);
    }

    process->start(req.program, req.arguments);
    return job->id;
}

void ProcessRunner::cancel(quint64 id)
{
    const auto it = m_jobs.constFind(id);
    if (it == m_jobs.constEnd()) {
        return;
    }
    const std::shared_ptr<Job> job = it.value();
    job->result.canceled = true;
    if (job->process) {
        job->process->kill();
    }
}

void ProcessRunner::cancelAll()
{
    const auto jobs = m_jobs.values();
    for (const std::shared_ptr<Job>& job : jobs) {
        job->callback = nullptr;
        if (job->process) {
            job->process->disconnect(this);
            job->process->kill();
            job->process->waitForFinished(500);
        }
        if (job->taskId != 0) {
            m_log->endTask(job->taskId, false);
            job->taskId = 0;
        }
    }
    m_jobs.clear();
}

void ProcessRunner::drain(const std::shared_ptr<Job>& job, bool isStderr)
{
    if (!job->process) {
        return;
    }
    const QByteArray chunk = isStderr ? job->process->readAllStandardError()
                                      : job->process->readAllStandardOutput();
    if (chunk.isEmpty()) {
        return;
    }
    QByteArray& all = isStderr ? job->errAll : job->outAll;
    QByteArray& pending = isStderr ? job->errPending : job->outPending;
    all += chunk;
    pending += chunk;
    if (job->request.maxOutputBytes > 0 && !job->result.truncated && all.size() > job->request.maxOutputBytes) {
        job->result.truncated = true;
        job->process->kill();
    }

    // Progress output of git uses '\r' to rewrite a line, so split on it as well.
    const bool splitOnCr = isStderr && job->request.parseProgress;
    qsizetype start = 0;
    for (qsizetype i = 0; i < pending.size(); ++i) {
        const char c = pending.at(i);
        if (c == '\n' || (splitOnCr && c == '\r')) {
            emitLine(job, isStderr, QString::fromUtf8(pending.mid(start, i - start)));
            start = i + 1;
        }
    }
    pending.remove(0, start);
}

void ProcessRunner::flushPending(const std::shared_ptr<Job>& job)
{
    if (!job->outPending.isEmpty()) {
        emitLine(job, false, QString::fromUtf8(job->outPending));
        job->outPending.clear();
    }
    if (!job->errPending.isEmpty()) {
        emitLine(job, true, QString::fromUtf8(job->errPending));
        job->errPending.clear();
    }
}

void ProcessRunner::emitLine(const std::shared_ptr<Job>& job, bool isStderr, QString line)
{
    while (line.endsWith(QLatin1Char('\r'))) {
        line.chop(1);
    }
    if (line.trimmed().isEmpty()) {
        return;
    }
    if (isStderr && job->request.parseProgress) {
        const QRegularExpressionMatch match = progressPattern().match(line);
        if (match.hasMatch()) {
            m_log->setProgress(match.captured(2).toInt(), match.captured(1));
            if (!job->request.quiet) {
                m_log->progressLine(line);
            }
            return;
        }
    }
    if (job->request.quiet) {
        if (isStderr) {
            job->quietErrorLines << line;
        }
        return;
    }
    if (isStderr) {
        m_log->err(line);
    } else {
        m_log->out(line);
    }
}

void ProcessRunner::finish(const std::shared_ptr<Job>& job)
{
    if (job->done) {
        return;
    }
    job->done = true;
    flushPending(job);

    ProcessResult& r = job->result;
    r.standardOutput = QString::fromUtf8(job->outAll);
    r.standardError = QString::fromUtf8(job->errAll);
    r.succeeded = r.started && !r.timedOut && !r.canceled && !r.crashed && !r.truncated
                  && job->request.okExitCodes.contains(r.exitCode);

    if (!r.started) {
        m_log->error(tr("Cannot start \"%1\": %2").arg(job->request.program, r.errorString));
    } else if (!r.succeeded) {
        for (const QString& line : std::as_const(job->quietErrorLines)) {
            m_log->err(line);
        }
        if (r.timedOut) {
            m_log->warning(tr("The command timed out and was stopped."));
        } else if (r.canceled) {
            m_log->warning(tr("The command was cancelled."));
        } else {
            m_log->warning(tr("The command finished with exit code %1.").arg(r.exitCode));
        }
    }

    if (job->taskId != 0) {
        m_log->endTask(job->taskId, r.succeeded);
        job->taskId = 0;
    }
    m_jobs.remove(job->id);
    if (job->process) {
        job->process->deleteLater();
    }
    const Callback callback = std::move(job->callback);
    if (callback && (!job->hasContext || !job->context.isNull())) {
        callback(r);
    }
}

} // namespace rl
