/*
 * RepoLift — "My repositories" page: GitHub repository list, 1-click clone, visibility and releases.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/GitHubApi.hpp"
#include "ui/pages/PageBase.hpp"
#include "ui/pages/RepoModel.hpp"

#include <QElapsedTimer>

class QComboBox;
class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QTableView;

namespace rl {

class CopyButton;
class ElidedLabel;

class RepositoriesPage : public PageBase {
    Q_OBJECT
public:
    explicit RepositoriesPage(const AppContext& context, QWidget* parent = nullptr);

    void onActivated() override;
    void refresh() override;

protected:
    void retranslateUi() override;
    void changeEvent(QEvent* event) override;

private:
    enum class View { NoToken = 0, List, Error };

    void buildUi();
    QWidget* buildNoTokenView();
    QWidget* buildListView();
    QWidget* buildErrorView();
    QWidget* buildDetailPanel();
    void showView(View view);
    void reload();
    void onTokenChanged();
    void updateListState();
    void updateStatusText();
    void updateErrorTexts();
    void updateDetails();
    void updateCloneState();
    void updateIcons();
    void cloneSelected();
    void changeCloneFolder();
    void toggleVisibility();
    void publishRelease();
    void openOnGitHub();
    [[nodiscard]] const RepoInfo* currentRepo() const;
    [[nodiscard]] QString cloneTarget(const RepoInfo& repo) const;

    QStackedWidget* m_stack = nullptr;
    QLabel* m_title = nullptr;
    QLabel* m_subtitle = nullptr;

    // view: no token
    QLabel* m_noTokenIcon = nullptr;
    QLabel* m_noTokenTitle = nullptr;
    QLabel* m_noTokenText = nullptr;
    QPushButton* m_noTokenButton = nullptr;

    // view: error
    QLabel* m_errorIcon = nullptr;
    QLabel* m_errorTitle = nullptr;
    QLabel* m_errorText = nullptr;
    QPushButton* m_retry = nullptr;
    QPushButton* m_errorToken = nullptr;

    // view: list
    QLineEdit* m_search = nullptr;
    QComboBox* m_filter = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_refresh = nullptr;
    QSplitter* m_split = nullptr;
    QStackedWidget* m_listStack = nullptr;
    QTableView* m_table = nullptr;
    QLabel* m_listMessage = nullptr;

    // detail panel
    QStackedWidget* m_detailStack = nullptr;
    QLabel* m_detailPlaceholder = nullptr;
    ElidedLabel* m_repoName = nullptr;
    QLabel* m_visBadge = nullptr;
    QLabel* m_forkBadge = nullptr;
    QLabel* m_archivedBadge = nullptr;
    QLabel* m_description = nullptr;
    QLabel* m_languageKey = nullptr;
    QLabel* m_languageValue = nullptr;
    QLabel* m_updatedKey = nullptr;
    QLabel* m_updatedValue = nullptr;
    QLabel* m_branchKey = nullptr;
    QLabel* m_branchValue = nullptr;
    QLabel* m_sshKey = nullptr;
    ElidedLabel* m_sshValue = nullptr;
    CopyButton* m_copySsh = nullptr;
    QLabel* m_cloneHeading = nullptr;
    ElidedLabel* m_cloneTargetLabel = nullptr;
    QPushButton* m_changeFolder = nullptr;
    QPushButton* m_clone = nullptr;
    QLabel* m_manageHeading = nullptr;
    QPushButton* m_openWeb = nullptr;
    QPushButton* m_release = nullptr;
    QPushButton* m_visibility = nullptr;
    QLabel* m_manageHint = nullptr;

    RepoModel m_model;
    RepoFilterProxy m_proxy;

    QString m_cloneParent;
    qint64 m_selectedId = 0;
    int m_loadToken = 0;
    bool m_loading = false;
    bool m_loadedOnce = false;
    bool m_stale = true;
    bool m_refreshFailed = false;
    bool m_busy = false;
    int m_errorStatus = 0;
    QString m_errorSummary;
    QElapsedTimer m_lastLoad;
};

} // namespace rl
