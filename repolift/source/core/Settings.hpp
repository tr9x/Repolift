/*
 * RepoLift — thin typed wrapper over QSettings (window geometry, language, last inputs).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QByteArray>
#include <QLatin1String>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QVariant>

namespace rl::keys {

inline constexpr QLatin1String kLanguage{"ui/language"};
inline constexpr QLatin1String kWindowGeometry{"ui/windowGeometry"};
inline constexpr QLatin1String kWindowState{"ui/windowState"};
inline constexpr QLatin1String kLastPage{"ui/lastPage"};
inline constexpr QLatin1String kConsoleExpanded{"ui/consoleExpanded"};
inline constexpr QLatin1String kConsoleHeight{"ui/consoleHeight"};
inline constexpr QLatin1String kLocalSplitter{"ui/localSplitter"};
inline constexpr QLatin1String kLocalRightSplitter{"ui/localRightSplitter"};
inline constexpr QLatin1String kReposSplitter{"ui/reposSplitter"};
inline constexpr QLatin1String kSettingsTab{"ui/settingsTab"};

inline constexpr QLatin1String kActiveSshKey{"ssh/activeKey"};
inline constexpr QLatin1String kLastKeyComment{"ssh/lastComment"};

inline constexpr QLatin1String kNewProjectFolder{"newProject/folder"};
inline constexpr QLatin1String kNewProjectPrivate{"newProject/private"};
inline constexpr QLatin1String kNewProjectReadme{"newProject/readme"};
inline constexpr QLatin1String kNewProjectGitignore{"newProject/gitignore"};
inline constexpr QLatin1String kNewProjectLicense{"newProject/license"};
inline constexpr QLatin1String kNewProjectCommitMessage{"newProject/commitMessage"};

inline constexpr QLatin1String kLocalProject{"local/lastProject"};
inline constexpr QLatin1String kRecentProjects{"local/recentProjects"};

inline constexpr QLatin1String kCloneParent{"repos/cloneParent"};
inline constexpr QLatin1String kLastReleaseDir{"repos/lastReleaseDir"};
inline constexpr QLatin1String kReposFilter{"repos/filter"};

} // namespace rl::keys

namespace rl {

class Settings : public QObject {
    Q_OBJECT
public:
    explicit Settings(QObject* parent = nullptr);

    template <typename T>
    [[nodiscard]] T get(QLatin1String key, const T& fallback = T{}) const
    {
        const QVariant stored = m_store.value(QString(key));
        if (!stored.isValid() || !stored.canConvert<T>()) {
            return fallback;
        }
        return stored.value<T>();
    }

    void set(QLatin1String key, const QVariant& value);
    void remove(QLatin1String key);

    /// Moves `path` to the front of a most-recently-used string list (max `limit` entries).
    void pushRecent(QLatin1String key, const QString& path, int limit = 10);

    void sync();

private:
    mutable QSettings m_store;
};

} // namespace rl
