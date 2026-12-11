/*
 * RepoLift — reports failures as friendly notices and performs their one-click fixes.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/ErrorTranslator.hpp"
#include "core/GitTypes.hpp"
#include "core/ProcessRunner.hpp"

#include <QObject>
#include <QString>

#include <functional>

namespace rl {

class GitService;
class Notifier;
class SshManager;

/// Everything a fix may need to know about the place where the error happened.
struct FixContext {
    QString repoPath;
    QString remoteName = QStringLiteral("origin");
    QString branch;
    bool hasUpstream = false;
    std::function<void()> refresh;   ///< called after a fix changed the repository
};

class FixExecutor : public QObject {
    Q_OBJECT
public:
    FixExecutor(GitService* git, SshManager* ssh, Notifier* notifier, QObject* parent = nullptr);

    /// Translates `output` into a notice (with a one-click fix when one exists) and posts it.
    void report(const QString& operation, const QString& output, const FixContext& context = {});
    void execute(FixKind kind, const FixContext& context);

private:
    void pullWith(PullStrategy strategy, const FixContext& context);
    void finishGit(const QString& operation, const QString& successTitle, const ProcessResult& result,
                   const FixContext& context);

    GitService* m_git;
    SshManager* m_ssh;
    Notifier* m_notifier;
};

} // namespace rl
