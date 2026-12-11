/*
 * RepoLift — settings tab: GitHub personal access token (stored in KDE Wallet) and profile.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/AppContext.hpp"

#include <QWidget>

class QAction;
class QLabel;
class QLineEdit;
class QPushButton;

namespace rl {

class AvatarLabel;

class TokenTab : public QWidget {
    Q_OBJECT
public:
    TokenTab(const AppContext& context, QWidget* parent = nullptr);

    /// Re-reads the token store and the cached profile (called when the tab becomes visible).
    void refreshState();

protected:
    void changeEvent(QEvent* event) override;

private:
    void retranslateUi();
    void updateProfile();
    void verifyAndSave();
    void removeToken();
    void setBusy(bool busy);

    AppContext m_ctx;
    bool m_busy = false;
    QString m_avatarUrl;

    QLabel* m_intro = nullptr;
    QLabel* m_howTo = nullptr;
    QLabel* m_tokenLabel = nullptr;
    QLineEdit* m_token = nullptr;
    QAction* m_toggleVisible = nullptr;
    QPushButton* m_openClassic = nullptr;
    QPushButton* m_openFineGrained = nullptr;
    QPushButton* m_verify = nullptr;
    QPushButton* m_remove = nullptr;

    QLabel* m_profileTitle = nullptr;
    AvatarLabel* m_avatar = nullptr;
    QLabel* m_login = nullptr;
    QLabel* m_name = nullptr;
    QLabel* m_storageBadge = nullptr;
    QLabel* m_scopeBadge = nullptr;
    QLabel* m_scopeHint = nullptr;
    QPushButton* m_openProfile = nullptr;
};

} // namespace rl
