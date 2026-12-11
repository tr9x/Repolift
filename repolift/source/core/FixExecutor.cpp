/*
 * RepoLift — fix executor implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "core/FixExecutor.hpp"

#include "core/GitHubUrl.hpp"
#include "core/GitService.hpp"
#include "core/Notifier.hpp"
#include "core/SshManager.hpp"

namespace rl {

FixExecutor::FixExecutor(GitService* git, SshManager* ssh, Notifier* notifier, QObject* parent)
    : QObject(parent)
    , m_git(git)
    , m_ssh(ssh)
    , m_notifier(notifier)
{
}

void FixExecutor::report(const QString& operation, const QString& output, const FixContext& context)
{
    const ErrorHint hint = ErrorTranslator::translate(output).value_or(ErrorTranslator::generic(operation, output));
    Notice notice;
    notice.severity = hint.severity;
    notice.title = hint.title;
    notice.message = hint.message;
    if (hint.fix != FixKind::None) {
        notice.actionLabel = hint.fixLabel;
        notice.action = [this, kind = hint.fix, context] { execute(kind, context); };
    }
    m_notifier->post(notice);
}

void FixExecutor::finishGit(const QString& operation, const QString& successTitle, const ProcessResult& result,
                            const FixContext& context)
{
    if (!result.succeeded) {
        report(operation, result.combinedOutput(), context);
        return;
    }
    m_notifier->notify(Severity::Success, successTitle);
    if (context.refresh) {
        context.refresh();
    }
}

void FixExecutor::pullWith(PullStrategy strategy, const FixContext& context)
{
    m_git->pull(context.repoPath, context.remoteName, context.branch, context.hasUpstream, strategy, this,
                [this, context](const ProcessResult& result) {
                    finishGit(tr("Pull"), tr("The changes from GitHub were merged"), result, context);
                });
}

void FixExecutor::execute(FixKind kind, const FixContext& context)
{
    switch (kind) {
    case FixKind::None:
        break;
    case FixKind::OpenKeysSettings:
        m_notifier->openSettings(SettingsTab::Keys);
        break;
    case FixKind::OpenTokenSettings:
        m_notifier->openSettings(SettingsTab::Token);
        break;
    case FixKind::OpenIdentitySettings:
        m_notifier->openSettings(SettingsTab::Identity);
        break;
    case FixKind::ShowConsole:
        m_notifier->showConsole(true);
        break;
    case FixKind::PullWithMerge:
        pullWith(PullStrategy::Merge, context);
        break;
    case FixKind::PullUnrelatedHistories:
        pullWith(PullStrategy::MergeUnrelated, context);
        break;
    case FixKind::AbortMerge:
        m_git->abortMerge(context.repoPath, this, [this, context](const ProcessResult& result) {
            finishGit(tr("Cancel merge"), tr("The merge was cancelled"), result, context);
        });
        break;
    case FixKind::TrustDirectory:
        m_git->trustDirectory(context.repoPath, this, [this, context](const ProcessResult& result) {
            finishGit(tr("Trust folder"), tr("The folder is now trusted"), result, context);
        });
        break;
    case FixKind::SwitchRemoteToSsh:
        m_git->remoteUrl(context.repoPath, context.remoteName, this, [this, context](const QString& url) {
            const std::optional<RepoRef> ref = parseGitHubRemote(url);
            if (!ref) {
                m_notifier->notify(Severity::Error, tr("Cannot convert the address"),
                                   url.isEmpty() ? tr("This repository has no remote address.") : url);
                return;
            }
            m_git->ensureRemote(context.repoPath, context.remoteName, ref->sshUrl(), this,
                                [this, context](const ProcessResult& result) {
                                    finishGit(tr("Change remote address"), tr("The remote now uses SSH"), result,
                                              context);
                                });
        });
        break;
    case FixKind::ForgetKnownHost:
        m_ssh->forgetKnownHost(QStringLiteral("github.com"), this, [this](bool ok, const QString& error) {
            if (ok) {
                m_notifier->notify(Severity::Success, tr("The old key was forgotten"),
                                   tr("The next connection will save the current GitHub key."));
            } else {
                report(tr("Forget host key"), error);
            }
        });
        break;
    }
}

} // namespace rl
