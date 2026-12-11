/*
 * RepoLift — GitHub REST API v3 client (repositories, visibility, releases, SSH keys).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QNetworkReply>
#include <QObject>
#include <QPixmap>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>
#include <memory>

class QNetworkAccessManager;

namespace rl {

class ActivityLog;

struct UserProfile {
    qint64 id = 0;
    QString login;
    QString name;
    QString email;
    QString avatarUrl;
    QString htmlUrl;
    QStringList scopes;   ///< X-OAuth-Scopes of a classic token (empty for fine-grained tokens)

    [[nodiscard]] bool isValid() const { return !login.isEmpty(); }
    /// GitHub private "noreply" address that is safe to publish in commits.
    [[nodiscard]] QString noreplyEmail() const
    {
        return QStringLiteral("%1+%2@users.noreply.github.com").arg(id).arg(login);
    }
};

struct RepoInfo {
    qint64 id = 0;
    QString name;
    QString owner;
    QString description;
    QString sshUrl;
    QString htmlUrl;
    QString defaultBranch;
    QString language;
    QDateTime updatedAt;
    bool isPrivate = false;
    bool isFork = false;
    bool isArchived = false;
    bool canAdmin = false;
    bool canPush = false;

    [[nodiscard]] QString fullName() const { return owner + QLatin1Char('/') + name; }
};

struct ReleaseRequest {
    QString owner;
    QString repo;
    QString tag;
    QString title;
    QString notes;
    QString targetBranch;       ///< used only when the tag does not exist yet
    bool draft = false;
    bool prerelease = false;
    bool generateNotes = false;
};

struct ReleaseInfo {
    qint64 id = 0;
    QString tag;
    QString htmlUrl;
    QString uploadUrl;                 ///< URL template returned by GitHub
    QHash<QString, qint64> assets;     ///< asset name -> asset id
};

struct ApiError {
    int httpStatus = 0;                ///< 0 = network-level failure
    QString message;                   ///< "message" field of GitHub's reply or the network error text
    QString code;                      ///< first error code, e.g. "already_exists"
    QStringList details;
    bool rateLimited = false;

    /// Stable English summary, used for display and by ErrorTranslator ("HTTP 422: ...").
    [[nodiscard]] QString summary() const;
};

template <typename T>
struct ApiResult {
    bool ok = false;
    T value{};
    ApiError error;
};

class GitHubApi : public QObject {
    Q_OBJECT
public:
    template <typename T>
    using Callback = std::function<void(const ApiResult<T>&)>;

    explicit GitHubApi(ActivityLog* log, QObject* parent = nullptr);
    ~GitHubApi() override;

    void setToken(const QString& token);
    [[nodiscard]] bool hasToken() const { return !m_token.isEmpty(); }
    [[nodiscard]] const QString& token() const { return m_token; }
    /// Overrides https://api.github.com (used by tests and GitHub Enterprise setups).
    void setApiBase(const QUrl& base);

    [[nodiscard]] const UserProfile& profile() const { return m_profile; }
    void clearProfile();

    void verifyToken(QObject* context, Callback<UserProfile> callback);
    void fetchAvatar(const QString& url, QObject* context, std::function<void(const QPixmap&)> callback);
    void listRepositories(QObject* context, Callback<QList<RepoInfo>> callback);
    void createRepository(const QString& name, const QString& description, bool isPrivate, QObject* context,
                          Callback<RepoInfo> callback);
    void setRepositoryPrivate(const QString& owner, const QString& repo, bool isPrivate, QObject* context,
                              Callback<RepoInfo> callback);
    void createRelease(const ReleaseRequest& request, QObject* context, Callback<ReleaseInfo> callback);
    void getReleaseByTag(const QString& owner, const QString& repo, const QString& tag, QObject* context,
                         Callback<ReleaseInfo> callback);
    void deleteReleaseAsset(const QString& owner, const QString& repo, qint64 assetId, QObject* context,
                            Callback<bool> callback);
    /// Streams the file to the release; `progress` reports (bytesSent, bytesTotal).
    QNetworkReply* uploadReleaseAsset(const ReleaseInfo& release, const QString& filePath, QObject* context,
                                      std::function<void(qint64, qint64)> progress, Callback<QString> callback);
    void addSshKey(const QString& title, const QString& publicKey, QObject* context, Callback<bool> callback);

signals:
    void profileChanged();

private:
    struct Raw {
        int status = 0;
        QByteArray body;
        QNetworkReply::NetworkError networkError = QNetworkReply::NoError;
        QString networkErrorText;
        QStringList scopes;
    };
    struct RepoListState;

    QNetworkReply* send(const QByteArray& verb, const QUrl& url, const QByteArray& body, QObject* context,
                        const QString& taskTitle, std::function<void(const Raw&)> done);
    QNetworkRequest makeRequest(const QUrl& url, bool json) const;
    void watch(QNetworkReply* reply, const QString& label, QObject* context, int taskId,
               std::function<void(const Raw&)> done);
    void fetchRepositoryPage(std::shared_ptr<RepoListState> state, QObject* context,
                             Callback<QList<RepoInfo>> callback);
    [[nodiscard]] QUrl url(const QString& path) const;
    [[nodiscard]] static ApiError errorFrom(const Raw& raw);

    ActivityLog* m_log;
    QNetworkAccessManager* m_manager;
    QString m_token;
    QString m_apiBase;
    UserProfile m_profile;
};

} // namespace rl
