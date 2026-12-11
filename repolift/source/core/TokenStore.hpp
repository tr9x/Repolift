/*
 * RepoLift — GitHub token storage in the system wallet (KWallet / Secret Service) via qtkeychain.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QObject>
#include <QString>

namespace rl {

/// Keeps the GitHub personal access token. The token is persisted only in the wallet; if the
/// wallet is unavailable it is kept in memory for the current session and never written to disk.
class TokenStore : public QObject {
    Q_OBJECT
public:
    enum class Operation { Load, Save, Remove };
    Q_ENUM(Operation)

    explicit TokenStore(QObject* parent = nullptr);

    [[nodiscard]] QString token() const { return m_token; }
    [[nodiscard]] bool hasToken() const { return !m_token.isEmpty(); }
    /// True when the current token is stored in the wallet (false: session-only).
    [[nodiscard]] bool isPersistent() const { return m_persistent; }

    void load();
    void save(const QString& token);
    void remove();

signals:
    void tokenChanged();
    void operationFinished(rl::TokenStore::Operation operation, bool ok, const QString& error);

private:
    QString m_token;
    bool m_persistent = false;
};

} // namespace rl
