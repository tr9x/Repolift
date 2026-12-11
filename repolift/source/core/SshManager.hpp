/*
 * RepoLift — SSH key detection, Ed25519 generation, GitHub connection test, ssh-agent helpers.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QList>
#include <QObject>
#include <QProcessEnvironment>
#include <QString>

#include <functional>

namespace rl {

class ProcessRunner;
class Settings;

struct SshKeyInfo {
    QString privatePath;
    QString publicPath;
    QString type;             ///< ED25519, RSA, ECDSA, ...
    QString fingerprint;      ///< SHA256:...
    QString comment;
    QString publicKeyText;    ///< the single line stored in the .pub file
    bool hasPublic = false;
    bool encrypted = false;   ///< protected by a passphrase

    [[nodiscard]] QString fileName() const;
};

struct SshKeygenParams {
    QString privatePath;
    QString comment;
    QString passphrase;       ///< empty = no passphrase
};

struct SshTestResult {
    bool authenticated = false;
    bool started = true;
    QString username;         ///< GitHub login from "Hi <login>!"
    QString output;           ///< raw ssh output (for the console / error hints)
};

class SshManager : public QObject {
    Q_OBJECT
public:
    SshManager(ProcessRunner* runner, Settings* settings, QObject* parent = nullptr);

    [[nodiscard]] static QString sshDirectory();
    /// Pure function (reads files) — runs in a worker thread via detectKeys().
    [[nodiscard]] static QList<SshKeyInfo> scanKeysBlocking(const QString& sshDir);
    /// Computes "SHA256:..." for a public key line; empty when the line is malformed.
    [[nodiscard]] static QString fingerprintOf(const QString& publicKeyLine);
    /// "id_ed25519" when free, otherwise id_ed25519_github, id_ed25519_github_2, ...
    [[nodiscard]] static QString suggestKeyPath(const QString& sshDir);

    void detectKeys(QObject* context, std::function<void(QList<SshKeyInfo>)> callback);

    [[nodiscard]] QString activeKeyPath() const;
    void setActiveKeyPath(const QString& path);

    /// Value for GIT_SSH_COMMAND (host key auto-accept, optional identity file).
    [[nodiscard]] QString gitSshCommand() const;
    /// Environment overrides for git / ssh processes (GIT_SSH_COMMAND, askpass hints).
    [[nodiscard]] QProcessEnvironment environment() const;

    void generateKey(const SshKeygenParams& params, QObject* context,
                     std::function<void(bool ok, const QString& error)> callback);
    void testConnection(QObject* context, std::function<void(const SshTestResult&)> callback);
    void addToAgent(const QString& privatePath, QObject* context,
                    std::function<void(bool ok, const QString& error)> callback);
    void forgetKnownHost(const QString& host, QObject* context,
                         std::function<void(bool ok, const QString& error)> callback);

signals:
    void activeKeyChanged();

private:
    [[nodiscard]] QStringList identityArguments() const;

    ProcessRunner* m_runner;
    Settings* m_settings;
    QString m_askpass;
};

} // namespace rl
