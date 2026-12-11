/*
 * RepoLift — error translation rules.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "core/ErrorTranslator.hpp"

#include <QRegularExpression>
#include <QStringList>

namespace rl {

namespace {

ErrorHint hint(Severity severity, const QString& title, const QString& message, FixKind fix = FixKind::None,
               const QString& fixLabel = {})
{
    return ErrorHint{severity, title, message, fix, fixLabel};
}

} // namespace

std::optional<ErrorHint> ErrorTranslator::translate(const QString& output)
{
    const QString text = output.toLower();
    const auto has = [&text](const char* needle) { return text.contains(QLatin1String(needle)); };
    const auto matches = [&text](const char* pattern) {
        return QRegularExpression(QLatin1String(pattern)).match(text).hasMatch();
    };

    // --- program missing -------------------------------------------------------------------
    if (has("cannot start \"git\"") || has("git: command not found")) {
        return hint(Severity::Error, tr("Git is not installed"),
                    tr("Install it in a terminal with:  sudo pacman -S git"));
    }
    if (has("cannot start \"ssh") || has("ssh: command not found") || has("ssh-keygen: command not found")) {
        return hint(Severity::Error, tr("OpenSSH is not installed"),
                    tr("Install it in a terminal with:  sudo pacman -S openssh"));
    }
    if (has("'lfs' is not a git command") || has("git-lfs: command not found")) {
        return hint(Severity::Error, tr("Git LFS is not installed"),
                    tr("Install it in a terminal with:  sudo pacman -S git-lfs"));
    }

    // --- SSH -----------------------------------------------------------------------------------
    if (has("remote host identification has changed") || has("host key verification failed")) {
        return hint(Severity::Error, tr("SSH host key problem"),
                    tr("The key of github.com differs from the one saved on this computer. If you did not expect "
                       "this, stop: someone may be intercepting the connection. If GitHub really changed its key, "
                       "forget the old entry and try again."),
                    FixKind::ForgetKnownHost, tr("Forget the old github.com key"));
    }
    if (has("could not open a connection to your authentication agent")) {
        return hint(Severity::Error, tr("ssh-agent is not running"),
                    tr("Your key needs a passphrase, but no ssh-agent is available in this session. Start "
                       "ssh-agent (in KDE: System Settings > Autostart) or use a key without a passphrase."));
    }
    if (has("permission denied (publickey)") || (has("could not read from remote repository") && has("publickey"))) {
        return hint(Severity::Error, tr("GitHub does not accept your SSH key"),
                    tr("Add your public key to your GitHub account (Settings > SSH and GPG keys) or choose another "
                       "key. If the key has a passphrase, add it to ssh-agent first."),
                    FixKind::OpenKeysSettings, tr("Open SSH key manager"));
    }
    if (matches(R"(remote: permission to \S+ denied to)") || has("the requested url returned error: 403")) {
        return hint(Severity::Error, tr("No permission to write to this repository"),
                    tr("You are connected as a different GitHub user than the owner of this repository, or the "
                       "repository is read-only for you. Check which account your SSH key belongs to."),
                    FixKind::OpenKeysSettings, tr("Open SSH key manager"));
    }
    if (has("repository not found") || has("the requested url returned error: 404")) {
        return hint(Severity::Error, tr("Repository not found"),
                    tr("The repository does not exist or your account has no access to it. Check the name and the "
                       "owner, and whether your SSH key belongs to the right GitHub account."));
    }

    // --- network ---------------------------------------------------------------------------------
    if (has("could not resolve host") || has("temporary failure in name resolution") || has("network is unreachable")
        || has("connection timed out") || has("operation timed out") || has("connection refused")
        || has("network error:") || has("connection closed by remote host") || has("no route to host")) {
        return hint(Severity::Error, tr("No connection to GitHub"),
                    tr("Check your internet connection, VPN and firewall. Some networks block SSH (port 22)."));
    }

    // --- git: pushing / pulling ------------------------------------------------------------------------
    if (has("refusing to merge unrelated histories")) {
        return hint(Severity::Warning, tr("The two histories are unrelated"),
                    tr("The repository on GitHub already has its own history (for example a README created on the "
                       "website). You can merge both histories into one."),
                    FixKind::PullUnrelatedHistories, tr("Merge anyway"));
    }
    if (has("non-fast-forward") || has("updates were rejected because the remote contains work")
        || has("updates were rejected because the tip of your current branch is behind") || has("fetch first")) {
        return hint(Severity::Warning, tr("GitHub has changes that you do not have locally"),
                    tr("Download and merge the new changes first, then send your commit again."),
                    FixKind::PullWithMerge, tr("Pull and merge now"));
    }
    if (has("need to specify how to reconcile divergent branches") || has("not possible to fast-forward")) {
        return hint(Severity::Warning, tr("Your branch and the GitHub branch have diverged"),
                    tr("Both sides have new commits. Merge them to continue."),
                    FixKind::PullWithMerge, tr("Pull and merge now"));
    }
    if (has("automatic merge failed") || has("merge conflict") || has("you have unmerged paths")
        || has("fix conflicts and then commit")) {
        return hint(Severity::Warning, tr("Merge conflict"),
                    tr("Some files were changed in both places. Open the files marked as conflicted, keep the "
                       "version you want and commit again - or cancel the merge."),
                    FixKind::AbortMerge, tr("Cancel the merge"));
    }
    if (has("gh001: large files detected") || has("exceeds github's file size limit")
        || matches(R"(file \S+ is \d+(\.\d+)? mb; this exceeds)")) {
        return hint(Severity::Error, tr("A file is too large for GitHub"),
                    tr("GitHub rejects files above 100 MB. Remove the file from the commit (and from the history if "
                       "it was already committed) or track it with Git LFS."),
                    FixKind::ShowConsole, tr("Show details"));
    }
    if (has("gh013") || has("repository rule violations") || has("push protection")
        || has("secret scanning")) {
        return hint(Severity::Error, tr("GitHub blocked the push"),
                    tr("GitHub found a password, token or other secret in your commits, or a repository rule "
                       "forbids this push. Remove the secret, change it on the service that issued it and create "
                       "the commit again."),
                    FixKind::ShowConsole, tr("Show details"));
    }
    if (has("could not read username for") || has("terminal prompts disabled")
        || has("invalid username or password") || has("authentication failed")) {
        return hint(Severity::Error, tr("This repository uses an HTTPS address"),
                    tr("RepoLift works with SSH keys only (no passwords). Switch the remote address of this "
                       "repository to its SSH form."),
                    FixKind::SwitchRemoteToSsh, tr("Switch to SSH"));
    }

    // --- git: local repository -----------------------------------------------------------------------
    if (has("please tell me who you are") || has("unable to auto-detect email address")
        || has("author identity unknown")) {
        return hint(Severity::Error, tr("Git does not know who you are"),
                    tr("Enter your name and e-mail once (they are written into your commits)."),
                    FixKind::OpenIdentitySettings, tr("Set name and e-mail"));
    }
    if (has("nothing to commit") || has("no changes added to commit") || has("nothing added to commit")) {
        return hint(Severity::Warning, tr("Nothing to commit"),
                    tr("There are no selected changes. Tick at least one changed file."));
    }
    if (has("detected dubious ownership")) {
        return hint(Severity::Error, tr("Git does not trust this folder"),
                    tr("The folder belongs to a different user, so git refuses to work in it. If you trust it, "
                       "mark it as safe."),
                    FixKind::TrustDirectory, tr("Trust this folder"));
    }
    if (has("not a git repository")) {
        return hint(Severity::Error, tr("This folder is not a Git repository"),
                    tr("Choose a folder that contains a .git directory, or create a new project from it."));
    }
    if (has("does not match any") || has("does not have any commits yet")) {
        return hint(Severity::Error, tr("There is no commit to send yet"),
                    tr("Create the first commit before pushing."));
    }
    if (matches(R"(destination path .* already exists and is not an empty directory)")) {
        return hint(Severity::Error, tr("The target folder already exists"),
                    tr("Choose another location, or rename or remove the existing folder."));
    }

    // --- GitHub API ---------------------------------------------------------------------------------------
    if (has("rate limit")) {
        return hint(Severity::Warning, tr("GitHub rate limit reached"),
                    tr("Too many requests in a short time. Wait a few minutes and try again."));
    }
    if (has("http 401") || has("bad credentials")) {
        return hint(Severity::Error, tr("GitHub did not accept the token"),
                    tr("The token is wrong, expired or revoked. Create a new one and paste it in the token settings."),
                    FixKind::OpenTokenSettings, tr("Open token settings"));
    }
    if (has("already exists on this account") || has("name already exists")) {
        return hint(Severity::Error, tr("This repository name is already taken"),
                    tr("You already have a repository with this name on GitHub. Choose a different name."));
    }
    if (has("key is already in use")) {
        return hint(Severity::Warning, tr("This SSH key is already added"),
                    tr("GitHub already knows this key (perhaps on another account)."));
    }
    if (has("already_exists") || has("already exist")) {
        return hint(Severity::Warning, tr("It already exists"),
                    tr("A release with this tag or a file with this name already exists on GitHub."));
    }
    if (has("http 403") || has("resource not accessible")) {
        return hint(Severity::Error, tr("The token has too few permissions"),
                    tr("A classic token needs the scope \"repo\" (and \"admin:public_key\" to add SSH keys). "
                       "A fine-grained token needs read and write access to Administration and Contents."),
                    FixKind::OpenTokenSettings, tr("Open token settings"));
    }
    if (has("http 404")) {
        return hint(Severity::Error, tr("GitHub could not find it"),
                    tr("The repository or resource does not exist, or the token cannot see it (private "
                       "repositories need the \"repo\" scope)."),
                    FixKind::OpenTokenSettings, tr("Open token settings"));
    }
    return std::nullopt;
}

ErrorHint ErrorTranslator::generic(const QString& operation, const QString& output)
{
    QString firstLine;
    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty() && !trimmed.startsWith(QLatin1String("hint:"))) {
            firstLine = trimmed;
            break;
        }
    }
    return hint(Severity::Error, tr("%1 failed").arg(operation),
                firstLine.isEmpty() ? tr("Open the console below for details.") : firstLine,
                FixKind::ShowConsole, tr("Show details"));
}

} // namespace rl
