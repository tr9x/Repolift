/*
 * RepoLift — GitHub REST API v3 client implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "core/GitHubApi.hpp"

#include "core/ActivityLog.hpp"
#include "core/AppInfo.hpp"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QPointer>
#include <QRegularExpression>
#include <QTimer>
#include <QUrlQuery>

namespace rl {

namespace {

constexpr int kPageSize = 100;
constexpr int kMaxPages = 30;

RepoInfo parseRepo(const QJsonObject& o)
{
    RepoInfo repo;
    repo.id = o.value(QLatin1String("id")).toInteger();
    repo.name = o.value(QLatin1String("name")).toString();
    repo.owner = o.value(QLatin1String("owner")).toObject().value(QLatin1String("login")).toString();
    repo.description = o.value(QLatin1String("description")).toString();
    repo.sshUrl = o.value(QLatin1String("ssh_url")).toString();
    repo.htmlUrl = o.value(QLatin1String("html_url")).toString();
    repo.defaultBranch = o.value(QLatin1String("default_branch")).toString();
    repo.language = o.value(QLatin1String("language")).toString();
    repo.updatedAt = QDateTime::fromString(o.value(QLatin1String("updated_at")).toString(), Qt::ISODate);
    repo.isPrivate = o.value(QLatin1String("private")).toBool();
    repo.isFork = o.value(QLatin1String("fork")).toBool();
    repo.isArchived = o.value(QLatin1String("archived")).toBool();
    const QJsonObject permissions = o.value(QLatin1String("permissions")).toObject();
    repo.canAdmin = permissions.value(QLatin1String("admin")).toBool();
    repo.canPush = permissions.value(QLatin1String("push")).toBool();
    return repo;
}

ReleaseInfo parseRelease(const QJsonObject& o)
{
    ReleaseInfo release;
    release.id = o.value(QLatin1String("id")).toInteger();
    release.tag = o.value(QLatin1String("tag_name")).toString();
    release.htmlUrl = o.value(QLatin1String("html_url")).toString();
    release.uploadUrl = o.value(QLatin1String("upload_url")).toString();
    const QJsonArray assets = o.value(QLatin1String("assets")).toArray();
    for (const QJsonValue& value : assets) {
        const QJsonObject asset = value.toObject();
        release.assets.insert(asset.value(QLatin1String("name")).toString(),
                              asset.value(QLatin1String("id")).toInteger());
    }
    return release;
}

QByteArray toJson(const QJsonObject& object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

} // namespace

QString ApiError::summary() const
{
    if (httpStatus == 0) {
        return QStringLiteral("Network error: %1").arg(message);
    }
    QString text = QStringLiteral("HTTP %1: %2").arg(httpStatus).arg(message);
    if (!details.isEmpty()) {
        text += QStringLiteral(" (%1)").arg(details.join(QStringLiteral("; ")));
    }
    return text;
}

GitHubApi::GitHubApi(ActivityLog* log, QObject* parent)
    : QObject(parent)
    , m_log(log)
    , m_manager(new QNetworkAccessManager(this))
    , m_apiBase(QStringLiteral("https://api.github.com"))
{
}

GitHubApi::~GitHubApi() = default;

void GitHubApi::setToken(const QString& token)
{
    m_token = token.trimmed();
}

void GitHubApi::setApiBase(const QUrl& base)
{
    QString text = base.toString();
    while (text.endsWith(QLatin1Char('/'))) {
        text.chop(1);
    }
    m_apiBase = text;
}

void GitHubApi::clearProfile()
{
    if (m_profile.isValid()) {
        m_profile = UserProfile{};
        emit profileChanged();
    }
}

QUrl GitHubApi::url(const QString& path) const
{
    return QUrl(m_apiBase + path);
}

QNetworkRequest GitHubApi::makeRequest(const QUrl& url, bool json) const
{
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    request.setHeader(QNetworkRequest::UserAgentHeader, app::userAgent());
    if (!m_token.isEmpty()) {
        request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    }
    if (json) {
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    }
    request.setTransferTimeout(30000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    return request;
}

ApiError GitHubApi::errorFrom(const Raw& raw)
{
    ApiError error;
    error.httpStatus = raw.status;
    if (raw.status == 0) {
        error.message = raw.networkErrorText;
        return error;
    }
    const QJsonObject object = QJsonDocument::fromJson(raw.body).object();
    error.message = object.value(QLatin1String("message")).toString();
    if (error.message.isEmpty()) {
        error.message = QString::fromUtf8(raw.body.left(200)).trimmed();
    }
    const QJsonArray errors = object.value(QLatin1String("errors")).toArray();
    for (const QJsonValue& value : errors) {
        if (value.isObject()) {
            const QJsonObject item = value.toObject();
            const QString code = item.value(QLatin1String("code")).toString();
            const QString message = item.value(QLatin1String("message")).toString();
            const QString field = item.value(QLatin1String("field")).toString();
            if (error.code.isEmpty()) {
                error.code = code;
            }
            if (!message.isEmpty()) {
                error.details << message;
            } else if (!field.isEmpty()) {
                error.details << field + QStringLiteral(": ") + code;
            } else if (!code.isEmpty()) {
                error.details << code;
            }
        } else if (value.isString()) {
            error.details << value.toString();
        }
    }
    error.rateLimited = (raw.status == 403 || raw.status == 429)
                        && error.message.contains(QLatin1String("rate limit"), Qt::CaseInsensitive);
    return error;
}

void GitHubApi::watch(QNetworkReply* reply, const QString& label, QObject* context, int taskId,
                      std::function<void(const Raw&)> done)
{
    QPointer<QObject> guard(context);
    const bool hasContext = context != nullptr;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, label, guard, hasContext, taskId, done = std::move(done)] {
                Raw raw;
                raw.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                raw.body = reply->readAll();
                raw.networkError = reply->error();
                raw.networkErrorText = reply->errorString();
                const QString scopes = QString::fromLatin1(reply->rawHeader("X-OAuth-Scopes"));
                if (!scopes.isEmpty()) {
                    raw.scopes = scopes.split(QRegularExpression(QStringLiteral("\\s*,\\s*")), Qt::SkipEmptyParts);
                }
                reply->deleteLater();

                const bool ok = raw.status >= 200 && raw.status < 300;
                if (taskId != 0) {
                    m_log->endTask(taskId, ok);
                }
                if (ok) {
                    m_log->info(QStringLiteral("GitHub API: %1 -> %2").arg(label).arg(raw.status));
                } else {
                    m_log->error(QStringLiteral("GitHub API: %1 -> %2").arg(label, errorFrom(raw).summary()));
                }
                if (!hasContext || !guard.isNull()) {
                    done(raw);
                }
            });
}

QNetworkReply* GitHubApi::send(const QByteArray& verb, const QUrl& url, const QByteArray& body, QObject* context,
                               const QString& taskTitle, std::function<void(const Raw&)> done)
{
    const QNetworkRequest request = makeRequest(url, !body.isEmpty());
    QNetworkReply* reply = (verb == "GET") ? m_manager->get(request)
                                           : m_manager->sendCustomRequest(request, verb, body);
    const int taskId = taskTitle.isEmpty() ? 0 : m_log->beginTask(taskTitle);
    watch(reply, QString::fromLatin1(verb) + QLatin1Char(' ') + url.path(), context, taskId, std::move(done));
    return reply;
}

void GitHubApi::verifyToken(QObject* context, Callback<UserProfile> callback)
{
    send("GET", url(QStringLiteral("/user")), {}, context, tr("Verifying the GitHub token"),
         [this, callback = std::move(callback)](const Raw& raw) {
             ApiResult<UserProfile> result;
             if (raw.status != 200) {
                 result.error = errorFrom(raw);
                 callback(result);
                 return;
             }
             const QJsonObject o = QJsonDocument::fromJson(raw.body).object();
             UserProfile profile;
             profile.id = o.value(QLatin1String("id")).toInteger();
             profile.login = o.value(QLatin1String("login")).toString();
             profile.name = o.value(QLatin1String("name")).toString();
             profile.email = o.value(QLatin1String("email")).toString();
             profile.avatarUrl = o.value(QLatin1String("avatar_url")).toString();
             profile.htmlUrl = o.value(QLatin1String("html_url")).toString();
             profile.scopes = raw.scopes;
             if (!profile.isValid()) {
                 result.error.message = tr("Unexpected reply from GitHub.");
                 callback(result);
                 return;
             }
             m_profile = profile;
             result.ok = true;
             result.value = profile;
             emit profileChanged();
             callback(result);
         });
}

void GitHubApi::fetchAvatar(const QString& avatarUrl, QObject* context, std::function<void(const QPixmap&)> callback)
{
    QUrl address(avatarUrl);
    QUrlQuery query(address);
    query.addQueryItem(QStringLiteral("s"), QStringLiteral("160"));
    address.setQuery(query);

    QNetworkRequest request(address);
    request.setHeader(QNetworkRequest::UserAgentHeader, app::userAgent());
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(15000);
    QNetworkReply* reply = m_manager->get(request);

    QPointer<QObject> guard(context);
    const bool hasContext = context != nullptr;
    connect(reply, &QNetworkReply::finished, this, [reply, guard, hasContext, callback = std::move(callback)] {
        QPixmap pixmap;
        if (reply->error() == QNetworkReply::NoError) {
            pixmap.loadFromData(reply->readAll());
        }
        reply->deleteLater();
        if (!hasContext || !guard.isNull()) {
            callback(pixmap);
        }
    });
}

struct GitHubApi::RepoListState {
    QList<RepoInfo> repos;
    int page = 1;
};

void GitHubApi::listRepositories(QObject* context, Callback<QList<RepoInfo>> callback)
{
    fetchRepositoryPage(std::make_shared<RepoListState>(), context, std::move(callback));
}

void GitHubApi::fetchRepositoryPage(std::shared_ptr<RepoListState> state, QObject* context,
                                    Callback<QList<RepoInfo>> callback)
{
    QUrl address = url(QStringLiteral("/user/repos"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("per_page"), QString::number(kPageSize));
    query.addQueryItem(QStringLiteral("sort"), QStringLiteral("updated"));
    query.addQueryItem(QStringLiteral("affiliation"), QStringLiteral("owner,collaborator,organization_member"));
    query.addQueryItem(QStringLiteral("page"), QString::number(state->page));
    address.setQuery(query);

    send("GET", address, {}, context, tr("Loading repositories"),
         [this, state, context, callback](const Raw& raw) {
             ApiResult<QList<RepoInfo>> result;
             if (raw.status != 200) {
                 result.error = errorFrom(raw);
                 callback(result);
                 return;
             }
             const QJsonArray page = QJsonDocument::fromJson(raw.body).array();
             for (const QJsonValue& value : page) {
                 state->repos.append(parseRepo(value.toObject()));
             }
             if (page.size() >= kPageSize && state->page < kMaxPages) {
                 ++state->page;
                 fetchRepositoryPage(state, context, callback);
                 return;
             }
             result.ok = true;
             result.value = state->repos;
             callback(result);
         });
}

void GitHubApi::createRepository(const QString& name, const QString& description, bool isPrivate, QObject* context,
                                 Callback<RepoInfo> callback)
{
    const QJsonObject body{{QStringLiteral("name"), name},
                           {QStringLiteral("description"), description},
                           {QStringLiteral("private"), isPrivate},
                           {QStringLiteral("auto_init"), false}};
    send("POST", url(QStringLiteral("/user/repos")), toJson(body), context, tr("Creating the repository on GitHub"),
         [callback = std::move(callback)](const Raw& raw) {
             ApiResult<RepoInfo> result;
             if (raw.status != 201) {
                 result.error = errorFrom(raw);
             } else {
                 result.ok = true;
                 result.value = parseRepo(QJsonDocument::fromJson(raw.body).object());
             }
             callback(result);
         });
}

void GitHubApi::setRepositoryPrivate(const QString& owner, const QString& repo, bool isPrivate, QObject* context,
                                     Callback<RepoInfo> callback)
{
    const QJsonObject body{{QStringLiteral("private"), isPrivate}};
    send("PATCH", url(QStringLiteral("/repos/%1/%2").arg(owner, repo)), toJson(body), context,
         tr("Changing repository visibility"), [callback = std::move(callback)](const Raw& raw) {
             ApiResult<RepoInfo> result;
             if (raw.status != 200) {
                 result.error = errorFrom(raw);
             } else {
                 result.ok = true;
                 result.value = parseRepo(QJsonDocument::fromJson(raw.body).object());
             }
             callback(result);
         });
}

void GitHubApi::createRelease(const ReleaseRequest& request, QObject* context, Callback<ReleaseInfo> callback)
{
    QJsonObject body{{QStringLiteral("tag_name"), request.tag},
                     {QStringLiteral("name"), request.title.isEmpty() ? request.tag : request.title},
                     {QStringLiteral("body"), request.notes},
                     {QStringLiteral("draft"), request.draft},
                     {QStringLiteral("prerelease"), request.prerelease},
                     {QStringLiteral("generate_release_notes"), request.generateNotes}};
    if (!request.targetBranch.isEmpty()) {
        body.insert(QStringLiteral("target_commitish"), request.targetBranch);
    }
    send("POST", url(QStringLiteral("/repos/%1/%2/releases").arg(request.owner, request.repo)), toJson(body), context,
         tr("Creating the release"), [callback = std::move(callback)](const Raw& raw) {
             ApiResult<ReleaseInfo> result;
             if (raw.status != 201) {
                 result.error = errorFrom(raw);
             } else {
                 result.ok = true;
                 result.value = parseRelease(QJsonDocument::fromJson(raw.body).object());
             }
             callback(result);
         });
}

void GitHubApi::getReleaseByTag(const QString& owner, const QString& repo, const QString& tag, QObject* context,
                                Callback<ReleaseInfo> callback)
{
    const QString encodedTag = QString::fromLatin1(QUrl::toPercentEncoding(tag));
    send("GET", url(QStringLiteral("/repos/%1/%2/releases/tags/%3").arg(owner, repo, encodedTag)), {}, context,
         tr("Looking up the release"), [callback = std::move(callback)](const Raw& raw) {
             ApiResult<ReleaseInfo> result;
             if (raw.status != 200) {
                 result.error = errorFrom(raw);
             } else {
                 result.ok = true;
                 result.value = parseRelease(QJsonDocument::fromJson(raw.body).object());
             }
             callback(result);
         });
}

void GitHubApi::deleteReleaseAsset(const QString& owner, const QString& repo, qint64 assetId, QObject* context,
                                   Callback<bool> callback)
{
    send("DELETE", url(QStringLiteral("/repos/%1/%2/releases/assets/%3").arg(owner, repo).arg(assetId)), {}, context,
         tr("Removing the old file from the release"), [callback = std::move(callback)](const Raw& raw) {
             ApiResult<bool> result;
             if (raw.status != 204) {
                 result.error = errorFrom(raw);
             } else {
                 result.ok = true;
                 result.value = true;
             }
             callback(result);
         });
}

QNetworkReply* GitHubApi::uploadReleaseAsset(const ReleaseInfo& release, const QString& filePath, QObject* context,
                                             std::function<void(qint64, qint64)> progress,
                                             Callback<QString> callback)
{
    auto file = std::make_unique<QFile>(filePath);
    if (!file->open(QIODevice::ReadOnly)) {
        ApiResult<QString> failed;
        failed.error.message = tr("Cannot read the file: %1").arg(file->errorString());
        QTimer::singleShot(0, this, [callback = std::move(callback), failed] { callback(failed); });
        return nullptr;
    }

    QString base = release.uploadUrl;
    const qsizetype brace = base.indexOf(QLatin1Char('{'));
    if (brace >= 0) {
        base.truncate(brace);
    }
    const QString name = QFileInfo(filePath).fileName();
    QUrl address(base);
    QUrlQuery query(address);
    query.addQueryItem(QStringLiteral("name"), name);
    address.setQuery(query);

    QNetworkRequest request = makeRequest(address, false);
    const QString mime = QMimeDatabase().mimeTypeForFile(filePath, QMimeDatabase::MatchExtension).name();
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      mime.isEmpty() ? QStringLiteral("application/octet-stream") : mime);
    request.setHeader(QNetworkRequest::ContentLengthHeader, file->size());
    request.setTransferTimeout(120000);

    QNetworkReply* reply = m_manager->post(request, file.get());
    file.release()->setParent(reply);  // the file must outlive the upload; the reply owns it now

    const int taskId = m_log->beginTask(tr("Uploading %1").arg(name));
    connect(reply, &QNetworkReply::uploadProgress, this, [this, name, progress = std::move(progress)](qint64 sent, qint64 total) {
        if (total <= 0) {
            return;  // Qt also reports (0, 0) before the request starts and after it has finished
        }
        m_log->setProgress(static_cast<int>(sent * 100 / total), tr("Uploading %1").arg(name));
        if (progress) {
            progress(sent, total);
        }
    });
    watch(reply, QStringLiteral("POST ") + address.path(), context, taskId,
          [callback = std::move(callback), name](const Raw& raw) {
              ApiResult<QString> result;
              if (raw.status != 201) {
                  result.error = errorFrom(raw);
              } else {
                  result.ok = true;
                  result.value = name;
              }
              callback(result);
          });
    return reply;
}

void GitHubApi::addSshKey(const QString& title, const QString& publicKey, QObject* context, Callback<bool> callback)
{
    const QJsonObject body{{QStringLiteral("title"), title}, {QStringLiteral("key"), publicKey}};
    send("POST", url(QStringLiteral("/user/keys")), toJson(body), context, tr("Adding the SSH key to GitHub"),
         [callback = std::move(callback)](const Raw& raw) {
             ApiResult<bool> result;
             if (raw.status != 201) {
                 result.error = errorFrom(raw);
             } else {
                 result.ok = true;
                 result.value = true;
             }
             callback(result);
         });
}

} // namespace rl
