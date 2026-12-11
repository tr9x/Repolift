/*
 * RepoLift — asynchronous wrapper around the git command line.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/GitTypes.hpp"
#include "core/ProcessRunner.hpp"

#include <QObject>
#include <QProcessEnvironment>
#include <QString>

#include <functional>

namespace rl {

class SshManager;

struct GitRunOptions {
    bool quiet = false;
    bool parseProgress = false;
    QString taskTitle;
    QByteArray stdinData;
    QList<int> okExitCodes{0};
    int timeoutMs = 0;
    qint64 maxOutputBytes = 0;
};

struct CandidateFiles {
    bool ok = false;
    QStringList paths;   ///< relative paths of files that would be added to a commit
    QString error;
};

class GitService : public QObject {
    Q_OBJECT
public:
    using Callback = ProcessRunner::Callback;

    GitService(ProcessRunner* runner, SshManager* ssh, QObject* parent = nullptr);

    /// Generic entry point: runs `git <args>` in `repo` (may be empty for global commands).
    quint64 run(const QString& repo, const QStringList& args, QObject* context, Callback callback,
                const GitRunOptions& options = {});

    [[nodiscard]] static bool isInstalled();
    [[nodiscard]] static bool lfsInstalled();

    // --- inspection -----------------------------------------------------------------------
    void version(QObject* context, std::function<void(const QString&)> callback);
    /// Returns the repository root containing `path`, or an empty string when it is not inside a repo.
    void topLevel(const QString& path, QObject* context, std::function<void(const QString& root)> callback);
    void status(const QString& repo, QObject* context,
                std::function<void(bool ok, const RepoStatus& status, const QString& error)> callback);
    void diff(const QString& repo, const FileChange& change, bool hasCommits, QObject* context,
              std::function<void(const QString& diffText)> callback);
    void log(const QString& repo, int limit, QObject* context,
             std::function<void(const QList<CommitInfo>&)> callback);
    void branches(const QString& repo, QObject* context, std::function<void(const QStringList&)> callback);
    void remoteUrl(const QString& repo, const QString& remote, QObject* context,
                   std::function<void(const QString& url)> callback);
    /// Lists files that a `git add -A` would pick up (respects .gitignore and `ignoreRules`).
    void listCandidateFiles(const QString& folder, const QString& ignoreRules, bool includeModified,
                            QObject* context, std::function<void(const CandidateFiles&)> callback);

    // --- changes ----------------------------------------------------------------------------
    void init(const QString& folder, const QString& branch, QObject* context, Callback callback);
    void addAll(const QString& repo, QObject* context, Callback callback);
    /// Makes the index contain exactly `paths` (reset + add), so the next commit matches the selection.
    void stagePaths(const QString& repo, const QStringList& paths, QObject* context, Callback callback);
    void commit(const QString& repo, const QString& message, QObject* context, Callback callback);
    void ensureRemote(const QString& repo, const QString& name, const QString& url, QObject* context,
                      Callback callback);
    void push(const QString& repo, const QString& remote, const QString& branch, QObject* context,
              Callback callback);
    void pull(const QString& repo, const QString& remote, const QString& branch, bool hasUpstream,
              PullStrategy strategy, QObject* context, Callback callback);
    void clone(const QString& url, const QString& parentDir, const QString& directoryName, QObject* context,
               Callback callback);
    void switchBranch(const QString& repo, const QString& name, QObject* context, Callback callback);
    void createBranch(const QString& repo, const QString& name, QObject* context, Callback callback);
    void abortMerge(const QString& repo, QObject* context, Callback callback);
    void trustDirectory(const QString& path, QObject* context, Callback callback);
    void lfsTrack(const QString& repo, const QStringList& paths, QObject* context, Callback callback);

    // --- configuration ----------------------------------------------------------------------
    void readIdentity(QObject* context, std::function<void(const QString& name, const QString& email)> callback);
    void writeIdentity(const QString& name, const QString& email, QObject* context,
                       std::function<void(bool ok, const QString& error)> callback);

    // --- pure helpers (unit-testable) ---------------------------------------------------------
    [[nodiscard]] static RepoStatus parseStatus(const QString& porcelainV2);
    [[nodiscard]] static QList<CommitInfo> parseLog(const QString& text);

private:
    [[nodiscard]] QProcessEnvironment environment() const;
    void setConfigValue(const QString& key, const QString& value, QObject* context,
                        std::function<void(bool, const QString&)> callback);

    ProcessRunner* m_runner;
    SshManager* m_ssh;
};

} // namespace rl
