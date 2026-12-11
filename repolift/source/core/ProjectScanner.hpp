/*
 * RepoLift — folder analysis: project type detection and pre-flight checks (large / sensitive files).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace rl {

enum class ProjectKind { General, Cpp, Rust, Python, Linux };

struct ProjectProfile {
    ProjectKind kind = ProjectKind::General;
    bool hasGitDir = false;
    bool hasReadme = false;
    bool hasLicense = false;
    bool hasGitignore = false;
    QStringList evidence;   ///< e.g. "CMakeLists.txt", "*.cpp" — shown next to the detected type
};

enum class IssueType { Large, TooLarge, Sensitive };

enum class SensitiveKind { None, EnvFile, PrivateKey, KeyContainer, Credentials };

struct FileIssue {
    IssueType type = IssueType::Large;
    SensitiveKind sensitive = SensitiveKind::None;
    QString path;           ///< relative to the scanned root
    qint64 size = 0;
};

struct FileReport {
    QList<FileIssue> issues;
    qint64 totalBytes = 0;
    int fileCount = 0;

    /// True when GitHub would reject the push (a file of 100 MiB or more).
    [[nodiscard]] bool hasBlocking() const
    {
        for (const FileIssue& issue : issues) {
            if (issue.type == IssueType::TooLarge) {
                return true;
            }
        }
        return false;
    }
};

namespace scanner {

/// Blocking: inspects the folder (shallow). Call it from a worker thread (see runAsync()).
[[nodiscard]] ProjectProfile detectProject(const QString& folder);

/// Blocking: stats the files and flags large and sensitive ones.
[[nodiscard]] FileReport analyzeFiles(const QString& root, const QStringList& relativePaths);

[[nodiscard]] SensitiveKind classifySensitive(const QString& relativePath);

} // namespace scanner

} // namespace rl
