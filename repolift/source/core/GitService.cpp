/*
 * RepoLift — asynchronous wrapper around the git command line (implementation).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "core/GitService.hpp"

#include "core/SshManager.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <memory>

namespace rl {

namespace {

constexpr qint64 kDiffLimitBytes = 2 * 1024 * 1024;

/// Returns the text that follows the n-th space of `line` (paths may contain spaces).
QString tailAfterSpaces(const QString& line, int spaces)
{
    qsizetype pos = -1;
    for (int i = 0; i < spaces; ++i) {
        pos = line.indexOf(QLatin1Char(' '), pos + 1);
        if (pos < 0) {
            return {};
        }
    }
    return line.mid(pos + 1);
}

ChangeKind kindFor(QChar x, QChar y)
{
    if (x == QLatin1Char('A')) {
        return ChangeKind::Added;
    }
    if (x == QLatin1Char('D') || y == QLatin1Char('D')) {
        return ChangeKind::Deleted;
    }
    if (x == QLatin1Char('R') || y == QLatin1Char('R')) {
        return ChangeKind::Renamed;
    }
    if (x == QLatin1Char('C') || y == QLatin1Char('C')) {
        return ChangeKind::Copied;
    }
    if (x == QLatin1Char('T') || y == QLatin1Char('T')) {
        return ChangeKind::TypeChanged;
    }
    return ChangeKind::Modified;
}

} // namespace

GitService::GitService(ProcessRunner* runner, SshManager* ssh, QObject* parent)
    : QObject(parent)
    , m_runner(runner)
    , m_ssh(ssh)
{
}

bool GitService::isInstalled()
{
    return ProcessRunner::programAvailable(QStringLiteral("git"));
}

bool GitService::lfsInstalled()
{
    return ProcessRunner::programAvailable(QStringLiteral("git-lfs"));
}

QProcessEnvironment GitService::environment() const
{
    QProcessEnvironment env = m_ssh->environment();
    // Keep file names readable (no octal escapes) and the output free of colour codes.
    env.insert(QStringLiteral("GIT_CONFIG_COUNT"), QStringLiteral("2"));
    env.insert(QStringLiteral("GIT_CONFIG_KEY_0"), QStringLiteral("core.quotepath"));
    env.insert(QStringLiteral("GIT_CONFIG_VALUE_0"), QStringLiteral("false"));
    env.insert(QStringLiteral("GIT_CONFIG_KEY_1"), QStringLiteral("color.ui"));
    env.insert(QStringLiteral("GIT_CONFIG_VALUE_1"), QStringLiteral("false"));
    return env;
}

quint64 GitService::run(const QString& repo, const QStringList& args, QObject* context, Callback callback,
                        const GitRunOptions& options)
{
    ProcessRequest request;
    request.program = QStringLiteral("git");
    request.arguments = args;
    request.workingDirectory = repo;
    request.extraEnvironment = environment();
    request.quiet = options.quiet;
    request.parseProgress = options.parseProgress;
    request.taskTitle = options.taskTitle;
    request.stdinData = options.stdinData;
    request.okExitCodes = options.okExitCodes;
    request.timeoutMs = options.timeoutMs;
    request.maxOutputBytes = options.maxOutputBytes;
    return m_runner->run(std::move(request), context, std::move(callback));
}

// --- inspection ---------------------------------------------------------------------------------

void GitService::version(QObject* context, std::function<void(const QString&)> callback)
{
    GitRunOptions options;
    options.quiet = true;
    run(QString(), {QStringLiteral("--version")}, context,
        [callback = std::move(callback)](const ProcessResult& r) {
            callback(r.succeeded ? r.standardOutput.trimmed() : QString());
        },
        options);
}

void GitService::topLevel(const QString& path, QObject* context, std::function<void(const QString&)> callback)
{
    GitRunOptions options;
    options.quiet = true;
    run(path, {QStringLiteral("rev-parse"), QStringLiteral("--show-toplevel")}, context,
        [callback = std::move(callback)](const ProcessResult& r) {
            callback(r.succeeded ? r.standardOutput.trimmed() : QString());
        },
        options);
}

void GitService::status(const QString& repo, QObject* context,
                        std::function<void(bool, const RepoStatus&, const QString&)> callback)
{
    GitRunOptions options;
    options.quiet = true;
    run(repo,
        {QStringLiteral("status"), QStringLiteral("--porcelain=v2"), QStringLiteral("-z"),
         QStringLiteral("--branch"), QStringLiteral("--untracked-files=all")},
        context,
        [callback = std::move(callback), repo](const ProcessResult& r) {
            if (!r.succeeded) {
                callback(false, RepoStatus{}, r.combinedOutput());
                return;
            }
            RepoStatus status = parseStatus(r.standardOutput);
            status.root = repo;
            callback(true, status, QString());
        },
        options);
}

void GitService::diff(const QString& repo, const FileChange& change, bool hasCommits, QObject* context,
                      std::function<void(const QString&)> callback)
{
    GitRunOptions options;
    options.quiet = true;
    options.maxOutputBytes = kDiffLimitBytes;
    QStringList args{QStringLiteral("diff"), QStringLiteral("--no-color"), QStringLiteral("--no-ext-diff")};
    if (change.kind == ChangeKind::Untracked) {
        args << QStringLiteral("--no-index") << QStringLiteral("--") << QStringLiteral("/dev/null") << change.path;
        options.okExitCodes = {0, 1};
    } else if (change.kind == ChangeKind::Conflicted) {
        args << QStringLiteral("--") << change.path;
    } else if (hasCommits) {
        args << QStringLiteral("HEAD") << QStringLiteral("-M") << QStringLiteral("--");
        if (!change.originalPath.isEmpty()) {
            args << change.originalPath;
        }
        args << change.path;
    } else {
        args << QStringLiteral("--cached") << QStringLiteral("--") << change.path;
    }
    const QString truncatedNote = tr("... (diff truncated: too large to display)");
    run(repo, args, context,
        [callback = std::move(callback), truncatedNote](const ProcessResult& r) {
            if (r.truncated) {
                callback(r.standardOutput + QLatin1Char('\n') + truncatedNote);
            } else {
                callback(r.succeeded ? r.standardOutput : r.combinedOutput());
            }
        },
        options);
}

void GitService::log(const QString& repo, int limit, QObject* context,
                     std::function<void(const QList<CommitInfo>&)> callback)
{
    GitRunOptions options;
    options.quiet = true;
    run(repo,
        {QStringLiteral("log"), QStringLiteral("-n%1").arg(limit), QStringLiteral("--date=short"),
         QStringLiteral("--pretty=format:%H%x1f%h%x1f%an%x1f%ad%x1f%s%x1e")},
        context,
        [callback = std::move(callback)](const ProcessResult& r) {
            callback(r.succeeded ? parseLog(r.standardOutput) : QList<CommitInfo>{});
        },
        options);
}

void GitService::branches(const QString& repo, QObject* context, std::function<void(const QStringList&)> callback)
{
    GitRunOptions options;
    options.quiet = true;
    run(repo,
        {QStringLiteral("for-each-ref"), QStringLiteral("--format=%(refname:short)"), QStringLiteral("refs/heads")},
        context,
        [callback = std::move(callback)](const ProcessResult& r) {
            QStringList names;
            if (r.succeeded) {
                const QStringList lines = r.standardOutput.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
                for (const QString& line : lines) {
                    names << line.trimmed();
                }
            }
            callback(names);
        },
        options);
}

void GitService::remoteUrl(const QString& repo, const QString& remote, QObject* context,
                           std::function<void(const QString&)> callback)
{
    GitRunOptions options;
    options.quiet = true;
    run(repo, {QStringLiteral("remote"), QStringLiteral("get-url"), remote}, context,
        [callback = std::move(callback)](const ProcessResult& r) {
            callback(r.succeeded ? r.standardOutput.trimmed() : QString());
        },
        options);
}

void GitService::listCandidateFiles(const QString& folder, const QString& ignoreRules, bool includeModified,
                                    QObject* context, std::function<void(const CandidateFiles&)> callback)
{
    const bool hasRepository = QFileInfo::exists(folder + QStringLiteral("/.git"));

    const auto finish = [callback = std::move(callback)](const ProcessResult& r) {
        CandidateFiles out;
        out.ok = r.succeeded;
        if (!r.succeeded) {
            out.error = r.combinedOutput();
        } else {
            const QStringList entries = r.standardOutput.split(QChar(u'\0'), Qt::SkipEmptyParts);
            for (const QString& entry : entries) {
                if (!entry.endsWith(QLatin1Char('/'))) {  // skip nested repositories
                    out.paths << entry;
                }
            }
            out.paths.removeDuplicates();
        }
        callback(out);
    };

    // Scratch directory: it holds the extra ignore rules (git reads --exclude-from files by their
    // size, so a pipe such as /dev/stdin silently yields "no rules") and, when the folder is not a
    // repository yet, a throw-away bare repository that lets git evaluate the rules without
    // touching the user's folder.
    auto scratch = std::make_shared<QTemporaryDir>();
    const auto failEarly = [&finish](const QString& message) {
        ProcessResult failed;
        failed.started = true;
        failed.standardError = message;
        finish(failed);
    };
    if (!scratch->isValid()) {
        failEarly(tr("Cannot create a temporary directory."));
        return;
    }

    GitRunOptions options;
    options.quiet = true;
    QStringList listArgs{QStringLiteral("ls-files"), QStringLiteral("-z"), QStringLiteral("--others"),
                         QStringLiteral("--exclude-standard")};
    if (hasRepository && includeModified) {
        listArgs << QStringLiteral("--modified");
    }
    if (!ignoreRules.isEmpty()) {
        const QString rulesPath = scratch->filePath(QStringLiteral("extra-ignore-rules"));
        QFile rulesFile(rulesPath);
        if (!rulesFile.open(QIODevice::WriteOnly | QIODevice::Truncate)
            || rulesFile.write(ignoreRules.toUtf8()) < 0) {
            failEarly(tr("Cannot write the temporary ignore rules: %1").arg(rulesFile.errorString()));
            return;
        }
        rulesFile.close();
        listArgs << QStringLiteral("--exclude-from=") + rulesPath;
    }

    if (hasRepository) {
        run(folder, listArgs, context, [scratch, finish](const ProcessResult& r) { finish(r); }, options);
        return;
    }

    const QString scratchRepository = scratch->filePath(QStringLiteral("scratch-repository.git"));
    GitRunOptions initOptions;
    initOptions.quiet = true;
    run(QString(), {QStringLiteral("init"), QStringLiteral("--bare"), QStringLiteral("-q"), scratchRepository}, context,
        [this, scratch, scratchRepository, folder, listArgs, options, finish, context](const ProcessResult& initResult) {
            if (!initResult.succeeded) {
                finish(initResult);
                return;
            }
            QStringList args{QStringLiteral("--git-dir=") + scratchRepository, QStringLiteral("--work-tree=") + folder};
            args += listArgs;
            run(folder, args, context, [scratch, finish](const ProcessResult& r) { finish(r); }, options);
        },
        initOptions);
}

// --- changes --------------------------------------------------------------------------------------

void GitService::init(const QString& folder, const QString& branch, QObject* context, Callback callback)
{
    run(folder, {QStringLiteral("init"), QStringLiteral("-b"), branch}, context, std::move(callback));
}

void GitService::addAll(const QString& repo, QObject* context, Callback callback)
{
    GitRunOptions options;
    options.taskTitle = tr("Staging files");
    run(repo, {QStringLiteral("add"), QStringLiteral("-A")}, context, std::move(callback), options);
}

void GitService::stagePaths(const QString& repo, const QStringList& paths, QObject* context, Callback callback)
{
    GitRunOptions resetOptions;
    resetOptions.quiet = true;
    run(repo, {QStringLiteral("reset"), QStringLiteral("-q")}, context,
        [this, repo, paths, context, callback = std::move(callback)](const ProcessResult& resetResult) {
            if (paths.isEmpty()) {
                callback(resetResult);
                return;
            }
            GitRunOptions addOptions;
            addOptions.stdinData = (paths.join(QChar(u'\0')) + QChar(u'\0')).toUtf8();
            run(repo,
                {QStringLiteral("add"), QStringLiteral("-A"), QStringLiteral("--pathspec-from-file=-"),
                 QStringLiteral("--pathspec-file-nul")},
                context, callback, addOptions);
        },
        resetOptions);
}

void GitService::commit(const QString& repo, const QString& message, QObject* context, Callback callback)
{
    GitRunOptions options;
    options.stdinData = message.toUtf8();
    options.taskTitle = tr("Creating commit");
    run(repo, {QStringLiteral("commit"), QStringLiteral("-F"), QStringLiteral("-")}, context, std::move(callback),
        options);
}

void GitService::ensureRemote(const QString& repo, const QString& name, const QString& url, QObject* context,
                              Callback callback)
{
    GitRunOptions options;
    options.quiet = true;
    run(repo, {QStringLiteral("remote"), QStringLiteral("get-url"), name}, context,
        [this, repo, name, url, context, callback = std::move(callback)](const ProcessResult& existing) {
            run(repo,
                {QStringLiteral("remote"), existing.succeeded ? QStringLiteral("set-url") : QStringLiteral("add"),
                 name, url},
                context, callback);
        },
        options);
}

void GitService::push(const QString& repo, const QString& remote, const QString& branch, QObject* context,
                      Callback callback)
{
    GitRunOptions options;
    options.parseProgress = true;
    options.taskTitle = tr("Pushing to GitHub");
    run(repo, {QStringLiteral("push"), QStringLiteral("--progress"), QStringLiteral("-u"), remote, branch}, context,
        std::move(callback), options);
}

void GitService::pull(const QString& repo, const QString& remote, const QString& branch, bool hasUpstream,
                      PullStrategy strategy, QObject* context, Callback callback)
{
    QStringList args{QStringLiteral("pull"), QStringLiteral("--progress")};
    switch (strategy) {
    case PullStrategy::FastForwardOnly:
        args << QStringLiteral("--ff-only");
        break;
    case PullStrategy::Merge:
        args << QStringLiteral("--no-rebase") << QStringLiteral("--no-edit");
        break;
    case PullStrategy::MergeUnrelated:
        args << QStringLiteral("--no-rebase") << QStringLiteral("--no-edit")
             << QStringLiteral("--allow-unrelated-histories");
        break;
    }
    if (!hasUpstream) {
        args << remote << branch;
    }
    GitRunOptions options;
    options.parseProgress = true;
    options.taskTitle = tr("Pulling changes");
    run(repo, args, context, std::move(callback), options);
}

void GitService::clone(const QString& url, const QString& parentDir, const QString& directoryName, QObject* context,
                       Callback callback)
{
    QDir().mkpath(parentDir);
    GitRunOptions options;
    options.parseProgress = true;
    options.taskTitle = tr("Cloning repository");
    run(parentDir, {QStringLiteral("clone"), QStringLiteral("--progress"), url, directoryName}, context,
        std::move(callback), options);
}

void GitService::switchBranch(const QString& repo, const QString& name, QObject* context, Callback callback)
{
    run(repo, {QStringLiteral("switch"), name}, context, std::move(callback));
}

void GitService::createBranch(const QString& repo, const QString& name, QObject* context, Callback callback)
{
    run(repo, {QStringLiteral("switch"), QStringLiteral("-c"), name}, context, std::move(callback));
}

void GitService::abortMerge(const QString& repo, QObject* context, Callback callback)
{
    run(repo, {QStringLiteral("merge"), QStringLiteral("--abort")}, context, std::move(callback));
}

void GitService::trustDirectory(const QString& path, QObject* context, Callback callback)
{
    run(QString(),
        {QStringLiteral("config"), QStringLiteral("--global"), QStringLiteral("--add"),
         QStringLiteral("safe.directory"), path},
        context, std::move(callback));
}

void GitService::lfsTrack(const QString& repo, const QStringList& paths, QObject* context, Callback callback)
{
    run(repo, {QStringLiteral("lfs"), QStringLiteral("install"), QStringLiteral("--local")}, context,
        [this, repo, paths, context, callback = std::move(callback)](const ProcessResult& installResult) {
            if (!installResult.succeeded) {
                callback(installResult);
                return;
            }
            QStringList args{QStringLiteral("lfs"), QStringLiteral("track")};
            args += paths;
            run(repo, args, context, callback);
        });
}

// --- configuration ------------------------------------------------------------------------------------

void GitService::readIdentity(QObject* context, std::function<void(const QString&, const QString&)> callback)
{
    GitRunOptions options;
    options.quiet = true;
    options.okExitCodes = {0, 1};  // exit code 1 simply means "not set"
    run(QString(), {QStringLiteral("config"), QStringLiteral("--global"), QStringLiteral("--get"), QStringLiteral("user.name")},
        context,
        [this, context, options, callback = std::move(callback)](const ProcessResult& nameResult) {
            const QString name = nameResult.standardOutput.trimmed();
            run(QString(),
                {QStringLiteral("config"), QStringLiteral("--global"), QStringLiteral("--get"),
                 QStringLiteral("user.email")},
                context,
                [callback, name](const ProcessResult& emailResult) {
                    callback(name, emailResult.standardOutput.trimmed());
                },
                options);
        },
        options);
}

void GitService::setConfigValue(const QString& key, const QString& value, QObject* context,
                                std::function<void(bool, const QString&)> callback)
{
    GitRunOptions options;
    QStringList args{QStringLiteral("config"), QStringLiteral("--global")};
    if (value.isEmpty()) {
        args << QStringLiteral("--unset") << key;
        options.okExitCodes = {0, 5};  // 5 = the key was not set in the first place
    } else {
        args << key << value;
    }
    run(QString(), args, context,
        [callback = std::move(callback)](const ProcessResult& r) {
            callback(r.succeeded, r.succeeded ? QString() : r.combinedOutput());
        },
        options);
}

void GitService::writeIdentity(const QString& name, const QString& email, QObject* context,
                               std::function<void(bool, const QString&)> callback)
{
    setConfigValue(QStringLiteral("user.name"), name, context,
                   [this, email, context, callback = std::move(callback)](bool ok, const QString& error) {
                       if (!ok) {
                           callback(false, error);
                           return;
                       }
                       setConfigValue(QStringLiteral("user.email"), email, context, callback);
                   });
}

// --- parsers ----------------------------------------------------------------------------------------------

RepoStatus GitService::parseStatus(const QString& porcelainV2)
{
    RepoStatus status;
    static const QRegularExpression aheadBehind(QStringLiteral(R"(\+(\d+) -(\d+))"));

    const QStringList records = porcelainV2.split(QChar(u'\0'), Qt::SkipEmptyParts);
    for (qsizetype i = 0; i < records.size(); ++i) {
        const QString& record = records.at(i);
        if (record.startsWith(QLatin1String("# "))) {
            if (record.startsWith(QLatin1String("# branch.oid "))) {
                status.hasCommits = record.mid(13) != QLatin1String("(initial)");
            } else if (record.startsWith(QLatin1String("# branch.head "))) {
                status.branch = record.mid(14);
                status.detached = status.branch == QLatin1String("(detached)");
            } else if (record.startsWith(QLatin1String("# branch.upstream "))) {
                status.upstream = record.mid(18);
            } else if (record.startsWith(QLatin1String("# branch.ab "))) {
                const QRegularExpressionMatch match = aheadBehind.match(record);
                if (match.hasMatch()) {
                    status.ahead = match.captured(1).toInt();
                    status.behind = match.captured(2).toInt();
                }
            }
            continue;
        }
        if (record.size() < 3) {
            continue;
        }
        const QChar tag = record.at(0);
        FileChange change;
        if (tag == QLatin1Char('?')) {
            change.path = record.mid(2);
            change.kind = ChangeKind::Untracked;
            change.worktreeStatus = QLatin1Char('?');
            change.unstaged = true;
        } else if (tag == QLatin1Char('1') || tag == QLatin1Char('2') || tag == QLatin1Char('u')) {
            if (record.size() < 4) {
                continue;
            }
            change.indexStatus = record.at(2);
            change.worktreeStatus = record.at(3);
            change.path = tailAfterSpaces(record, tag == QLatin1Char('1') ? 8 : (tag == QLatin1Char('2') ? 9 : 10));
            if (tag == QLatin1Char('2') && i + 1 < records.size()) {
                change.originalPath = records.at(++i);
            }
            change.staged = change.indexStatus != QLatin1Char('.');
            change.unstaged = change.worktreeStatus != QLatin1Char('.');
            change.kind = (tag == QLatin1Char('u')) ? ChangeKind::Conflicted
                                                    : kindFor(change.indexStatus, change.worktreeStatus);
        } else {
            continue;  // ignored entries ("!") and unknown records
        }
        if (!change.path.isEmpty()) {
            status.changes.append(change);
        }
    }
    return status;
}

QList<CommitInfo> GitService::parseLog(const QString& text)
{
    QList<CommitInfo> commits;
    const QStringList records = text.split(QChar(0x1e), Qt::SkipEmptyParts);
    for (QString record : records) {
        if (record.startsWith(QLatin1Char('\n'))) {
            record.remove(0, 1);
        }
        const QStringList fields = record.split(QChar(0x1f));
        if (fields.size() < 5) {
            continue;
        }
        commits.append({fields.at(0), fields.at(1), fields.at(2), fields.at(3), fields.at(4)});
    }
    return commits;
}

} // namespace rl
