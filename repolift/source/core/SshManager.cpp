/*
 * RepoLift — SSH key management implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "core/SshManager.hpp"

#include "core/Async.hpp"
#include "core/AskpassHelper.hpp"
#include "core/ProcessRunner.hpp"
#include "core/Settings.hpp"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QtEndian>

#include <algorithm>
#include <memory>

namespace rl {

namespace {

QString readableType(const QString& token)
{
    if (token == QLatin1String("ssh-ed25519")) {
        return QStringLiteral("ED25519");
    }
    if (token == QLatin1String("ssh-rsa")) {
        return QStringLiteral("RSA");
    }
    if (token.startsWith(QLatin1String("ecdsa-sha2-"))) {
        return QStringLiteral("ECDSA");
    }
    if (token == QLatin1String("sk-ssh-ed25519@openssh.com")) {
        return QStringLiteral("ED25519-SK");
    }
    if (token.startsWith(QLatin1String("sk-ecdsa-sha2-"))) {
        return QStringLiteral("ECDSA-SK");
    }
    if (token == QLatin1String("ssh-dss")) {
        return QStringLiteral("DSA");
    }
    return token;
}

int typeRank(const QString& type)
{
    if (type.startsWith(QLatin1String("ED25519"))) {
        return 0;
    }
    if (type.startsWith(QLatin1String("ECDSA"))) {
        return 1;
    }
    if (type == QLatin1String("RSA")) {
        return 2;
    }
    return 3;
}

bool isEncryptedPrivateKey(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray head = file.read(8192);
    if (head.contains("ENCRYPTED")) {  // legacy PEM ("Proc-Type: 4,ENCRYPTED") and PKCS#8
        return true;
    }
    const QByteArray begin("-----BEGIN OPENSSH PRIVATE KEY-----");
    const qsizetype start = head.indexOf(begin);
    if (start < 0) {
        return false;
    }
    QByteArray body = head.mid(start + begin.size(), 160);
    body.replace('\n', "").replace('\r', "");
    const QByteArray raw = QByteArray::fromBase64(body.left(96));
    const QByteArray magic("openssh-key-v1\0", 15);
    if (!raw.startsWith(magic) || raw.size() < 19) {
        return false;
    }
    const quint32 length = qFromBigEndian<quint32>(raw.constData() + 15);
    if (length > 64 || raw.size() < static_cast<qsizetype>(19 + length)) {
        return false;
    }
    return raw.mid(19, length) != "none";
}

SshKeyInfo describeKey(const QString& privatePath, const QString& publicPath)
{
    SshKeyInfo info;
    info.privatePath = privatePath;
    info.publicPath = publicPath;
    info.encrypted = isEncryptedPrivateKey(privatePath);

    QFile pub(publicPath);
    if (pub.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString line = QString::fromUtf8(pub.readLine()).trimmed();
        const QStringList parts = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (parts.size() >= 2) {
            info.hasPublic = true;
            info.publicKeyText = line;
            info.type = readableType(parts.at(0));
            info.fingerprint = SshManager::fingerprintOf(line);
            info.comment = parts.mid(2).join(QLatin1Char(' '));
        }
    }
    return info;
}

} // namespace

QString SshKeyInfo::fileName() const
{
    return QFileInfo(privatePath).fileName();
}

SshManager::SshManager(ProcessRunner* runner, Settings* settings, QObject* parent)
    : QObject(parent)
    , m_runner(runner)
    , m_settings(settings)
{
    m_askpass = qEnvironmentVariable("SSH_ASKPASS");
    if (m_askpass.isEmpty()) {
        m_askpass = QStandardPaths::findExecutable(QStringLiteral("ksshaskpass"));
    }
}

QString SshManager::sshDirectory()
{
    return QDir::homePath() + QStringLiteral("/.ssh");
}

QString SshManager::fingerprintOf(const QString& publicKeyLine)
{
    const QStringList parts = publicKeyLine.trimmed().split(QRegularExpression(QStringLiteral("\\s+")),
                                                            Qt::SkipEmptyParts);
    if (parts.size() < 2) {
        return {};
    }
    const QByteArray blob = QByteArray::fromBase64(parts.at(1).toLatin1());
    if (blob.isEmpty()) {
        return {};
    }
    const QByteArray digest = QCryptographicHash::hash(blob, QCryptographicHash::Sha256);
    return QStringLiteral("SHA256:")
           + QString::fromLatin1(digest.toBase64(QByteArray::Base64Encoding | QByteArray::OmitTrailingEquals));
}

QList<SshKeyInfo> SshManager::scanKeysBlocking(const QString& sshDir)
{
    QList<SshKeyInfo> keys;
    const QDir dir(sshDir);
    if (!dir.exists()) {
        return keys;
    }
    QStringList seen;

    const QFileInfoList publicFiles = dir.entryInfoList({QStringLiteral("*.pub")}, QDir::Files, QDir::Name);
    for (const QFileInfo& pub : publicFiles) {
        const QString privatePath = pub.absoluteFilePath().chopped(4);
        if (QFileInfo(privatePath).isFile()) {
            keys.append(describeKey(privatePath, pub.absoluteFilePath()));
            seen << privatePath;
        }
    }
    // Well-known private keys that have no .pub next to them.
    for (const QString& name : {QStringLiteral("id_ed25519"), QStringLiteral("id_ecdsa"), QStringLiteral("id_rsa")}) {
        const QString privatePath = dir.absoluteFilePath(name);
        if (QFileInfo(privatePath).isFile() && !seen.contains(privatePath)) {
            keys.append(describeKey(privatePath, privatePath + QStringLiteral(".pub")));
        }
    }
    std::sort(keys.begin(), keys.end(), [](const SshKeyInfo& a, const SshKeyInfo& b) {
        if (typeRank(a.type) != typeRank(b.type)) {
            return typeRank(a.type) < typeRank(b.type);
        }
        return a.privatePath < b.privatePath;
    });
    return keys;
}

QString SshManager::suggestKeyPath(const QString& sshDir)
{
    const QDir dir(sshDir);
    QString candidate = dir.absoluteFilePath(QStringLiteral("id_ed25519"));
    if (!QFileInfo::exists(candidate) && !QFileInfo::exists(candidate + QStringLiteral(".pub"))) {
        return candidate;
    }
    candidate = dir.absoluteFilePath(QStringLiteral("id_ed25519_github"));
    for (int n = 2; QFileInfo::exists(candidate) || QFileInfo::exists(candidate + QStringLiteral(".pub")); ++n) {
        candidate = dir.absoluteFilePath(QStringLiteral("id_ed25519_github_%1").arg(n));
    }
    return candidate;
}

void SshManager::detectKeys(QObject* context, std::function<void(QList<SshKeyInfo>)> callback)
{
    const QString dir = sshDirectory();
    runAsync(context, [dir] { return scanKeysBlocking(dir); }, std::move(callback));
}

QString SshManager::activeKeyPath() const
{
    const QString path = m_settings->get<QString>(keys::kActiveSshKey);
    return (!path.isEmpty() && QFileInfo::exists(path)) ? path : QString();
}

void SshManager::setActiveKeyPath(const QString& path)
{
    if (path == m_settings->get<QString>(keys::kActiveSshKey)) {
        return;
    }
    m_settings->set(keys::kActiveSshKey, path);
    emit activeKeyChanged();
}

QStringList SshManager::identityArguments() const
{
    const QString key = activeKeyPath();
    if (key.isEmpty()) {
        return {};
    }
    return {QStringLiteral("-i"), key, QStringLiteral("-o"), QStringLiteral("IdentitiesOnly=yes")};
}

QString SshManager::gitSshCommand() const
{
    QStringList parts{QStringLiteral("ssh"),
                      QStringLiteral("-o"), QStringLiteral("StrictHostKeyChecking=accept-new"),
                      QStringLiteral("-o"), QStringLiteral("ConnectTimeout=20"),
                      QStringLiteral("-o"), QStringLiteral("ServerAliveInterval=15")};
    if (m_askpass.isEmpty()) {
        // No graphical passphrase prompt available: fail fast instead of waiting for a terminal.
        parts << QStringLiteral("-o") << QStringLiteral("BatchMode=yes");
    }
    const QStringList identity = identityArguments();
    for (const QString& part : identity) {
        parts << ProcessRunner::shellQuote(part);
    }
    return parts.join(QLatin1Char(' '));
}

QProcessEnvironment SshManager::environment() const
{
    QProcessEnvironment env;
    env.insert(QStringLiteral("GIT_SSH_COMMAND"), gitSshCommand());
    if (!m_askpass.isEmpty()) {
        env.insert(QStringLiteral("SSH_ASKPASS"), m_askpass);
        env.insert(QStringLiteral("SSH_ASKPASS_REQUIRE"), QStringLiteral("prefer"));
    }
    return env;
}

void SshManager::generateKey(const SshKeygenParams& params, QObject* context,
                             std::function<void(bool, const QString&)> callback)
{
    const QFileInfo target(params.privatePath);
    QDir().mkpath(target.absolutePath());
    QFile::setPermissions(target.absolutePath(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

    ProcessRequest request;
    request.program = QStringLiteral("ssh-keygen");
    request.arguments = {QStringLiteral("-t"), QStringLiteral("ed25519"),
                         QStringLiteral("-f"), params.privatePath,
                         QStringLiteral("-C"), params.comment};
    request.taskTitle = tr("Generating SSH key");
    request.timeoutMs = 60000;

    // The passphrase never appears on the command line and never touches the disk: ssh-keygen is
    // told to use this very executable as its SSH_ASKPASS helper (see AskpassHelper.hpp), and the
    // secret travels in the environment of that single child process only.
    if (params.passphrase.isEmpty()) {
        request.arguments << QStringLiteral("-N") << QString();
    } else {
        request.extraEnvironment.insert(QStringLiteral("SSH_ASKPASS"), QCoreApplication::applicationFilePath());
        request.extraEnvironment.insert(QStringLiteral("SSH_ASKPASS_REQUIRE"), QStringLiteral("force"));
        request.extraEnvironment.insert(QString::fromLatin1(askpass::kSecretVariable), params.passphrase);
        request.displayCommand = QStringLiteral("ssh-keygen -t ed25519 -f %1 -C %2 (passphrase hidden)")
                                     .arg(ProcessRunner::shellQuote(params.privatePath),
                                          ProcessRunner::shellQuote(params.comment));
    }

    m_runner->run(std::move(request), context, [callback = std::move(callback)](const ProcessResult& result) {
        callback(result.succeeded, result.succeeded ? QString() : result.combinedOutput());
    });
}

void SshManager::testConnection(QObject* context, std::function<void(const SshTestResult&)> callback)
{
    ProcessRequest request;
    request.program = QStringLiteral("ssh");
    request.arguments = {QStringLiteral("-T"),
                         QStringLiteral("-o"), QStringLiteral("StrictHostKeyChecking=accept-new"),
                         QStringLiteral("-o"), QStringLiteral("ConnectTimeout=15")};
    if (m_askpass.isEmpty()) {
        request.arguments << QStringLiteral("-o") << QStringLiteral("BatchMode=yes");
    }
    request.arguments << identityArguments() << QStringLiteral("git@github.com");
    request.extraEnvironment = environment();
    request.okExitCodes = {0, 1};  // GitHub answers a successful "ssh -T" with exit code 1
    request.timeoutMs = 40000;
    request.taskTitle = tr("Testing SSH connection to GitHub");

    m_runner->run(std::move(request), context, [callback = std::move(callback)](const ProcessResult& result) {
        SshTestResult test;
        test.started = result.started;
        test.output = result.combinedOutput();
        static const QRegularExpression hi(QStringLiteral(R"(Hi ([A-Za-z0-9-]+)! You've successfully authenticated)"));
        const QRegularExpressionMatch match = hi.match(test.output);
        if (result.succeeded && match.hasMatch()) {
            test.authenticated = true;
            test.username = match.captured(1);
        }
        callback(test);
    });
}

void SshManager::addToAgent(const QString& privatePath, QObject* context,
                            std::function<void(bool, const QString&)> callback)
{
    ProcessRequest request;
    request.program = QStringLiteral("ssh-add");
    request.arguments = {privatePath};
    request.extraEnvironment = environment();
    request.timeoutMs = 60000;
    request.taskTitle = tr("Adding the key to ssh-agent");
    m_runner->run(std::move(request), context, [callback = std::move(callback)](const ProcessResult& result) {
        callback(result.succeeded, result.succeeded ? QString() : result.combinedOutput());
    });
}

void SshManager::forgetKnownHost(const QString& host, QObject* context,
                                 std::function<void(bool, const QString&)> callback)
{
    ProcessRequest request;
    request.program = QStringLiteral("ssh-keygen");
    request.arguments = {QStringLiteral("-R"), host};
    request.timeoutMs = 15000;
    m_runner->run(std::move(request), context, [callback = std::move(callback)](const ProcessResult& result) {
        callback(result.succeeded, result.succeeded ? QString() : result.combinedOutput());
    });
}

} // namespace rl
