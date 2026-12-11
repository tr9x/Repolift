/*
 * RepoLift — settings tab: SSH keys (detect, generate Ed25519, copy, test connection).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/AppContext.hpp"
#include "core/SshManager.hpp"

#include <QList>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;

namespace rl {

class CopyButton;
class ElidedLabel;

class KeysTab : public QWidget {
    Q_OBJECT
public:
    KeysTab(const AppContext& context, QWidget* parent = nullptr);

    /// Scans ~/.ssh again.
    void reload();
    /// Runs `ssh -T git@github.com`; `explicitRequest` = the user asked for it (errors become notices).
    void testConnection(bool explicitRequest);

signals:
    void sshStatusChanged(bool authenticated, const QString& user);

protected:
    void changeEvent(QEvent* event) override;

private:
    void retranslateUi();
    void populate();
    void showSelected();
    [[nodiscard]] int selectedIndex() const;
    enum class Connection { Untested, Testing, Connected, Failed, NoSsh };
    void setConnection(Connection state, const QString& user = {});
    void applyConnection();
    void validateGenerateForm();

    void useSelected();
    void addToGitHub();
    void addToAgent();
    void generate();

    AppContext m_ctx;
    QList<SshKeyInfo> m_keys;
    QString m_selectedPath;
    Connection m_connection = Connection::Untested;
    QString m_connectionUser;
    bool m_testing = false;
    bool m_generating = false;

    // key list + details
    QLabel* m_listTitle = nullptr;
    QLabel* m_listHint = nullptr;
    QTreeWidget* m_tree = nullptr;
    QLabel* m_details = nullptr;
    QPlainTextEdit* m_publicKey = nullptr;
    CopyButton* m_copyKey = nullptr;
    QPushButton* m_useKey = nullptr;
    QPushButton* m_addToGitHub = nullptr;
    QPushButton* m_addToAgent = nullptr;
    QPushButton* m_openGitHubKeys = nullptr;
    QPushButton* m_refresh = nullptr;
    QPushButton* m_automatic = nullptr;

    // connection test
    QLabel* m_connTitle = nullptr;
    QLabel* m_connBadge = nullptr;
    QLabel* m_connDetail = nullptr;
    QPushButton* m_testButton = nullptr;

    // generator
    QLabel* m_genTitle = nullptr;
    QLabel* m_genHint = nullptr;
    QLabel* m_commentLabel = nullptr;
    QLabel* m_passLabel = nullptr;
    QLabel* m_pass2Label = nullptr;
    QLabel* m_fileLabel = nullptr;
    ElidedLabel* m_fileValue = nullptr;
    QLabel* m_genError = nullptr;
    QLineEdit* m_comment = nullptr;
    QLineEdit* m_pass = nullptr;
    QLineEdit* m_pass2 = nullptr;
    QPushButton* m_generate = nullptr;
};

} // namespace rl
