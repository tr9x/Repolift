/*
 * RepoLift — plain data types shared by the Git service and the UI.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QChar>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace rl {

enum class ChangeKind { Modified, Added, Deleted, Renamed, Copied, TypeChanged, Untracked, Conflicted };

struct FileChange {
    QString path;           ///< relative to the repository root (new path for renames)
    QString originalPath;   ///< old path of a rename / copy
    ChangeKind kind = ChangeKind::Modified;
    QChar indexStatus{u'.'};
    QChar worktreeStatus{u'.'};
    bool staged = false;
    bool unstaged = false;

    [[nodiscard]] QString badge() const
    {
        switch (kind) {
        case ChangeKind::Modified: return QStringLiteral("M");
        case ChangeKind::Added: return QStringLiteral("A");
        case ChangeKind::Deleted: return QStringLiteral("D");
        case ChangeKind::Renamed: return QStringLiteral("R");
        case ChangeKind::Copied: return QStringLiteral("C");
        case ChangeKind::TypeChanged: return QStringLiteral("T");
        case ChangeKind::Untracked: return QStringLiteral("?");
        case ChangeKind::Conflicted: return QStringLiteral("U");
        }
        return QStringLiteral("M");
    }
};

struct RepoStatus {
    QString root;
    QString branch;
    QString upstream;
    bool detached = false;
    bool hasCommits = true;
    int ahead = 0;
    int behind = 0;
    QList<FileChange> changes;
};

struct CommitInfo {
    QString hash;
    QString shortHash;
    QString author;
    QString date;
    QString subject;
};

enum class PullStrategy { FastForwardOnly, Merge, MergeUnrelated };

/// Owner / name pair of a GitHub repository.
struct RepoRef {
    QString owner;
    QString name;

    [[nodiscard]] bool isValid() const { return !owner.isEmpty() && !name.isEmpty(); }
    [[nodiscard]] QString fullName() const { return owner + QLatin1Char('/') + name; }
    [[nodiscard]] QString sshUrl() const
    {
        return QStringLiteral("git@github.com:%1/%2.git").arg(owner, name);
    }
    [[nodiscard]] QString webUrl() const
    {
        return QStringLiteral("https://github.com/%1/%2").arg(owner, name);
    }
};

} // namespace rl
