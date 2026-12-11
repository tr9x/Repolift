/*
 * RepoLift — settings tab: git identity (user.name / user.email).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/AppContext.hpp"

#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;

namespace rl {

class IdentityTab : public QWidget {
    Q_OBJECT
public:
    IdentityTab(const AppContext& context, QWidget* parent = nullptr);

    /// Reads the global git configuration (unless the user is in the middle of editing).
    void reload();

protected:
    void changeEvent(QEvent* event) override;

private:
    void retranslateUi();
    void validate();
    void useGitHubData();
    void save();

    AppContext m_ctx;
    bool m_dirty = false;
    bool m_saving = false;

    QLabel* m_intro = nullptr;
    QLabel* m_nameLabel = nullptr;
    QLabel* m_emailLabel = nullptr;
    QLabel* m_emailHint = nullptr;
    QLabel* m_state = nullptr;
    QLineEdit* m_name = nullptr;
    QLineEdit* m_email = nullptr;
    QPushButton* m_fromGitHub = nullptr;
    QPushButton* m_save = nullptr;
};

} // namespace rl
