/*
 * RepoLift — "New project" page implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/pages/NewProjectPage.hpp"

#include "core/ActivityLog.hpp"
#include "core/Async.hpp"
#include "core/FixExecutor.hpp"
#include "core/GitService.hpp"
#include "core/IconProvider.hpp"
#include "core/LanguageManager.hpp"
#include "core/Settings.hpp"
#include "core/SshManager.hpp"
#include "core/TokenStore.hpp"
#include "core/Workflow.hpp"
#include "ui/UiHelpers.hpp"
#include "ui/dialogs/PreflightDialog.hpp"
#include "ui/widgets/DropZone.hpp"
#include "ui/widgets/PillSwitch.hpp"
#include "ui/widgets/StepList.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScrollArea>
#include <QShortcut>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <array>

namespace rl {

namespace {

constexpr int kNameMaxLength = 100;
constexpr int kDescriptionMaxLength = 350;
constexpr int kWideBreakpoint = 940;
constexpr int kStepCount = 12;

/// GitHub accepts letters, digits, '-', '_' and '.'; ".git" suffixes and "." / ".." are reserved.
bool isValidRepositoryName(const QString& name)
{
    if (name.isEmpty() || name.size() > kNameMaxLength || name == QLatin1String(".") || name == QLatin1String("..")) {
        return false;
    }
    if (name.endsWith(QLatin1String(".git"), Qt::CaseInsensitive)) {
        return false;
    }
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9._-]+$"));
    return pattern.match(name).hasMatch();
}

/// "Zażółć gęślą" -> "Zazolc gesla": accents are removed so a Polish folder name becomes a valid repo name.
QString stripDiacritics(const QString& text)
{
    QString out;
    const QString decomposed = text.normalized(QString::NormalizationForm_KD);
    out.reserve(decomposed.size());
    for (const QChar ch : decomposed) {
        if (ch.category() == QChar::Mark_NonSpacing) {
            continue;
        }
        switch (ch.unicode()) {
        case 0x0141: out += QLatin1Char('L'); break;   // Ł
        case 0x0142: out += QLatin1Char('l'); break;   // ł
        case 0x00D8: out += QLatin1Char('O'); break;   // Ø
        case 0x00F8: out += QLatin1Char('o'); break;   // ø
        case 0x0110: out += QLatin1Char('D'); break;   // Đ
        case 0x0111: out += QLatin1Char('d'); break;   // đ
        default: out += ch; break;
        }
    }
    return out;
}

QString sanitizeRepositoryName(const QString& folderName)
{
    QString name = stripDiacritics(folderName);
    static const QRegularExpression invalid(QStringLiteral("[^A-Za-z0-9._-]+"));
    static const QRegularExpression repeated(QStringLiteral("-{2,}"));
    name.replace(invalid, QStringLiteral("-"));
    name.replace(repeated, QStringLiteral("-"));
    while (name.startsWith(QLatin1Char('-'))) {
        name.remove(0, 1);
    }
    while (name.endsWith(QLatin1Char('-')) || name.endsWith(QLatin1Char('.'))) {
        name.chop(1);
    }
    if (name.endsWith(QLatin1String(".git"), Qt::CaseInsensitive)) {
        name.chop(4);
    }
    if (name.size() > kNameMaxLength) {
        name.truncate(kNameMaxLength);
    }
    if (name.isEmpty() || name == QLatin1String(".") || name == QLatin1String("..")) {
        name = QStringLiteral("my-project");
    }
    return name;
}

/// Input of the worker that writes README / LICENSE / .gitignore.
struct WriteSpec {
    QString folder;
    QString name;
    QString description;
    QString holder;
    ProjectKind kind = ProjectKind::General;
    LicenseKind license = LicenseKind::None;
    bool polish = true;
    bool writeReadme = false;
    bool writeGitignore = false;
    bool hasLicense = false;
    QStringList extraRules;
};

struct WriteResult {
    bool ok = true;
    QString failedFile;
    QString detail;
    QStringList written;
};

bool saveTextFile(const QString& path, const QString& text, WriteResult* result)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        result->ok = false;
        result->failedFile = QFileInfo(path).fileName();
        result->detail = file.errorString();
        return false;
    }
    file.write(text.toUtf8());
    if (!file.commit()) {
        result->ok = false;
        result->failedFile = QFileInfo(path).fileName();
        result->detail = file.errorString();
        return false;
    }
    result->written << QFileInfo(path).fileName();
    return true;
}

/// Blocking: call from a worker thread. Never overwrites an existing README or LICENSE; an existing
/// .gitignore only receives the extra exclusion rules chosen in the pre-flight dialog.
WriteResult writeProjectFiles(const WriteSpec& spec)
{
    WriteResult result;
    const QDir dir(spec.folder);

    const QString ignorePath = dir.filePath(QStringLiteral(".gitignore"));
    const bool ignoreExists = QFileInfo::exists(ignorePath);
    QString ignoreText;
    bool writeIgnore = false;
    if (spec.writeGitignore && !ignoreExists) {
        ignoreText = templates::gitignore(spec.kind);
        writeIgnore = true;
    }
    if (!spec.extraRules.isEmpty()) {
        if (ignoreExists) {
            QFile existing(ignorePath);
            if (!existing.open(QIODevice::ReadOnly)) {
                result.ok = false;
                result.failedFile = QStringLiteral(".gitignore");
                result.detail = existing.errorString();
                return result;
            }
            ignoreText = QString::fromUtf8(existing.readAll());
        }
        ignoreText = templates::appendIgnoreRules(ignoreText, spec.extraRules);
        writeIgnore = true;
    }
    if (writeIgnore && !saveTextFile(ignorePath, ignoreText, &result)) {
        return result;
    }

    const QString readmePath = dir.filePath(QStringLiteral("README.md"));
    if (spec.writeReadme && !QFileInfo::exists(readmePath)) {
        const QString text = templates::readme(spec.name, spec.description, spec.license, spec.polish);
        if (!saveTextFile(readmePath, text, &result)) {
            return result;
        }
    }

    const QString licensePath = dir.filePath(QStringLiteral("LICENSE"));
    if (spec.license != LicenseKind::None && !spec.hasLicense && !QFileInfo::exists(licensePath)) {
        const QString text = templates::license(spec.license, QDate::currentDate().year(), spec.holder);
        if (!saveTextFile(licensePath, text, &result)) {
            return result;
        }
    }
    return result;
}

} // namespace

NewProjectPage::NewProjectPage(const AppContext& context, QWidget* parent)
    : PageBase(context, parent)
{
    setAcceptDrops(true);
    m_rescanTimer.setSingleShot(true);
    m_rescanTimer.setInterval(280);
    connect(&m_rescanTimer, &QTimer::timeout, this, &NewProjectPage::analyzeFolder);

    buildUi();
    restoreSettings();

    connect(m_drop, &DropZone::folderDropped, this, &NewProjectPage::setFolder);
    connect(m_drop, &DropZone::browseRequested, this, &NewProjectPage::chooseFolder);
    connect(m_drop, &DropZone::dropRejected, this, [this](const QString& reason) {
        m_ctx.notifier->notify(Severity::Warning, tr("This item cannot be used"), reason);
    });

    connect(m_name, &QLineEdit::textEdited, this, [this] { m_nameEdited = true; });
    connect(m_name, &QLineEdit::textChanged, this, [this] {
        m_done = false;
        updateNameState();
        updateControls();
    });
    connect(m_description, &QLineEdit::textEdited, this, [this] {
        m_done = false;
        updateControls();
    });
    connect(m_visibility, &PillSwitch::toggled, this, [this] {
        updateVisibilityHint();
        saveSettings();
    });
    connect(m_readme, &QCheckBox::clicked, this, [this](bool checked) {
        m_wantReadme = checked;
        saveSettings();
        updateControls();
    });
    connect(m_gitignore, &QCheckBox::clicked, this, [this](bool checked) {
        m_wantGitignore = checked;
        m_kind->setEnabled(gitignoreWanted());
        saveSettings();
        scheduleRescan();
    });
    connect(m_kind, &QComboBox::activated, this, [this] {
        m_kindTouched = true;
        scheduleRescan();
    });
    connect(m_license, &QComboBox::activated, this, [this](int index) {
        m_wantLicense = index;
        saveSettings();
    });
    connect(m_commitMessage, &QLineEdit::editingFinished, this, [this] { saveSettings(); });

    connect(m_openTokenSettings, &QPushButton::clicked, this,
            [this] { m_ctx.notifier->openSettings(SettingsTab::Token); });
    connect(m_start, &QPushButton::clicked, this, &NewProjectPage::startUpload);
    connect(m_openRepo, &QPushButton::clicked, this, [this] {
        if (!m_lastRepoUrl.isEmpty()) {
            ui::openInBrowser(m_lastRepoUrl);
        }
    });
    connect(m_openLocal, &QPushButton::clicked, this, [this] { m_ctx.notifier->openLocalProject(m_lastFolder); });
    connect(m_ctx.tokens, &TokenStore::tokenChanged, this,
            [this] { QTimer::singleShot(0, this, &NewProjectPage::updateTokenWarning); });
    connect(m_ctx.github, &GitHubApi::profileChanged, this, [this] { updateTokenWarning(); });

    auto* browse = new QShortcut(QKeySequence::Open, this);
    connect(browse, &QShortcut::activated, this, &NewProjectPage::chooseFolder);
    for (const QKeySequence& key : {QKeySequence(Qt::CTRL | Qt::Key_Return), QKeySequence(Qt::CTRL | Qt::Key_Enter)}) {
        auto* shortcut = new QShortcut(key, this);
        connect(shortcut, &QShortcut::activated, this, [this] {
            if (m_start->isEnabled()) {
                startUpload();
            }
        });
    }

    updateOptionTexts();
    retranslateUi();

    // Offer the folder of the last session, unless it was already uploaded (it has a .git folder now).
    const QString saved = m_ctx.settings->get<QString>(keys::kNewProjectFolder, QString());
    if (!saved.isEmpty() && QFileInfo(saved).isDir() && !QFileInfo::exists(saved + QStringLiteral("/.git"))) {
        setFolder(saved);
    }
}

void NewProjectPage::buildUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(26, 22, 22, 14);
    root->setSpacing(4);

    m_title = ui::makeLabel({}, "title", this);
    m_subtitle = ui::makeWrappedLabel({}, "subtle", this);
    root->addWidget(m_title);
    root->addWidget(m_subtitle);
    root->addSpacing(8);

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("PageScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* holder = new QWidget(scroll);
    holder->setObjectName(QStringLiteral("PageRoot"));
    m_grid = new QGridLayout(holder);
    m_grid->setContentsMargins(0, 0, 14, 8);
    m_grid->setHorizontalSpacing(16);
    m_grid->setVerticalSpacing(16);
    m_grid->setColumnStretch(0, 1);
    m_grid->setColumnStretch(1, 1);
    m_grid->setRowStretch(5, 1);
    scroll->setWidget(holder);
    root->addWidget(scroll, 1);

    // --- missing token warning --------------------------------------------------------------------
    m_tokenWarning = new QFrame(holder);
    m_tokenWarning->setObjectName(QStringLiteral("InlineNotice"));
    m_tokenWarning->setProperty("severity", QStringLiteral("warning"));
    auto* warningLayout = new QHBoxLayout(m_tokenWarning);
    warningLayout->setContentsMargins(16, 12, 16, 12);
    warningLayout->setSpacing(12);
    m_tokenWarningIcon = new QLabel(m_tokenWarning);
    m_tokenWarningIcon->setFixedSize(26, 26);
    warningLayout->addWidget(m_tokenWarningIcon, 0, Qt::AlignTop);
    auto* warningText = new QVBoxLayout();
    warningText->setSpacing(2);
    m_tokenWarningTitle = ui::makeLabel({}, "heading", m_tokenWarning);
    m_tokenWarningText = ui::makeWrappedLabel({}, nullptr, m_tokenWarning);
    warningText->addWidget(m_tokenWarningTitle);
    warningText->addWidget(m_tokenWarningText);
    warningLayout->addLayout(warningText, 1);
    m_openTokenSettings = new QPushButton(m_tokenWarning);
    warningLayout->addWidget(m_openTokenSettings, 0, Qt::AlignVCenter);

    // --- folder card ------------------------------------------------------------------------------------
    m_folderCard = ui::makeCard(holder);
    auto* folderLayout = new QVBoxLayout(m_folderCard);
    folderLayout->setContentsMargins(20, 16, 20, 16);
    folderLayout->setSpacing(10);
    m_folderHeading = ui::makeLabel({}, "heading", m_folderCard);
    m_drop = new DropZone(m_folderCard);
    auto* checkRow = new QHBoxLayout();
    m_checkLabel = ui::makeBadge({}, "neutral", m_folderCard);
    checkRow->addWidget(m_checkLabel);
    checkRow->addStretch(1);
    m_checkHint = ui::makeWrappedLabel({}, "hint", m_folderCard);
    folderLayout->addWidget(m_folderHeading);
    folderLayout->addWidget(m_drop);
    folderLayout->addLayout(checkRow);
    folderLayout->addWidget(m_checkHint);

    // --- repository card ------------------------------------------------------------------------------
    m_repoCard = ui::makeCard(holder);
    auto* repoLayout = new QGridLayout(m_repoCard);
    repoLayout->setContentsMargins(20, 16, 20, 16);
    repoLayout->setHorizontalSpacing(14);
    repoLayout->setVerticalSpacing(8);
    m_repoHeading = ui::makeLabel({}, "heading", m_repoCard);
    m_nameLabel = new QLabel(m_repoCard);
    m_name = new QLineEdit(m_repoCard);
    m_name->setMaxLength(kNameMaxLength);
    m_name->setClearButtonEnabled(true);
    m_nameHint = ui::makeWrappedLabel({}, "hint", m_repoCard);
    m_descriptionLabel = new QLabel(m_repoCard);
    m_description = new QLineEdit(m_repoCard);
    m_description->setMaxLength(kDescriptionMaxLength);
    m_description->setClearButtonEnabled(true);
    m_visibilityLabel = new QLabel(m_repoCard);
    m_visibility = new PillSwitch(m_repoCard);
    m_visibilityHint = ui::makeWrappedLabel({}, "hint", m_repoCard);
    auto* visibilityRow = new QHBoxLayout();
    visibilityRow->addWidget(m_visibility);
    visibilityRow->addStretch(1);
    repoLayout->addWidget(m_repoHeading, 0, 0, 1, 2);
    repoLayout->addWidget(m_nameLabel, 1, 0);
    repoLayout->addWidget(m_name, 1, 1);
    repoLayout->addWidget(m_nameHint, 2, 1);
    repoLayout->addWidget(m_descriptionLabel, 3, 0);
    repoLayout->addWidget(m_description, 3, 1);
    repoLayout->addWidget(m_visibilityLabel, 4, 0);
    repoLayout->addLayout(visibilityRow, 4, 1);
    repoLayout->addWidget(m_visibilityHint, 5, 1);
    repoLayout->setColumnStretch(1, 1);
    repoLayout->setRowStretch(6, 1);

    // --- options card -----------------------------------------------------------------------------------
    m_optionsCard = ui::makeCard(holder);
    auto* optionsLayout = new QGridLayout(m_optionsCard);
    optionsLayout->setContentsMargins(20, 16, 20, 16);
    optionsLayout->setHorizontalSpacing(14);
    optionsLayout->setVerticalSpacing(10);
    m_optionsHeading = ui::makeLabel({}, "heading", m_optionsCard);
    m_readme = new QCheckBox(m_optionsCard);
    m_gitignore = new QCheckBox(m_optionsCard);
    m_kind = new QComboBox(m_optionsCard);
    for (const ProjectKind kind : {ProjectKind::General, ProjectKind::Cpp, ProjectKind::Rust, ProjectKind::Python,
                                   ProjectKind::Linux}) {
        m_kind->addItem(QString(), static_cast<int>(kind));
    }
    m_licenseLabel = new QLabel(m_optionsCard);
    m_license = new QComboBox(m_optionsCard);
    for (const LicenseKind kind : {LicenseKind::None, LicenseKind::Mit, LicenseKind::Gpl3, LicenseKind::Apache2}) {
        m_license->addItem(QString(), static_cast<int>(kind));
    }
    m_commitLabel = new QLabel(m_optionsCard);
    m_commitMessage = new QLineEdit(m_optionsCard);
    m_commitMessage->setClearButtonEnabled(true);
    optionsLayout->addWidget(m_optionsHeading, 0, 0, 1, 2);
    optionsLayout->addWidget(m_readme, 1, 0, 1, 2);
    optionsLayout->addWidget(m_gitignore, 2, 0);
    optionsLayout->addWidget(m_kind, 2, 1);
    optionsLayout->addWidget(m_licenseLabel, 3, 0);
    optionsLayout->addWidget(m_license, 3, 1);
    optionsLayout->addWidget(m_commitLabel, 4, 0);
    optionsLayout->addWidget(m_commitMessage, 4, 1);
    optionsLayout->setColumnStretch(1, 1);
    optionsLayout->setRowStretch(5, 1);

    // --- progress card -----------------------------------------------------------------------------------
    m_progressCard = ui::makeCard(holder);
    auto* progressLayout = new QVBoxLayout(m_progressCard);
    progressLayout->setContentsMargins(20, 16, 20, 16);
    progressLayout->setSpacing(10);
    m_progressHeading = ui::makeLabel({}, "heading", m_progressCard);
    m_steps = new StepList(m_progressCard);
    m_result = ui::makeWrappedLabel({}, nullptr, m_progressCard);
    m_result->hide();
    auto* resultButtons = new QHBoxLayout();
    m_openRepo = new QPushButton(m_progressCard);
    m_openRepo->setIcon(icons::get(QStringLiteral("internet-web-browser")));
    m_openLocal = new QPushButton(m_progressCard);
    m_openLocal->setIcon(icons::get(QStringLiteral("vcs-commit")));
    m_openRepo->hide();
    m_openLocal->hide();
    resultButtons->addWidget(m_openRepo);
    resultButtons->addWidget(m_openLocal);
    resultButtons->addStretch(1);
    progressLayout->addWidget(m_progressHeading);
    progressLayout->addWidget(m_steps);
    progressLayout->addWidget(m_result);
    progressLayout->addLayout(resultButtons);
    m_progressCard->hide();

    m_grid->addWidget(m_tokenWarning, 0, 0, 1, 2);
    m_grid->addWidget(m_folderCard, 1, 0, 1, 2);
    updateColumns();

    // --- bottom bar (always visible) ---------------------------------------------------------------------
    auto* bar = new QHBoxLayout();
    bar->setContentsMargins(0, 8, 14, 0);
    bar->setSpacing(16);
    m_startHint = ui::makeWrappedLabel({}, "hint", this);
    m_start = new QPushButton(this);
    ui::setRole(m_start, "primary");
    m_start->setIcon(icons::get(QStringLiteral("go-up"), icons::Tint::OnAccent));
    bar->addWidget(m_startHint, 1);
    bar->addWidget(m_start, 0, Qt::AlignRight);
    root->addLayout(bar);
}

void NewProjectPage::updateColumns()
{
    const bool wide = width() >= kWideBreakpoint;
    if (m_placed && wide == m_wide) {
        return;
    }
    m_placed = true;
    m_wide = wide;
    m_grid->removeWidget(m_repoCard);
    m_grid->removeWidget(m_optionsCard);
    m_grid->removeWidget(m_progressCard);
    if (wide) {
        m_grid->addWidget(m_repoCard, 2, 0);
        m_grid->addWidget(m_optionsCard, 2, 1);
        m_grid->addWidget(m_progressCard, 3, 0, 1, 2);
    } else {
        m_grid->addWidget(m_repoCard, 2, 0, 1, 2);
        m_grid->addWidget(m_optionsCard, 3, 0, 1, 2);
        m_grid->addWidget(m_progressCard, 4, 0, 1, 2);
    }
}

void NewProjectPage::resizeEvent(QResizeEvent* event)
{
    PageBase::resizeEvent(event);
    updateColumns();
}

void NewProjectPage::changeEvent(QEvent* event)
{
    PageBase::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        updateTokenWarning();
    }
}

void NewProjectPage::onActivated()
{
    updateTokenWarning();
    updateControls();
}

void NewProjectPage::refresh()
{
    if (!m_running && !m_folder.isEmpty()) {
        analyzeFolder();
    }
    updateTokenWarning();
}

// --- persistence -----------------------------------------------------------------------------------------

void NewProjectPage::restoreSettings()
{
    m_visibility->setChecked(m_ctx.settings->get<bool>(keys::kNewProjectPrivate, true), false);
    m_wantReadme = m_ctx.settings->get<bool>(keys::kNewProjectReadme, true);
    m_wantGitignore = m_ctx.settings->get<bool>(keys::kNewProjectGitignore, true);
    m_wantLicense = std::clamp(m_ctx.settings->get<int>(keys::kNewProjectLicense, 0), 0, m_license->count() - 1);
    m_commitMessage->setText(m_ctx.settings->get<QString>(keys::kNewProjectCommitMessage, QString()));
}

void NewProjectPage::saveSettings()
{
    m_ctx.settings->set(keys::kNewProjectPrivate, m_visibility->isChecked());
    m_ctx.settings->set(keys::kNewProjectReadme, m_wantReadme);
    m_ctx.settings->set(keys::kNewProjectGitignore, m_wantGitignore);
    m_ctx.settings->set(keys::kNewProjectLicense, m_wantLicense);
    const QString commit = m_commitMessage->text().trimmed();
    if (commit.isEmpty()) {
        m_ctx.settings->remove(keys::kNewProjectCommitMessage);
    } else {
        m_ctx.settings->set(keys::kNewProjectCommitMessage, commit);
    }
    if (!m_folder.isEmpty() && !m_done) {
        m_ctx.settings->set(keys::kNewProjectFolder, m_folder);
    }
}

// --- folder selection and analysis ---------------------------------------------------------------------------

void NewProjectPage::chooseFolder()
{
    if (m_running) {
        return;
    }
    const QString start = m_folder.isEmpty() ? QDir::homePath() : QFileInfo(m_folder).absolutePath();
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose the project folder"), start,
                                                          QFileDialog::ShowDirsOnly);
    if (!dir.isEmpty()) {
        setFolder(dir);
    }
}

void NewProjectPage::setFolder(const QString& folder)
{
    if (m_running) {
        m_ctx.notifier->status(tr("Wait until the current upload is finished."));
        return;
    }
    const QFileInfo info(folder);
    if (!info.exists() || !info.isDir()) {
        m_ctx.notifier->notify(Severity::Warning, tr("This is not a folder"),
                               tr("Choose the folder that contains your project."));
        return;
    }
    const QString path = QDir::cleanPath(info.absoluteFilePath());
    if (path == QDir::rootPath() || path == QDir::cleanPath(QDir::homePath())) {
        m_ctx.notifier->notify(Severity::Warning, tr("This folder is too broad"),
                               tr("Choose the folder of one project – not your whole home folder or the system root."));
        return;
    }
    if (!info.isReadable()) {
        m_ctx.notifier->notify(Severity::Warning, tr("The folder cannot be read"),
                               tr("You have no permission to read \"%1\".").arg(path));
        return;
    }

    if (path != m_folder) {
        m_folder = path;
        m_profile = ProjectProfile{};
        m_report = FileReport{};
        m_created.reset();
        m_createdFolder.clear();
        m_done = false;
        m_outcome = Outcome::None;
        m_failedStep = -1;
        m_progressCard->hide();
        m_nameEdited = false;
        m_kindTouched = false;
        m_name->setText(sanitizeRepositoryName(QFileInfo(path).fileName()));
        updateOptionTexts();
    }
    saveSettings();
    analyzeFolder();
}

void NewProjectPage::analyzeFolder()
{
    if (m_folder.isEmpty() || m_running) {
        return;
    }
    const int token = ++m_analysisToken;
    m_scanning = true;
    m_scanned = false;
    m_scanError.clear();
    refreshSummary();

    runAsync(this, [folder = m_folder] { return scanner::detectProject(folder); },
             [this, token](ProjectProfile profile) {
                 if (token != m_analysisToken) {
                     return;
                 }
                 m_profile = std::move(profile);
                 applyProfile();
                 scanFiles(token);
             });
}

void NewProjectPage::applyProfile()
{
    if (!m_kindTouched) {
        const int index = m_kind->findData(static_cast<int>(m_profile.kind));
        if (index >= 0) {
            m_kind->setCurrentIndex(index);
        }
    }
    updateOptionTexts();
}

void NewProjectPage::scanFiles(int token)
{
    m_ctx.git->listCandidateFiles(
        m_folder, extraRulesText(), false, this, [this, token, folder = m_folder](const CandidateFiles& files) {
            if (token != m_analysisToken) {
                return;
            }
            if (!files.ok) {
                m_scanning = false;
                m_scanned = true;
                m_scanError = files.error;
                m_report = FileReport{};
                refreshSummary();
                FixContext context;
                context.repoPath = folder;
                m_ctx.fixes->report(tr("Analyzing the folder"), files.error, context);
                return;
            }
            runAsync(this, [folder, paths = files.paths] { return scanner::analyzeFiles(folder, paths); },
                     [this, token](FileReport report) {
                         if (token != m_analysisToken) {
                             return;
                         }
                         m_report = std::move(report);
                         m_scanning = false;
                         m_scanned = true;
                         m_scanError.clear();
                         refreshSummary();
                     });
        });
}

void NewProjectPage::scheduleRescan()
{
    if (m_folder.isEmpty()) {
        return;
    }
    m_scanning = true;
    m_scanned = false;
    refreshSummary();
    m_rescanTimer.start();
}

void NewProjectPage::refreshSummary()
{
    if (m_folder.isEmpty()) {
        m_drop->setFolder(QString());
        m_drop->setToolTip(QString());
        m_checkLabel->hide();
        m_checkHint->hide();
        updateControls();
        return;
    }

    QString details;
    if (m_scanning || !m_scanned) {
        details = tr("Analyzing the folder…");
    } else if (!m_scanError.isEmpty()) {
        details = tr("The files could not be listed");
    } else {
        details = tr("%1 · Files to send: %2 · %3")
                      .arg(kindName(m_profile.kind))
                      .arg(m_report.fileCount)
                      .arg(ui::humanSize(m_report.totalBytes));
    }
    m_drop->setFolder(m_folder, details);
    m_drop->setToolTip(m_profile.evidence.isEmpty() ? QString()
                                                    : tr("Project type detected from: %1")
                                                          .arg(m_profile.evidence.join(QStringLiteral(", "))));

    m_checkLabel->show();
    if (m_scanning || !m_scanned) {
        ui::setBadge(m_checkLabel, tr("Checking files…"), "neutral");
        m_checkHint->hide();
    } else if (!m_scanError.isEmpty()) {
        ui::setBadge(m_checkLabel, tr("Cannot read the folder"), "danger");
        m_checkHint->setText(m_scanError.section(QLatin1Char('\n'), 0, 0));
        m_checkHint->show();
    } else {
        int large = 0;
        int tooLarge = 0;
        int sensitive = 0;
        for (const FileIssue& issue : m_report.issues) {
            switch (issue.type) {
            case IssueType::Large: ++large; break;
            case IssueType::TooLarge: ++tooLarge; break;
            case IssueType::Sensitive: ++sensitive; break;
            }
        }
        if (m_report.issues.isEmpty()) {
            ui::setBadge(m_checkLabel, tr("No problems found"), "success");
            m_checkHint->hide();
        } else {
            QStringList parts;
            if (tooLarge > 0) {
                parts << tr("Over 100 MB: %1").arg(tooLarge);
            }
            if (large > 0) {
                parts << tr("Large files: %1").arg(large);
            }
            if (sensitive > 0) {
                parts << tr("Sensitive files: %1").arg(sensitive);
            }
            ui::setBadge(m_checkLabel, parts.join(QStringLiteral(" · ")), tooLarge > 0 ? "danger" : "warning");
            m_checkHint->setText(tr("Before anything is sent you will see these files and decide: leave them out, "
                                    "send them anyway, or (for big files) use Git LFS."));
            m_checkHint->show();
        }
    }
    updateControls();
}

// --- option texts and validation -------------------------------------------------------------------------------

QString NewProjectPage::kindName(ProjectKind kind) const
{
    switch (kind) {
    case ProjectKind::Cpp: return tr("C++");
    case ProjectKind::Rust: return tr("Rust");
    case ProjectKind::Python: return tr("Python");
    case ProjectKind::Linux: return tr("Linux (scripts, packaging)");
    case ProjectKind::General: break;
    }
    return tr("General");
}

ProjectKind NewProjectPage::selectedKind() const
{
    return static_cast<ProjectKind>(m_kind->currentData().toInt());
}

LicenseKind NewProjectPage::selectedLicense() const
{
    return m_profile.hasLicense ? LicenseKind::None : static_cast<LicenseKind>(m_wantLicense);
}

bool NewProjectPage::readmeWanted() const
{
    return m_wantReadme && !m_profile.hasReadme;
}

bool NewProjectPage::gitignoreWanted() const
{
    return m_wantGitignore && !m_profile.hasGitignore;
}

QString NewProjectPage::extraRulesText() const
{
    return gitignoreWanted() ? templates::gitignore(selectedKind()) : QString();
}

void NewProjectPage::updateOptionTexts()
{
    m_readme->setEnabled(!m_profile.hasReadme);
    m_readme->setChecked(readmeWanted());
    m_readme->setText(m_profile.hasReadme ? tr("README.md (already in the folder)") : tr("Create README.md"));
    m_readme->setToolTip(tr("Adds a README.md with the project name and description. An existing README is never "
                            "overwritten."));

    m_gitignore->setEnabled(!m_profile.hasGitignore);
    m_gitignore->setChecked(gitignoreWanted());
    m_gitignore->setText(m_profile.hasGitignore ? tr(".gitignore (already in the folder)")
                                                : tr("Create .gitignore for:"));
    m_gitignore->setToolTip(tr("A .gitignore keeps build output, editor files and secrets (.env, keys) out of the "
                               "repository. An existing .gitignore is never replaced."));
    m_kind->setEnabled(gitignoreWanted());
    m_kind->setToolTip(tr("Project type used for the .gitignore rules (detected automatically)."));

    m_licenseLabel->setText(m_profile.hasLicense ? tr("License (already in the folder)") : tr("License"));
    m_license->setEnabled(!m_profile.hasLicense);
    m_license->setCurrentIndex(static_cast<int>(selectedLicense()));
    m_license->setToolTip(tr("Adds a LICENSE file. MIT is short and permissive, GPLv3 keeps derived work open, "
                             "Apache 2.0 also grants patent rights."));
}

void NewProjectPage::updateVisibilityHint()
{
    if (m_visibility->isChecked()) {
        m_visibilityHint->setText(tr("Private: only you (and people you invite) can see this repository."));
        ui::setRole(m_visibilityHint, "hint");
    } else {
        m_visibilityHint->setText(tr("Public: anyone on the internet can see every file you send. Check them twice."));
        ui::setRole(m_visibilityHint, "warning");
    }
}

void NewProjectPage::updateNameState()
{
    const QString name = m_name->text();
    const bool invalid = !name.isEmpty() && !isValidRepositoryName(name);
    ui::setInvalid(m_name, invalid);
    ui::setRole(m_nameHint, invalid ? "error" : "hint");
    if (invalid && name.endsWith(QLatin1String(".git"), Qt::CaseInsensitive)) {
        m_nameHint->setText(tr("The name must not end with \".git\"."));
    } else if (invalid && name.contains(QLatin1Char(' '))) {
        m_nameHint->setText(tr("Spaces are not allowed – use \"-\" instead."));
    } else {
        m_nameHint->setText(tr("Letters, digits, \"-\", \"_\" and \".\" only, up to 100 characters."));
    }
}

void NewProjectPage::updateTokenWarning()
{
    m_tokenWarning->setVisible(!m_ctx.github->hasToken());
    m_tokenWarningIcon->setPixmap(ui::severityPixmap(Severity::Warning, QSize(26, 26), palette()));
}

bool NewProjectPage::inputsValid() const
{
    return validationMessage().isEmpty();
}

QString NewProjectPage::validationMessage() const
{
    if (m_folder.isEmpty()) {
        return tr("Choose a project folder first.");
    }
    if (m_scanning || !m_scanned) {
        return tr("Analyzing the folder…");
    }
    if (!m_scanError.isEmpty()) {
        return tr("The folder cannot be analyzed – see the message at the top of the window.");
    }
    if (!isValidRepositoryName(m_name->text())) {
        return tr("Enter a valid repository name first.");
    }
    const bool generatesFiles = readmeWanted() || gitignoreWanted() || selectedLicense() != LicenseKind::None;
    if (m_report.fileCount == 0 && !m_profile.hasGitDir && !generatesFiles) {
        return tr("The folder has no files to send. Add files or tick one of the options above.");
    }
    if (m_done) {
        return tr("Done. Choose another folder to send another project.");
    }
    return QString();
}

void NewProjectPage::updateControls()
{
    const bool idle = !m_running;
    m_folderCard->setEnabled(idle);
    m_repoCard->setEnabled(idle);
    m_optionsCard->setEnabled(idle);

    const QString problem = validationMessage();
    m_start->setEnabled(idle && problem.isEmpty());
    m_startHint->setText(idle ? problem : tr("Working… you can follow every command in the console below."));

    if (m_running) {
        m_start->setText(tr("Working…"));
    } else if (m_outcome == Outcome::Failed) {
        m_start->setText(tr("Try again"));
    } else {
        m_start->setText(tr("Create and send to GitHub"));
    }
}

void NewProjectPage::updateResultText()
{
    if (m_outcome == Outcome::None) {
        m_result->clear();
        m_result->hide();
        return;
    }
    QString text;
    switch (m_outcome) {
    case Outcome::Success:
        ui::setRole(m_result, "success");
        text = tr("Done! The repository \"%1\" was created on GitHub and your files were sent.").arg(m_outcomeRepo);
        break;
    case Outcome::Cancelled:
        ui::setRole(m_result, "subtle");
        text = tr("Cancelled – nothing was created on GitHub and nothing was sent.");
        break;
    case Outcome::Failed: {
        ui::setRole(m_result, "error");
        const QStringList titles = stepTitles();
        if (m_failedStep >= 0 && m_failedStep < titles.size()) {
            text = tr("Stopped at: %1.").arg(titles.at(m_failedStep));
        } else {
            text = tr("The upload was stopped.");
        }
        text += QLatin1Char('\n')
                + tr("The reason is shown in the message at the top of the window. Fix it and press \"Try again\".");
        if (m_created) {
            text += QLatin1Char('\n') + tr("The repository already exists on GitHub and will be reused.");
        }
        break;
    }
    case Outcome::None:
        break;
    }
    m_result->setText(text);
    m_result->show();
}

QStringList NewProjectPage::stepTitles() const
{
    return {tr("Checking your git identity"),
            tr("Checking the GitHub token"),
            tr("Checking the SSH connection to GitHub"),
            tr("Checking the files"),
            tr("Creating the repository on GitHub"),
            tr("Writing README, .gitignore and LICENSE"),
            tr("Preparing the git repository"),
            tr("Setting up Git LFS"),
            tr("Staging the files"),
            tr("Creating the first commit"),
            tr("Setting the GitHub address"),
            tr("Sending the files to GitHub")};
}

void NewProjectPage::retranslateUi()
{
    m_title->setText(tr("New project"));
    m_subtitle->setText(tr("Choose a folder and a name – RepoLift creates the repository on GitHub, makes the first "
                           "commit and sends your files using your SSH key."));

    m_tokenWarningTitle->setText(tr("A GitHub token is needed"));
    m_tokenWarningText->setText(tr("RepoLift uses your personal access token to create the repository. Your files "
                                   "are sent with the SSH key, never with the token."));
    m_openTokenSettings->setText(tr("Add token…"));
    m_openTokenSettings->setToolTip(tr("Open Keys and Settings → GitHub token"));

    m_folderHeading->setText(tr("Project folder"));
    m_repoHeading->setText(tr("GitHub repository"));
    m_optionsHeading->setText(tr("Files to create"));
    m_progressHeading->setText(tr("Progress"));

    m_nameLabel->setText(tr("Name"));
    m_name->setPlaceholderText(tr("my-project"));
    m_name->setToolTip(tr("Name of the new repository on GitHub (it becomes part of its web address)."));
    m_descriptionLabel->setText(tr("Description"));
    m_description->setPlaceholderText(tr("What is this project about? (optional)"));
    m_description->setToolTip(tr("Short description shown on the GitHub page of the repository (up to 350 "
                                 "characters)."));
    m_visibilityLabel->setText(tr("Visibility"));
    m_visibility->setLabels(tr("Public"), tr("Private"));
    m_visibility->setToolTip(tr("Private repositories are visible only to you; public ones to everyone."));

    for (int index = 0; index < m_kind->count(); ++index) {
        m_kind->setItemText(index, kindName(static_cast<ProjectKind>(m_kind->itemData(index).toInt())));
    }
    m_license->setItemText(0, tr("No license"));
    m_license->setItemText(1, tr("MIT"));
    m_license->setItemText(2, tr("GNU GPLv3"));
    m_license->setItemText(3, tr("Apache 2.0"));
    m_commitLabel->setText(tr("First commit message"));
    m_commitMessage->setPlaceholderText(tr("Initial commit"));
    m_commitMessage->setToolTip(tr("Message of the first commit. Leave it empty to use the suggested text."));
    updateOptionTexts();
    updateVisibilityHint();
    updateNameState();
    updateTokenWarning();

    const QStringList titles = stepTitles();
    if (m_steps->count() == titles.size()) {
        for (int index = 0; index < titles.size(); ++index) {
            m_steps->setStepTitle(index, titles.at(index));
        }
    }
    m_openRepo->setText(tr("Open on GitHub"));
    m_openRepo->setToolTip(tr("Open the repository page in your browser"));
    m_openLocal->setText(tr("Open in Local project"));
    m_openLocal->setToolTip(tr("Continue working with this folder: view changes, commit and push"));
    updateResultText();

    m_start->setToolTip(tr("Create the repository on GitHub, commit your files and send them (Ctrl+Enter)"));
    refreshSummary();
}

// --- drag & drop on the whole page ------------------------------------------------------------------------------

void NewProjectPage::dragEnterEvent(QDragEnterEvent* event)
{
    if (!m_running && event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void NewProjectPage::dropEvent(QDropEvent* event)
{
    const QList<QUrl> urls = event->mimeData()->urls();
    for (const QUrl& url : urls) {
        if (!url.isLocalFile()) {
            continue;
        }
        const QString path = url.toLocalFile();
        if (QFileInfo(path).isDir()) {
            event->acceptProposedAction();
            setFolder(path);
            return;
        }
    }
    m_ctx.notifier->status(tr("Please drop a folder, not a file."));
    event->ignore();
}

// --- upload workflow ------------------------------------------------------------------------------------------------

void NewProjectPage::startUpload()
{
    if (m_running) {
        return;
    }
    if (!inputsValid()) {
        m_ctx.notifier->notify(Severity::Warning, tr("Cannot start yet"), validationMessage());
        return;
    }
    saveSettings();
    m_ctx.notifier->clear();

    auto job = std::make_shared<UploadJob>();
    job->folder = m_folder;
    job->name = m_name->text().trimmed();
    job->description = m_description->text().trimmed();
    job->commitMessage = m_commitMessage->text().trimmed();
    if (job->commitMessage.isEmpty()) {
        job->commitMessage = tr("Initial commit");
    }
    job->isPrivate = m_visibility->isChecked();
    job->writeReadme = readmeWanted();
    job->writeGitignore = gitignoreWanted();
    job->kind = selectedKind();
    job->license = selectedLicense();
    job->profile = m_profile;
    job->polish = m_ctx.language->current() == Language::Polish;

    using StepFunction = void (NewProjectPage::*)(Workflow*, const JobPtr&);
    static constexpr std::array<StepFunction, kStepCount> kSteps{
        &NewProjectPage::stepIdentity,         &NewProjectPage::stepToken,  &NewProjectPage::stepSsh,
        &NewProjectPage::stepFiles,            &NewProjectPage::stepCreateRepository,
        &NewProjectPage::stepWriteFiles,       &NewProjectPage::stepInit,   &NewProjectPage::stepLfs,
        &NewProjectPage::stepStage,            &NewProjectPage::stepCommit, &NewProjectPage::stepRemote,
        &NewProjectPage::stepPush};

    const QStringList titles = stepTitles();
    auto* workflow = new Workflow(this);
    for (int index = 0; index < kStepCount; ++index) {
        workflow->addStep(titles.at(index), [this, function = kSteps[static_cast<std::size_t>(index)], job](Workflow& wf) {
            (this->*function)(&wf, job);
        });
    }
    m_steps->setSteps(titles);

    connect(workflow, &Workflow::stepStarted, this,
            [this](int index, const QString&) { m_steps->setState(index, StepList::State::Running); });
    connect(workflow, &Workflow::stepFinished, this, [this](int index, bool ok) {
        if (!ok) {
            m_steps->setState(index, StepList::State::Failed);
        } else {
            m_steps->setState(index, m_skipCurrent ? StepList::State::Skipped : StepList::State::Done);
        }
        m_skipCurrent = false;
    });
    connect(workflow, &Workflow::finished, this, [this, workflow, job](bool ok, const QString&) {
        m_failedStep = ok ? -1 : workflow->currentIndex();
        workflow->deleteLater();
        onUploadFinished(ok, job);
    });

    m_running = true;
    m_done = false;
    m_userCancelled = false;
    m_skipCurrent = false;
    m_outcome = Outcome::None;
    m_failedStep = -1;
    m_openRepo->hide();
    m_openLocal->hide();
    updateResultText();
    m_progressCard->show();
    updateControls();
    m_ctx.log->info(tr("Uploading \"%1\" to GitHub as \"%2\" (%3)")
                        .arg(job->folder, job->name, job->isPrivate ? tr("private") : tr("public")));
    workflow->start();
}

void NewProjectPage::failStep(Workflow* wf, const JobPtr& job, const QString& operation, const QString& output)
{
    FixContext context;
    context.repoPath = job->folder;
    context.branch = job->branch;
    m_ctx.fixes->report(operation, output, context);
    stopWorkflow(wf, operation, false);
}

void NewProjectPage::stopWorkflow(Workflow* wf, const QString& reason, bool cancelled)
{
    m_userCancelled = cancelled;
    wf->fail(reason);
}

void NewProjectPage::stepIdentity(Workflow* wf, const JobPtr& job)
{
    m_ctx.git->readIdentity(this, [this, wf, job](const QString& name, const QString& email) {
        if (name.trimmed().isEmpty() || email.trimmed().isEmpty()) {
            Notice notice;
            notice.severity = Severity::Warning;
            notice.title = tr("Set your git identity first");
            notice.message = tr("Git signs every commit with your name and e-mail address and you have not set them "
                                "yet. Nothing was created on GitHub.");
            notice.actionLabel = tr("Open identity settings");
            notice.action = [this] { m_ctx.notifier->openSettings(SettingsTab::Identity); };
            m_ctx.notifier->post(notice);
            stopWorkflow(wf, tr("Git identity missing"), false);
            return;
        }
        job->identityName = name.trimmed();
        wf->next();
    });
}

void NewProjectPage::stepToken(Workflow* wf, const JobPtr& job)
{
    Q_UNUSED(job)
    if (!m_ctx.github->hasToken()) {
        Notice notice;
        notice.severity = Severity::Warning;
        notice.title = tr("Add your GitHub token first");
        notice.message = tr("RepoLift needs the token to create the repository on GitHub. Nothing was created yet.");
        notice.actionLabel = tr("Open token settings");
        notice.action = [this] { m_ctx.notifier->openSettings(SettingsTab::Token); };
        m_ctx.notifier->post(notice);
        stopWorkflow(wf, tr("GitHub token missing"), false);
        return;
    }
    wf->next();
}

void NewProjectPage::stepSsh(Workflow* wf, const JobPtr& job)
{
    m_ctx.ssh->testConnection(this, [this, wf, job](const SshTestResult& result) {
        if (!result.authenticated) {
            failStep(wf, job, tr("Checking the SSH connection"), result.output);
            return;
        }
        m_ctx.log->success(tr("GitHub accepted your SSH key (user: %1).").arg(result.username));
        wf->next();
    });
}

void NewProjectPage::stepFiles(Workflow* wf, const JobPtr& job)
{
    const QString rules = job->writeGitignore ? templates::gitignore(job->kind) : QString();
    m_ctx.git->listCandidateFiles(
        job->folder, rules, false, this, [this, wf, job](const CandidateFiles& files) {
            if (!files.ok) {
                failStep(wf, job, tr("Checking the files"), files.error);
                return;
            }
            runAsync(this, [folder = job->folder, paths = files.paths] { return scanner::analyzeFiles(folder, paths); },
                     [this, wf, job](FileReport report) {
                         m_report = report;
                         m_scanning = false;
                         m_scanned = true;
                         m_scanError.clear();
                         refreshSummary();
                         if (report.issues.isEmpty()) {
                             wf->next();
                             return;
                         }
                         askPreflight(wf, job, report);
                     });
        });
}

void NewProjectPage::askPreflight(Workflow* wf, const JobPtr& job, const FileReport& report)
{
    auto* dialog = new PreflightDialog(report, GitService::lfsInstalled(), this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::finished, this, [this, wf, job, dialog](int result) {
        if (result != QDialog::Accepted) {
            stopWorkflow(wf, tr("Cancelled"), true);
            return;
        }
        const PreflightDecision decision = dialog->decision();
        for (const QString& path : decision.excludePaths) {
            job->extraIgnoreRules << templates::ignoreRuleForPath(path);
            m_ctx.log->info(tr("Left out of the upload: %1").arg(path));
        }
        job->lfsPaths = decision.lfsPaths;
        for (const QString& path : job->lfsPaths) {
            m_ctx.log->info(tr("Will be stored with Git LFS: %1").arg(path));
        }
        wf->next();
    });
    dialog->open();
}

void NewProjectPage::stepCreateRepository(Workflow* wf, const JobPtr& job)
{
    if (m_created && m_createdFolder == job->folder
        && m_created->name.compare(job->name, Qt::CaseInsensitive) == 0) {
        job->repo = *m_created;
        m_ctx.log->info(tr("The repository %1 already exists on GitHub – using it.").arg(job->repo.fullName()));
        m_skipCurrent = true;
        wf->next();
        return;
    }
    m_ctx.github->createRepository(
        job->name, job->description, job->isPrivate, this, [this, wf, job](const ApiResult<RepoInfo>& result) {
            if (!result.ok) {
                failStep(wf, job, tr("Creating the repository"), result.error.summary());
                return;
            }
            job->repo = result.value;
            m_created = result.value;
            m_createdFolder = job->folder;
            m_ctx.log->success(tr("Repository created: %1").arg(job->repo.htmlUrl));
            wf->next();
        });
}

void NewProjectPage::stepWriteFiles(Workflow* wf, const JobPtr& job)
{
    WriteSpec spec;
    spec.folder = job->folder;
    spec.name = job->name;
    spec.description = job->description;
    spec.holder = !job->identityName.isEmpty() ? job->identityName : m_ctx.github->profile().login;
    spec.kind = job->kind;
    spec.license = job->license;
    spec.polish = job->polish;
    spec.writeReadme = job->writeReadme;
    spec.writeGitignore = job->writeGitignore;
    spec.hasLicense = job->profile.hasLicense;
    spec.extraRules = job->extraIgnoreRules;

    if (!spec.writeReadme && !spec.writeGitignore && spec.extraRules.isEmpty()
        && spec.license == LicenseKind::None) {
        m_skipCurrent = true;
        wf->next();
        return;
    }
    runAsync(this, [spec] { return writeProjectFiles(spec); }, [this, wf, job](WriteResult result) {
        if (!result.ok) {
            failStep(wf, job, tr("Writing project files"),
                     tr("Cannot write the file %1: %2").arg(result.failedFile, result.detail));
            return;
        }
        for (const QString& file : result.written) {
            m_ctx.log->info(tr("Created %1").arg(file));
        }
        wf->next();
    });
}

void NewProjectPage::stepInit(Workflow* wf, const JobPtr& job)
{
    if (QFileInfo::exists(job->folder + QStringLiteral("/.git"))) {
        m_ctx.git->status(job->folder, this, [this, wf, job](bool ok, const RepoStatus& status, const QString& error) {
            if (!ok) {
                failStep(wf, job, tr("Reading the repository"), error);
                return;
            }
            if (status.detached || status.branch.isEmpty()) {
                m_ctx.notifier->notify(Severity::Error, tr("No branch is checked out"),
                                       tr("The repository is in the \"detached HEAD\" state. Switch to a branch (for "
                                          "example main) and try again."));
                stopWorkflow(wf, tr("No branch is checked out"), false);
                return;
            }
            job->branch = status.branch;
            job->hadCommits = status.hasCommits;
            m_ctx.log->info(tr("The folder is already a git repository (branch %1).").arg(job->branch));
            m_skipCurrent = true;
            wf->next();
        });
        return;
    }
    m_ctx.git->init(job->folder, QStringLiteral("main"), this, [this, wf, job](const ProcessResult& result) {
        if (!result.succeeded) {
            failStep(wf, job, tr("Preparing the git repository"), result.combinedOutput());
            return;
        }
        job->branch = QStringLiteral("main");
        job->hadCommits = false;
        wf->next();
    });
}

void NewProjectPage::stepLfs(Workflow* wf, const JobPtr& job)
{
    if (job->lfsPaths.isEmpty()) {
        m_skipCurrent = true;
        wf->next();
        return;
    }
    m_ctx.git->lfsTrack(job->folder, job->lfsPaths, this, [this, wf, job](const ProcessResult& result) {
        if (!result.succeeded) {
            failStep(wf, job, tr("Setting up Git LFS"), result.combinedOutput());
            return;
        }
        wf->next();
    });
}

void NewProjectPage::stepStage(Workflow* wf, const JobPtr& job)
{
    m_ctx.git->addAll(job->folder, this, [this, wf, job](const ProcessResult& result) {
        if (!result.succeeded) {
            failStep(wf, job, tr("Staging the files"), result.combinedOutput());
            return;
        }
        wf->next();
    });
}

void NewProjectPage::stepCommit(Workflow* wf, const JobPtr& job)
{
    m_ctx.git->commit(job->folder, job->commitMessage, this, [this, wf, job](const ProcessResult& result) {
        if (result.succeeded) {
            job->hadCommits = true;
            wf->next();
            return;
        }
        const QString output = result.combinedOutput();
        const bool nothingNew = output.contains(QLatin1String("nothing to commit"))
                                || output.contains(QLatin1String("nothing added to commit"));
        if (nothingNew && job->hadCommits) {
            m_ctx.log->info(tr("Nothing new to commit – the existing commits will be sent."));
            m_skipCurrent = true;
            wf->next();
            return;
        }
        failStep(wf, job, tr("Creating the first commit"), output);
    });
}

void NewProjectPage::stepRemote(Workflow* wf, const JobPtr& job)
{
    const QString target =
        job->repo.sshUrl.isEmpty() ? RepoRef{job->repo.owner, job->repo.name}.sshUrl() : job->repo.sshUrl;
    const QString remote = QStringLiteral("origin");
    m_ctx.git->remoteUrl(job->folder, remote, this, [this, wf, job, target, remote](const QString& existing) {
        if (!existing.isEmpty() && existing != target) {
            const QMessageBox::StandardButton answer = QMessageBox::question(
                this, tr("Replace the remote address?"),
                tr("This folder already has a remote named \"%1\":\n%2\n\nReplace it with the new GitHub "
                   "repository?\n%3")
                    .arg(remote, existing, target),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
            if (answer != QMessageBox::Yes) {
                stopWorkflow(wf, tr("Cancelled"), true);
                return;
            }
        }
        m_ctx.git->ensureRemote(job->folder, remote, target, this, [this, wf, job](const ProcessResult& result) {
            if (!result.succeeded) {
                failStep(wf, job, tr("Setting the GitHub address"), result.combinedOutput());
                return;
            }
            wf->next();
        });
    });
}

void NewProjectPage::stepPush(Workflow* wf, const JobPtr& job)
{
    m_ctx.git->push(job->folder, QStringLiteral("origin"), job->branch, this, [this, wf, job](const ProcessResult& result) {
        if (!result.succeeded) {
            failStep(wf, job, tr("Sending the files to GitHub"), result.combinedOutput());
            return;
        }
        wf->next();
    });
}

void NewProjectPage::onUploadFinished(bool ok, const JobPtr& job)
{
    m_running = false;
    m_lastFolder = job->folder;
    if (ok) {
        m_done = true;
        m_outcome = Outcome::Success;
        m_outcomeRepo = job->repo.fullName();
        m_lastRepoUrl = !job->repo.htmlUrl.isEmpty() ? job->repo.htmlUrl
                                                     : RepoRef{job->repo.owner, job->repo.name}.webUrl();
        m_created.reset();
        m_createdFolder.clear();
        m_ctx.settings->remove(keys::kNewProjectFolder);
        m_openRepo->show();
        m_openLocal->show();

        Notice notice;
        notice.severity = Severity::Success;
        notice.title = tr("Your project is on GitHub");
        notice.message = m_outcomeRepo;
        notice.actionLabel = tr("Open on GitHub");
        notice.action = [url = m_lastRepoUrl] { ui::openInBrowser(url); };
        m_ctx.notifier->post(notice);
        m_ctx.notifier->status(tr("Done: %1").arg(m_outcomeRepo));
        m_ctx.log->success(tr("Done: %1").arg(m_lastRepoUrl));
    } else if (m_userCancelled) {
        m_outcome = Outcome::Cancelled;
        m_ctx.log->warning(tr("Cancelled."));
    } else {
        m_outcome = Outcome::Failed;
        if (m_created) {
            m_lastRepoUrl = !m_created->htmlUrl.isEmpty() ? m_created->htmlUrl
                                                          : RepoRef{m_created->owner, m_created->name}.webUrl();
            m_openRepo->show();
        }
        m_ctx.log->error(tr("The upload was stopped."));
    }
    updateResultText();
    updateControls();
}

} // namespace rl
