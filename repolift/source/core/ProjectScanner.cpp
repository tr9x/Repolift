/*
 * RepoLift — folder analysis implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "core/ProjectScanner.hpp"

#include "core/AppInfo.hpp"

#include <QDir>
#include <QFileInfo>
#include <QSet>

#include <algorithm>

namespace rl::scanner {

namespace {

constexpr int kMaxVisited = 4000;
constexpr int kMaxDepth = 2;

bool isExampleName(const QString& lowerName)
{
    static const QStringList suffixes{QStringLiteral(".example"), QStringLiteral(".sample"),
                                      QStringLiteral(".template"), QStringLiteral(".dist"),
                                      QStringLiteral(".defaults")};
    return std::any_of(suffixes.begin(), suffixes.end(),
                       [&lowerName](const QString& suffix) { return lowerName.endsWith(suffix); });
}

} // namespace

SensitiveKind classifySensitive(const QString& relativePath)
{
    const QString name = QFileInfo(relativePath).fileName().toLower();
    if (name == QLatin1String(".env")
        || (name.startsWith(QLatin1String(".env.")) && !isExampleName(name))
        || (name.endsWith(QLatin1String(".env")) && name.size() > 4)) {
        return SensitiveKind::EnvFile;
    }
    // Private keys: id_rsa, id_ed25519, id_ed25519_github ... (public ".pub" files contain a dot).
    if (name.startsWith(QLatin1String("id_")) && !name.contains(QLatin1Char('.'))) {
        return SensitiveKind::PrivateKey;
    }
    static const QStringList containerSuffixes{QStringLiteral(".pem"), QStringLiteral(".key"),
                                               QStringLiteral(".p12"), QStringLiteral(".pfx"),
                                               QStringLiteral(".ppk"), QStringLiteral(".jks"),
                                               QStringLiteral(".keystore")};
    for (const QString& suffix : containerSuffixes) {
        if (name.endsWith(suffix)) {
            return SensitiveKind::KeyContainer;
        }
    }
    static const QSet<QString> credentialNames{
        QStringLiteral(".netrc"),          QStringLiteral(".git-credentials"), QStringLiteral(".pgpass"),
        QStringLiteral(".htpasswd"),       QStringLiteral("credentials.json"), QStringLiteral("secrets.json"),
        QStringLiteral("service-account.json")};
    if (credentialNames.contains(name) || name.endsWith(QLatin1String(".kdbx"))
        || relativePath.endsWith(QLatin1String(".aws/credentials"))) {
        return SensitiveKind::Credentials;
    }
    return SensitiveKind::None;
}

ProjectProfile detectProject(const QString& folder)
{
    ProjectProfile profile;
    const QDir root(folder);
    profile.hasGitDir = QFileInfo::exists(root.filePath(QStringLiteral(".git")));

    const QStringList topLevel = root.entryList(QDir::Files | QDir::Hidden, QDir::Name);
    for (const QString& name : topLevel) {
        const QString lower = name.toLower();
        if (lower == QLatin1String("readme") || lower.startsWith(QLatin1String("readme."))) {
            profile.hasReadme = true;
        } else if (lower == QLatin1String("license") || lower.startsWith(QLatin1String("license."))
                   || lower == QLatin1String("copying") || lower.startsWith(QLatin1String("copying."))) {
            profile.hasLicense = true;
        } else if (name == QLatin1String(".gitignore")) {
            profile.hasGitignore = true;
        }
    }

    int cpp = 0;
    int rust = 0;
    int python = 0;
    int linuxScore = 0;
    int visited = 0;
    const auto addEvidence = [&profile](const QString& text) {
        if (!profile.evidence.contains(text) && profile.evidence.size() < 5) {
            profile.evidence << text;
        }
    };

    static const QSet<QString> skipDirectories{
        QStringLiteral(".git"), QStringLiteral("node_modules"), QStringLiteral("target"),   QStringLiteral("build"),
        QStringLiteral("dist"), QStringLiteral("__pycache__"),  QStringLiteral(".venv"),    QStringLiteral("venv"),
        QStringLiteral(".cache"), QStringLiteral(".idea"),      QStringLiteral(".vscode")};
    static const QSet<QString> cppSuffixes{QStringLiteral("cpp"), QStringLiteral("cc"),  QStringLiteral("cxx"),
                                           QStringLiteral("hpp"), QStringLiteral("hh"),  QStringLiteral("hxx"),
                                           QStringLiteral("h"),   QStringLiteral("c")};

    struct Pending {
        QString path;
        int depth;
    };
    QList<Pending> queue{{folder, 0}};
    while (!queue.isEmpty() && visited < kMaxVisited) {
        const Pending current = queue.takeFirst();
        const QFileInfoList entries = QDir(current.path).entryInfoList(
            QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name);
        for (const QFileInfo& entry : entries) {
            if (++visited > kMaxVisited) {
                break;
            }
            const QString name = entry.fileName();
            if (entry.isDir()) {
                if (current.depth < kMaxDepth && !entry.isSymLink() && !skipDirectories.contains(name)) {
                    queue.append({entry.absoluteFilePath(), current.depth + 1});
                }
                continue;
            }
            const QString suffix = entry.suffix().toLower();
            if (name == QLatin1String("CMakeLists.txt") || name == QLatin1String("meson.build")) {
                cpp += 5;
                addEvidence(name);
            } else if (name == QLatin1String("Cargo.toml")) {
                rust += 10;
                addEvidence(name);
            } else if (name == QLatin1String("pyproject.toml") || name == QLatin1String("setup.py")
                       || name == QLatin1String("requirements.txt") || name == QLatin1String("Pipfile")) {
                python += 5;
                addEvidence(name);
            } else if (name == QLatin1String("PKGBUILD")) {
                linuxScore += 8;
                addEvidence(name);
            } else if (suffix == QLatin1String("rs")) {
                rust += 1;
                addEvidence(QStringLiteral("*.rs"));
            } else if (suffix == QLatin1String("py")) {
                python += 1;
                addEvidence(QStringLiteral("*.py"));
            } else if (suffix == QLatin1String("pro") || suffix == QLatin1String("pri")) {
                cpp += 4;
                addEvidence(QStringLiteral("*.pro"));
            } else if (cppSuffixes.contains(suffix)) {
                cpp += 1;
                addEvidence(QStringLiteral("*.") + suffix);
            } else if (suffix == QLatin1String("desktop") || suffix == QLatin1String("service")) {
                linuxScore += 3;
                addEvidence(QStringLiteral("*.") + suffix);
            } else if (suffix == QLatin1String("sh")) {
                linuxScore += 1;
                addEvidence(QStringLiteral("*.sh"));
            }
        }
    }

    constexpr int kThreshold = 3;
    if (rust >= kThreshold && rust >= cpp && rust >= python) {
        profile.kind = ProjectKind::Rust;
    } else if (cpp >= kThreshold && cpp >= python) {
        profile.kind = ProjectKind::Cpp;
    } else if (python >= kThreshold) {
        profile.kind = ProjectKind::Python;
    } else if (linuxScore >= kThreshold) {
        profile.kind = ProjectKind::Linux;
    } else {
        profile.kind = ProjectKind::General;
    }
    return profile;
}

FileReport analyzeFiles(const QString& root, const QStringList& relativePaths)
{
    FileReport report;
    const QDir dir(root);
    for (const QString& relative : relativePaths) {
        const QFileInfo info(dir.filePath(relative));
        if (!info.isFile()) {
            continue;  // deleted files and directories need no checks
        }
        const qint64 size = info.size();
        ++report.fileCount;
        report.totalBytes += size;

        if (size >= app::kLargeFileBlockBytes) {
            report.issues.append({IssueType::TooLarge, SensitiveKind::None, relative, size});
        } else if (size > app::kLargeFileWarnBytes) {
            report.issues.append({IssueType::Large, SensitiveKind::None, relative, size});
        }
        const SensitiveKind sensitive = classifySensitive(relative);
        if (sensitive != SensitiveKind::None) {
            report.issues.append({IssueType::Sensitive, sensitive, relative, size});
        }
    }
    return report;
}

} // namespace rl::scanner
