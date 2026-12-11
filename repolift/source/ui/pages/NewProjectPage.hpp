/*
 * RepoLift — "New project" page (Quick Upload): folder -> new GitHub repository -> first push.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/GitHubApi.hpp"
#include "core/ProjectScanner.hpp"
#include "core/Templates.hpp"
#include "ui/pages/PageBase.hpp"

#include <QTimer>

#include <memory>
#include <optional>

class QCheckBox;
class QComboBox;
class QFrame;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPushButton;

namespace rl {

class DropZone;
class PillSwitch;
class StepList;
class Workflow;

class NewProjectPage : public PageBase {
    Q_OBJECT
public:
    explicit NewProjectPage(const AppContext& context, QWidget* parent = nullptr);

    /// Chooses the project folder (drop, browse dialog, or a request from another page).
    void setFolder(const QString& folder);
    void onActivated() override;
    void refresh() override;

protected:
    void retranslateUi() override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    /// Everything one upload run needs; shared by the asynchronous steps.
    struct UploadJob {
        QString folder;
        QString name;
        QString description;
        QString commitMessage;
        bool isPrivate = true;
        bool writeReadme = false;
        bool writeGitignore = false;
        ProjectKind kind = ProjectKind::General;
        LicenseKind license = LicenseKind::None;
        ProjectProfile profile;
        bool polish = true;
        QString identityName;
        QStringList extraIgnoreRules;
        QStringList lfsPaths;
        RepoInfo repo;
        QString branch = QStringLiteral("main");
        bool hadCommits = false;
    };
    using JobPtr = std::shared_ptr<UploadJob>;

    enum class Outcome { None, Success, Failed, Cancelled };

    void buildUi();
    void updateColumns();
    void chooseFolder();
    void analyzeFolder();
    void scanFiles(int token);
    void scheduleRescan();
    void applyProfile();
    void refreshSummary();
    void updateOptionTexts();
    void updateVisibilityHint();
    void updateNameState();
    void updateTokenWarning();
    void updateControls();
    void updateResultText();
    void restoreSettings();
    void saveSettings();
    [[nodiscard]] bool inputsValid() const;
    [[nodiscard]] QString validationMessage() const;
    [[nodiscard]] QString extraRulesText() const;
    [[nodiscard]] QString kindName(ProjectKind kind) const;
    [[nodiscard]] ProjectKind selectedKind() const;
    [[nodiscard]] LicenseKind selectedLicense() const;
    [[nodiscard]] bool readmeWanted() const;
    [[nodiscard]] bool gitignoreWanted() const;
    [[nodiscard]] QStringList stepTitles() const;

    // upload workflow
    void startUpload();
    void stepIdentity(Workflow* wf, const JobPtr& job);
    void stepToken(Workflow* wf, const JobPtr& job);
    void stepSsh(Workflow* wf, const JobPtr& job);
    void stepFiles(Workflow* wf, const JobPtr& job);
    void askPreflight(Workflow* wf, const JobPtr& job, const FileReport& report);
    void stepCreateRepository(Workflow* wf, const JobPtr& job);
    void stepWriteFiles(Workflow* wf, const JobPtr& job);
    void stepInit(Workflow* wf, const JobPtr& job);
    void stepLfs(Workflow* wf, const JobPtr& job);
    void stepStage(Workflow* wf, const JobPtr& job);
    void stepCommit(Workflow* wf, const JobPtr& job);
    void stepRemote(Workflow* wf, const JobPtr& job);
    void stepPush(Workflow* wf, const JobPtr& job);
    /// Reports a failed command / API call through the error translator and stops the workflow.
    void failStep(Workflow* wf, const JobPtr& job, const QString& operation, const QString& output);
    /// Stops the workflow after the step already told the user what is wrong (custom notice).
    void stopWorkflow(Workflow* wf, const QString& reason, bool cancelled);
    void onUploadFinished(bool ok, const JobPtr& job);

    // folder card
    QFrame* m_folderCard = nullptr;
    DropZone* m_drop = nullptr;
    QLabel* m_checkLabel = nullptr;
    QLabel* m_checkHint = nullptr;
    QFrame* m_tokenWarning = nullptr;
    QLabel* m_tokenWarningIcon = nullptr;
    QLabel* m_tokenWarningTitle = nullptr;
    QLabel* m_tokenWarningText = nullptr;
    QPushButton* m_openTokenSettings = nullptr;

    // headings
    QLabel* m_title = nullptr;
    QLabel* m_subtitle = nullptr;
    QLabel* m_folderHeading = nullptr;
    QLabel* m_repoHeading = nullptr;
    QLabel* m_optionsHeading = nullptr;
    QLabel* m_progressHeading = nullptr;

    // repository card
    QFrame* m_repoCard = nullptr;
    QLabel* m_nameLabel = nullptr;
    QLabel* m_descriptionLabel = nullptr;
    QLabel* m_visibilityLabel = nullptr;
    QLabel* m_visibilityHint = nullptr;
    QLabel* m_nameHint = nullptr;
    QLineEdit* m_name = nullptr;
    QLineEdit* m_description = nullptr;
    PillSwitch* m_visibility = nullptr;

    // options card
    QFrame* m_optionsCard = nullptr;
    QCheckBox* m_readme = nullptr;
    QCheckBox* m_gitignore = nullptr;
    QComboBox* m_kind = nullptr;
    QLabel* m_licenseLabel = nullptr;
    QComboBox* m_license = nullptr;
    QLabel* m_commitLabel = nullptr;
    QLineEdit* m_commitMessage = nullptr;

    // progress card
    QFrame* m_progressCard = nullptr;
    StepList* m_steps = nullptr;
    QLabel* m_result = nullptr;
    QPushButton* m_openRepo = nullptr;
    QPushButton* m_openLocal = nullptr;

    // bottom bar
    QLabel* m_startHint = nullptr;
    QPushButton* m_start = nullptr;

    QGridLayout* m_grid = nullptr;
    bool m_wide = true;
    bool m_placed = false;

    // state
    QString m_folder;
    ProjectProfile m_profile;
    FileReport m_report;
    bool m_scanning = false;
    bool m_scanned = false;
    QString m_scanError;
    int m_analysisToken = 0;
    bool m_nameEdited = false;
    bool m_kindTouched = false;
    bool m_wantReadme = true;
    bool m_wantGitignore = true;
    int m_wantLicense = 0;
    bool m_running = false;
    bool m_done = false;
    bool m_skipCurrent = false;
    bool m_userCancelled = false;
    Outcome m_outcome = Outcome::None;
    int m_failedStep = -1;
    QString m_outcomeRepo;
    QString m_lastRepoUrl;
    QString m_lastFolder;
    std::optional<RepoInfo> m_created;
    QString m_createdFolder;
    QTimer m_rescanTimer;
};

} // namespace rl
