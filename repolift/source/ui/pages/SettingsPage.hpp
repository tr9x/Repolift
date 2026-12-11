/*
 * RepoLift — "Keys and Settings" page: tabs for SSH keys, token, identity, language and About / Support.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "ui/pages/PageBase.hpp"

class QLabel;
class QTabWidget;

namespace rl {

class IdentityTab;
class KeysTab;
class TokenTab;

class SettingsPage : public PageBase {
    Q_OBJECT
public:
    explicit SettingsPage(const AppContext& context, QWidget* parent = nullptr);

    void selectTab(SettingsTab tab);
    void onActivated() override;
    void refresh() override;

    /// Used by the main window to fill the SSH status badge.
    void testSshConnection();

signals:
    void sshStatusChanged(bool authenticated, const QString& user);

protected:
    void retranslateUi() override;

private:
    QLabel* m_title = nullptr;
    QLabel* m_subtitle = nullptr;
    QTabWidget* m_tabs = nullptr;
    KeysTab* m_keys = nullptr;
    TokenTab* m_token = nullptr;
    IdentityTab* m_identity = nullptr;
};

} // namespace rl
