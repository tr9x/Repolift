/*
 * RepoLift — "My repositories" page implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/pages/RepositoriesPage.hpp"

#include "core/ErrorTranslator.hpp"
#include "core/FixExecutor.hpp"
#include "core/GitService.hpp"
#include "core/IconProvider.hpp"
#include "core/Settings.hpp"
#include "core/TokenStore.hpp"
#include "ui/UiHelpers.hpp"
#include "ui/dialogs/ReleaseDialog.hpp"
#include "ui/widgets/CopyButton.hpp"
#include "ui/widgets/ElidedLabel.hpp"
#include "ui/widgets/FlowLayout.hpp"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableView>
#include <QTimer>
#include <QVBoxLayout>

namespace rl {

namespace {

constexpr int kReloadAfterMs = 30000;

QString defaultCloneParent()
{
    const QString home = QDir::homePath();
    for (const QString& name : {QStringLiteral("Projects"), QStringLiteral("projects")}) {
        if (QFileInfo(home + QLatin1Char('/') + name).isDir()) {
            return home + QLatin1Char('/') + name;
        }
    }
    return home + QStringLiteral("/Projects");
}

} // namespace

RepositoriesPage::RepositoriesPage(const AppContext& context, QWidget* parent)
    : PageBase(context, parent)
{
    m_cloneParent = m_ctx.settings->get<QString>(keys::kCloneParent, QString());
    if (m_cloneParent.isEmpty()) {
        m_cloneParent = defaultCloneParent();
    }
    m_proxy.setSourceModel(&m_model);
    m_proxy.setDynamicSortFilter(true);

    buildUi();

    const int savedFilter = m_ctx.settings->get<int>(keys::kReposFilter, 0);
    m_filter->setCurrentIndex(savedFilter >= 0 && savedFilter < m_filter->count() ? savedFilter : 0);
    m_proxy.setMode(static_cast<RepoFilterProxy::Mode>(m_filter->currentIndex()));

    connect(m_search, &QLineEdit::textChanged, this, [this](const QString& text) {
        m_proxy.setSearchText(text);
        updateListState();
        updateStatusText();
        updateDetails();
    });
    connect(m_filter, &QComboBox::activated, this, [this](int index) {
        m_proxy.setMode(static_cast<RepoFilterProxy::Mode>(index));
        m_ctx.settings->set(keys::kReposFilter, index);
        updateListState();
        updateStatusText();
        updateDetails();
    });
    connect(m_refresh, &QPushButton::clicked, this, &RepositoriesPage::reload);
    connect(m_retry, &QPushButton::clicked, this, &RepositoriesPage::reload);
    connect(m_noTokenButton, &QPushButton::clicked, this, [this] { m_ctx.notifier->openSettings(SettingsTab::Token); });
    connect(m_errorToken, &QPushButton::clicked, this, [this] { m_ctx.notifier->openSettings(SettingsTab::Token); });
    // The detail panel follows the *selected* row, so it is never out of sync with the highlighted row
    // (a filter that hides the selected repository clears the selection and the panel).
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            [this](const QItemSelection&, const QItemSelection&) {
                const RepoInfo* repo = currentRepo();
                m_selectedId = repo != nullptr ? repo->id : 0;
                updateDetails();
            });
    connect(m_clone, &QPushButton::clicked, this, &RepositoriesPage::cloneSelected);
    connect(m_changeFolder, &QPushButton::clicked, this, &RepositoriesPage::changeCloneFolder);
    connect(m_openWeb, &QPushButton::clicked, this, &RepositoriesPage::openOnGitHub);
    connect(m_release, &QPushButton::clicked, this, &RepositoriesPage::publishRelease);
    connect(m_visibility, &QPushButton::clicked, this, &RepositoriesPage::toggleVisibility);
    connect(m_split, &QSplitter::splitterMoved, this,
            [this] { m_ctx.settings->set(keys::kReposSplitter, m_split->saveState()); });
    connect(m_ctx.tokens, &TokenStore::tokenChanged, this,
            [this] { QTimer::singleShot(0, this, &RepositoriesPage::onTokenChanged); });
    connect(m_ctx.github, &GitHubApi::profileChanged, this, [this] { m_stale = true; });

    auto* find = new QShortcut(QKeySequence::Find, this);
    connect(find, &QShortcut::activated, this, [this] {
        if (m_stack->currentIndex() == static_cast<int>(View::List)) {
            m_search->setFocus();
            m_search->selectAll();
        }
    });

    retranslateUi();
    showView(m_ctx.github->hasToken() ? View::List : View::NoToken);
}

// --- construction -------------------------------------------------------------------------------------------------

void RepositoriesPage::buildUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(26, 22, 22, 14);
    root->setSpacing(4);
    m_title = ui::makeLabel({}, "title", this);
    m_subtitle = ui::makeWrappedLabel({}, "subtle", this);
    root->addWidget(m_title);
    root->addWidget(m_subtitle);
    root->addSpacing(8);

    m_stack = new QStackedWidget(this);
    m_stack->addWidget(buildNoTokenView());   // View::NoToken
    m_stack->addWidget(buildListView());      // View::List
    m_stack->addWidget(buildErrorView());     // View::Error
    root->addWidget(m_stack, 1);
}

QWidget* RepositoriesPage::buildNoTokenView()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 14, 0);
    layout->addStretch(1);
    QFrame* card = ui::makeCard(page);
    card->setMaximumWidth(560);
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(32, 28, 32, 28);
    cardLayout->setSpacing(12);
    m_noTokenIcon = new QLabel(card);
    m_noTokenIcon->setAlignment(Qt::AlignCenter);
    m_noTokenTitle = ui::makeLabel({}, "heading", card);
    m_noTokenTitle->setAlignment(Qt::AlignCenter);
    m_noTokenTitle->setWordWrap(true);
    m_noTokenText = ui::makeWrappedLabel({}, "subtle", card);
    m_noTokenText->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    m_noTokenButton = new QPushButton(card);
    ui::setRole(m_noTokenButton, "primary");
    auto* buttons = new QHBoxLayout();
    buttons->addStretch(1);
    buttons->addWidget(m_noTokenButton);
    buttons->addStretch(1);
    cardLayout->addWidget(m_noTokenIcon);
    cardLayout->addWidget(m_noTokenTitle);
    cardLayout->addWidget(m_noTokenText);
    cardLayout->addSpacing(6);
    cardLayout->addLayout(buttons);
    layout->addWidget(card, 0, Qt::AlignHCenter);
    layout->addStretch(2);
    return page;
}

QWidget* RepositoriesPage::buildErrorView()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 14, 0);
    layout->addStretch(1);
    QFrame* card = ui::makeCard(page);
    card->setMaximumWidth(560);
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(32, 28, 32, 28);
    cardLayout->setSpacing(12);
    m_errorIcon = new QLabel(card);
    m_errorIcon->setAlignment(Qt::AlignCenter);
    m_errorTitle = ui::makeLabel({}, "heading", card);
    m_errorTitle->setAlignment(Qt::AlignCenter);
    m_errorTitle->setWordWrap(true);
    m_errorText = ui::makeWrappedLabel({}, "subtle", card);
    m_errorText->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    m_retry = new QPushButton(card);
    ui::setRole(m_retry, "primary");
    m_errorToken = new QPushButton(card);
    auto* buttons = new QHBoxLayout();
    buttons->addStretch(1);
    buttons->addWidget(m_retry);
    buttons->addWidget(m_errorToken);
    buttons->addStretch(1);
    cardLayout->addWidget(m_errorIcon);
    cardLayout->addWidget(m_errorTitle);
    cardLayout->addWidget(m_errorText);
    cardLayout->addSpacing(6);
    cardLayout->addLayout(buttons);
    layout->addWidget(card, 0, Qt::AlignHCenter);
    layout->addStretch(2);
    return page;
}

QWidget* RepositoriesPage::buildListView()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 14, 0);
    layout->setSpacing(12);

    auto* toolbar = new QHBoxLayout();
    toolbar->setSpacing(10);
    m_search = new QLineEdit(page);
    m_search->setClearButtonEnabled(true);
    m_search->setMinimumWidth(240);
    m_filter = new QComboBox(page);
    for (int index = 0; index < 6; ++index) {
        m_filter->addItem(QString());
    }
    m_status = ui::makeLabel({}, "hint", page);
    m_refresh = new QPushButton(page);
    m_refresh->setIcon(icons::get(QStringLiteral("view-refresh")));
    toolbar->addWidget(m_search, 1);
    toolbar->addWidget(m_filter);
    toolbar->addWidget(m_status);
    toolbar->addWidget(m_refresh);
    layout->addLayout(toolbar);

    m_split = new QSplitter(Qt::Horizontal, page);
    m_split->setChildrenCollapsible(false);

    m_listStack = new QStackedWidget(m_split);
    m_table = new QTableView(m_listStack);
    m_table->setModel(&m_proxy);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(false);
    m_table->setTextElideMode(Qt::ElideRight);
    m_table->verticalHeader()->hide();
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->horizontalHeader()->setMinimumSectionSize(80);   // the name column keeps some letters in a narrow window
    m_table->horizontalHeader()->setSectionResizeMode(RepoModel::ColumnName, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(RepoModel::ColumnVisibility, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(RepoModel::ColumnLanguage, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(RepoModel::ColumnUpdated, QHeaderView::ResizeToContents);
    m_table->setSortingEnabled(true);
    m_table->sortByColumn(RepoModel::ColumnUpdated, Qt::DescendingOrder);
    m_listMessage = ui::makeWrappedLabel({}, "subtle", m_listStack);
    m_listMessage->setAlignment(Qt::AlignCenter);
    m_listStack->addWidget(m_table);
    m_listStack->addWidget(m_listMessage);

    m_split->addWidget(m_listStack);
    m_split->addWidget(buildDetailPanel());
    m_split->setStretchFactor(0, 5);
    m_split->setStretchFactor(1, 4);
    m_split->setSizes({520, 400});
    m_split->restoreState(m_ctx.settings->get<QByteArray>(keys::kReposSplitter));
    layout->addWidget(m_split, 1);
    return page;
}

QWidget* RepositoriesPage::buildDetailPanel()
{
    auto* scroll = new QScrollArea(m_split);
    scroll->setObjectName(QStringLiteral("PageScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);   // only a safety net: the rows wrap
    scroll->setMinimumWidth(280);

    m_detailStack = new QStackedWidget(scroll);
    scroll->setWidget(m_detailStack);

    m_detailPlaceholder = ui::makeWrappedLabel({}, "subtle", m_detailStack);
    m_detailPlaceholder->setAlignment(Qt::AlignCenter);
    m_detailStack->addWidget(m_detailPlaceholder);

    QFrame* card = ui::makeCard(m_detailStack);
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(20, 16, 20, 16);
    layout->setSpacing(10);

    m_repoName = new ElidedLabel(card);
    ui::setRole(m_repoName, "heading");
    layout->addWidget(m_repoName);

    auto* badges = new QHBoxLayout();
    badges->setSpacing(8);
    m_visBadge = ui::makeBadge({}, "info", card);
    m_forkBadge = ui::makeBadge({}, "neutral", card);
    m_archivedBadge = ui::makeBadge({}, "warning", card);
    badges->addWidget(m_visBadge);
    badges->addWidget(m_forkBadge);
    badges->addWidget(m_archivedBadge);
    badges->addStretch(1);
    layout->addLayout(badges);

    m_description = ui::makeWrappedLabel({}, nullptr, card);
    {
        // The text comes from GitHub and may contain very long words (links); let the label shrink
        // with the panel instead of forcing the whole panel to become wider.
        QSizePolicy policy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        policy.setHeightForWidth(true);
        m_description->setSizePolicy(policy);
    }
    layout->addWidget(m_description);

    auto* facts = new QGridLayout();
    facts->setHorizontalSpacing(14);
    facts->setVerticalSpacing(6);
    m_languageKey = ui::makeLabel({}, "hint", card);
    m_languageValue = ui::makeLabel({}, nullptr, card);
    m_updatedKey = ui::makeLabel({}, "hint", card);
    m_updatedValue = ui::makeLabel({}, nullptr, card);
    m_branchKey = ui::makeLabel({}, "hint", card);
    m_branchValue = ui::makeLabel({}, nullptr, card);
    m_sshKey = ui::makeLabel({}, "hint", card);
    m_sshValue = new ElidedLabel(card);
    m_copySsh = new CopyButton(card);
    facts->addWidget(m_languageKey, 0, 0);
    facts->addWidget(m_languageValue, 0, 1, 1, 2);
    facts->addWidget(m_updatedKey, 1, 0);
    facts->addWidget(m_updatedValue, 1, 1, 1, 2);
    facts->addWidget(m_branchKey, 2, 0);
    facts->addWidget(m_branchValue, 2, 1, 1, 2);
    // The address gets the whole width of the panel; the copy button sits below it.
    facts->addWidget(m_sshKey, 3, 0);
    facts->addWidget(m_sshValue, 3, 1, 1, 2);
    facts->addWidget(m_copySsh, 4, 1, 1, 2, Qt::AlignLeft);
    facts->setColumnStretch(1, 1);
    layout->addLayout(facts);
    layout->addSpacing(6);

    m_cloneHeading = ui::makeLabel({}, "heading", card);
    m_cloneTargetLabel = new ElidedLabel(card);
    ui::setRole(m_cloneTargetLabel, "hint");
    m_changeFolder = new QPushButton(card);
    m_changeFolder->setIcon(icons::get(QStringLiteral("folder-open")));
    m_clone = new QPushButton(card);
    ui::setRole(m_clone, "primary");
    auto* cloneRow = new FlowLayout(10, 10);
    cloneRow->addWidget(m_clone);
    cloneRow->addWidget(m_changeFolder);
    layout->addWidget(m_cloneHeading);
    layout->addWidget(m_cloneTargetLabel);
    layout->addLayout(cloneRow);
    layout->addSpacing(6);

    m_manageHeading = ui::makeLabel({}, "heading", card);
    m_openWeb = new QPushButton(card);
    m_openWeb->setIcon(icons::get(QStringLiteral("internet-web-browser")));
    m_release = new QPushButton(card);
    m_release->setIcon(icons::get(QStringLiteral("package-x-generic")));
    m_visibility = new QPushButton(card);
    m_visibility->setIcon(icons::get(QStringLiteral("view-visible")));
    m_manageHint = ui::makeWrappedLabel({}, "hint", card);
    // The buttons wrap into as many rows as the width of the panel needs.
    auto* manageRow = new FlowLayout(10, 10);
    manageRow->addWidget(m_openWeb);
    manageRow->addWidget(m_release);
    manageRow->addWidget(m_visibility);
    layout->addWidget(m_manageHeading);
    layout->addLayout(manageRow);
    layout->addWidget(m_manageHint);
    layout->addStretch(1);

    m_detailStack->addWidget(card);
    return scroll;
}

// --- views and loading ---------------------------------------------------------------------------------------------

void RepositoriesPage::showView(View view)
{
    m_stack->setCurrentIndex(static_cast<int>(view));
}

void RepositoriesPage::onActivated()
{
    if (!m_ctx.github->hasToken()) {
        showView(View::NoToken);
        return;
    }
    const bool old = !m_lastLoad.isValid() || m_lastLoad.elapsed() > kReloadAfterMs;
    if (!m_loadedOnce || m_stale || old) {
        reload();
    } else {
        showView(View::List);
    }
}

void RepositoriesPage::refresh()
{
    reload();
}

void RepositoriesPage::onTokenChanged()
{
    ++m_loadToken;   // drops a request that is still running with the old token
    m_loading = false;
    m_stale = true;
    m_loadedOnce = false;
    m_refreshFailed = false;
    m_model.setRepositories({});
    m_selectedId = 0;
    updateListState();
    updateStatusText();
    updateDetails();
    if (!m_ctx.github->hasToken()) {
        showView(View::NoToken);
    } else if (isVisible()) {
        reload();
    }
}

void RepositoriesPage::reload()
{
    if (!m_ctx.github->hasToken()) {
        showView(View::NoToken);
        return;
    }
    if (m_loading) {
        return;
    }
    m_loading = true;
    m_refreshFailed = false;
    const int token = ++m_loadToken;
    m_lastLoad.restart();
    m_refresh->setEnabled(false);
    if (m_loadedOnce) {
        showView(View::List);
    }
    updateStatusText();

    m_ctx.github->listRepositories(this, [this, token](const ApiResult<QList<RepoInfo>>& result) {
        if (token != m_loadToken) {
            return;
        }
        m_loading = false;
        m_refresh->setEnabled(true);
        if (!result.ok) {
            m_refreshFailed = true;
            m_errorStatus = result.error.httpStatus;
            m_errorSummary = result.error.summary();
            m_ctx.fixes->report(tr("Loading your repositories"), m_errorSummary);
            updateErrorTexts();
            updateStatusText();
            showView(m_model.repositoryCount() > 0 ? View::List : View::Error);
            return;
        }
        m_loadedOnce = true;
        m_stale = false;
        m_model.setRepositories(result.value);
        showView(View::List);
        updateListState();
        updateStatusText();

        const int sourceRow = m_selectedId != 0 ? m_model.rowForId(m_selectedId) : -1;
        if (sourceRow >= 0) {
            const QModelIndex proxyIndex = m_proxy.mapFromSource(m_model.index(sourceRow, 0));
            if (proxyIndex.isValid()) {
                m_table->selectRow(proxyIndex.row());
                m_table->scrollTo(proxyIndex);
            }
        }
        updateDetails();
    });
}

void RepositoriesPage::updateListState()
{
    const int total = m_model.repositoryCount();
    const int shown = m_proxy.rowCount();
    if (total == 0) {
        m_listMessage->setText(m_loadedOnce ? tr("You have no repositories yet. Create the first one in \"New project\".")
                                            : tr("Loading repositories…"));
        m_listStack->setCurrentWidget(m_listMessage);
    } else if (shown == 0) {
        m_listMessage->setText(tr("No repository matches your search or filter."));
        m_listStack->setCurrentWidget(m_listMessage);
    } else {
        m_listStack->setCurrentWidget(m_table);
    }
}

void RepositoriesPage::updateStatusText()
{
    const int total = m_model.repositoryCount();
    const int shown = m_proxy.rowCount();
    if (m_loading) {
        m_status->setText(tr("Loading repositories…"));
    } else if (m_refreshFailed) {
        m_status->setText(tr("Could not refresh the list"));
    } else if (!m_loadedOnce) {
        m_status->setText(QString());
    } else if (shown == total) {
        m_status->setText(tr("Repositories: %1").arg(total));
    } else {
        m_status->setText(tr("Showing %1 of %2").arg(shown).arg(total));
    }
}

void RepositoriesPage::updateErrorTexts()
{
    m_errorIcon->setPixmap(ui::severityPixmap(Severity::Error, QSize(48, 48), palette()));
    if (m_errorSummary.isEmpty()) {
        return;
    }
    const std::optional<ErrorHint> hint = ErrorTranslator::translate(m_errorSummary);
    if (hint) {
        m_errorTitle->setText(hint->title);
        m_errorText->setText(hint->message);
    } else {
        const ErrorHint generic = ErrorTranslator::generic(tr("Loading your repositories"), m_errorSummary);
        m_errorTitle->setText(tr("Your repositories could not be loaded"));
        m_errorText->setText(generic.message);
    }
    m_errorToken->setVisible(m_errorStatus == 401 || m_errorStatus == 403);
}

// --- details --------------------------------------------------------------------------------------------------------

const RepoInfo* RepositoriesPage::currentRepo() const
{
    const QModelIndexList rows = m_table->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        return nullptr;
    }
    const QModelIndex source = m_proxy.mapToSource(rows.first());
    return source.isValid() ? m_model.repositoryAt(source.row()) : nullptr;
}

QString RepositoriesPage::cloneTarget(const RepoInfo& repo) const
{
    return QDir::cleanPath(m_cloneParent + QLatin1Char('/') + repo.name);
}

void RepositoriesPage::updateDetails()
{
    const RepoInfo* repo = currentRepo();
    if (repo == nullptr) {
        m_detailStack->setCurrentWidget(m_detailPlaceholder);
        return;
    }
    m_detailStack->setCurrentIndex(1);
    m_repoName->setText(repo->fullName());
    m_repoName->setToolTip(repo->fullName());
    ui::setBadge(m_visBadge, repo->isPrivate ? tr("Private") : tr("Public"), repo->isPrivate ? "success" : "info");
    ui::setBadge(m_forkBadge, tr("Fork"), "neutral");
    ui::setBadge(m_archivedBadge, tr("Archived"), "warning");
    m_forkBadge->setVisible(repo->isFork);
    m_archivedBadge->setVisible(repo->isArchived);
    m_description->setText(repo->description.isEmpty() ? tr("This repository has no description.") : repo->description);
    ui::setRole(m_description, repo->description.isEmpty() ? "subtle" : "");

    m_languageValue->setText(repo->language.isEmpty() ? QStringLiteral("–") : repo->language);
    m_updatedValue->setText(repo->updatedAt.isValid() ? QLocale().toString(repo->updatedAt.toLocalTime(), QLocale::ShortFormat)
                                                      : QStringLiteral("–"));
    m_branchValue->setText(repo->defaultBranch.isEmpty() ? QStringLiteral("–") : repo->defaultBranch);
    m_sshValue->setText(repo->sshUrl);
    m_sshValue->setToolTip(repo->sshUrl);
    m_copySsh->setCopyText(repo->sshUrl);
    m_copySsh->setEnabled(!repo->sshUrl.isEmpty());

    updateCloneState();

    const bool idle = !m_busy;
    m_openWeb->setEnabled(!repo->htmlUrl.isEmpty());
    m_release->setEnabled(idle && repo->canPush);
    m_visibility->setEnabled(idle && repo->canAdmin);
    m_visibility->setText(repo->isPrivate ? tr("Make public…") : tr("Make private…"));
    m_visibility->setIcon(icons::get(repo->isPrivate ? QStringLiteral("view-visible") : QStringLiteral("view-hidden")));

    QStringList hints;
    if (!repo->canPush) {
        hints << tr("You have no write access to this repository, so you cannot publish releases here.");
    }
    if (!repo->canAdmin) {
        hints << tr("Only an administrator of the repository can change its visibility.");
    }
    m_manageHint->setText(hints.join(QLatin1Char(' ')));
    m_manageHint->setVisible(!hints.isEmpty());
}

void RepositoriesPage::updateCloneState()
{
    const RepoInfo* repo = currentRepo();
    if (repo == nullptr) {
        return;
    }
    const QString target = cloneTarget(*repo);
    const bool alreadyCloned = QFileInfo::exists(target + QStringLiteral("/.git"));
    m_cloneTargetLabel->setText(alreadyCloned ? tr("Already on this computer: %1").arg(QDir::toNativeSeparators(target))
                                              : tr("Will be cloned into: %1").arg(QDir::toNativeSeparators(target)));
    m_cloneTargetLabel->setToolTip(QDir::toNativeSeparators(target));
    if (alreadyCloned) {
        m_clone->setText(tr("Open in Local project"));
        m_clone->setIcon(icons::get(QStringLiteral("vcs-commit"), icons::Tint::OnAccent));
        m_clone->setToolTip(tr("This repository is already cloned. Open the folder to see changes and commit."));
    } else {
        m_clone->setText(tr("Clone repository"));
        m_clone->setIcon(icons::get(QStringLiteral("go-down"), icons::Tint::OnAccent));
        m_clone->setToolTip(tr("Download the repository to this computer using your SSH key"));
    }
    m_clone->setEnabled(!m_busy && !repo->sshUrl.isEmpty());
    m_changeFolder->setEnabled(!m_busy);
}

// --- actions ----------------------------------------------------------------------------------------------------------

void RepositoriesPage::changeCloneFolder()
{
    const QString start = QFileInfo(m_cloneParent).isDir() ? m_cloneParent : QDir::homePath();
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose where to clone repositories"), start,
                                                          QFileDialog::ShowDirsOnly);
    if (dir.isEmpty()) {
        return;
    }
    m_cloneParent = QDir::cleanPath(dir);
    m_ctx.settings->set(keys::kCloneParent, m_cloneParent);
    updateCloneState();
}

void RepositoriesPage::cloneSelected()
{
    const RepoInfo* found = currentRepo();
    if (found == nullptr || m_busy) {
        return;
    }
    const RepoInfo repo = *found;
    const QString target = cloneTarget(repo);

    if (QFileInfo::exists(target + QStringLiteral("/.git"))) {
        m_ctx.notifier->openLocalProject(target);
        return;
    }
    if (QFileInfo::exists(target)) {
        const QDir dir(target);
        if (!QFileInfo(target).isDir()
            || !dir.isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) {
            m_ctx.notifier->notify(Severity::Warning, tr("The folder already exists"),
                                   tr("\"%1\" already exists and is not empty. Choose another destination with "
                                      "\"Change folder…\".")
                                       .arg(QDir::toNativeSeparators(target)));
            return;
        }
    }

    m_busy = true;
    updateDetails();
    m_ctx.git->clone(repo.sshUrl, m_cloneParent, repo.name, this, [this, repo, target](const ProcessResult& result) {
        m_busy = false;
        if (!result.succeeded) {
            FixContext context;
            context.repoPath = m_cloneParent;
            m_ctx.fixes->report(tr("Cloning"), result.combinedOutput(), context);
            updateDetails();
            return;
        }
        Notice notice;
        notice.severity = Severity::Success;
        notice.title = tr("The repository was cloned");
        notice.message = QDir::toNativeSeparators(target);
        notice.actionLabel = tr("Open in Local project");
        notice.action = [this, target] { m_ctx.notifier->openLocalProject(target); };
        m_ctx.notifier->post(notice);
        updateDetails();
    });
}

void RepositoriesPage::openOnGitHub()
{
    const RepoInfo* repo = currentRepo();
    if (repo == nullptr || repo->htmlUrl.isEmpty()) {
        return;
    }
    if (!ui::openInBrowser(repo->htmlUrl)) {
        m_ctx.notifier->notify(Severity::Warning, tr("Cannot open the browser"), repo->htmlUrl);
    }
}

void RepositoriesPage::publishRelease()
{
    const RepoInfo* repo = currentRepo();
    if (repo == nullptr || m_busy) {
        return;
    }
    auto* dialog = new ReleaseDialog(m_ctx, *repo, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->open();
}

void RepositoriesPage::toggleVisibility()
{
    const RepoInfo* found = currentRepo();
    if (found == nullptr || m_busy) {
        return;
    }
    const RepoInfo repo = *found;
    const bool makePrivate = !repo.isPrivate;

    QMessageBox box(QMessageBox::Warning,
                    makePrivate ? tr("Make the repository private?") : tr("Make the repository public?"),
                    makePrivate
                        ? tr("\"%1\" will be visible only to you and the people you invited. It will disappear for "
                             "everyone else.")
                              .arg(repo.fullName())
                        : tr("Everyone on the internet will be able to see \"%1\": all its files and its whole "
                             "history. Make sure there are no passwords, keys or tokens in it.")
                              .arg(repo.fullName()),
                    QMessageBox::NoButton, this);
    QPushButton* confirm = box.addButton(makePrivate ? tr("Make private") : tr("Make public"), QMessageBox::AcceptRole);
    QPushButton* cancel = box.addButton(tr("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.exec();
    if (box.clickedButton() != confirm) {
        return;
    }

    m_busy = true;
    updateDetails();
    m_ctx.github->setRepositoryPrivate(
        repo.owner, repo.name, makePrivate, this, [this, repo, makePrivate](const ApiResult<RepoInfo>& result) {
            m_busy = false;
            if (!result.ok) {
                m_ctx.fixes->report(tr("Changing the visibility"), result.error.summary());
                updateDetails();
                return;
            }
            RepoInfo updated = result.value;
            if (updated.id == 0) {
                updated = repo;
                updated.isPrivate = makePrivate;
            }
            m_model.replaceRepository(updated);
            m_ctx.notifier->notify(Severity::Success,
                                   makePrivate ? tr("The repository is now private") : tr("The repository is now public"),
                                   repo.fullName());
            updateListState();
            updateStatusText();
            updateDetails();
        });
}

// --- translations -----------------------------------------------------------------------------------------------------

void RepositoriesPage::updateIcons()
{
    m_noTokenIcon->setPixmap(icons::get(QStringLiteral("user-identity")).pixmap(QSize(56, 56)));
    m_errorIcon->setPixmap(ui::severityPixmap(Severity::Error, QSize(48, 48), palette()));
}

void RepositoriesPage::changeEvent(QEvent* event)
{
    PageBase::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        updateIcons();
        m_model.retranslate();   // colours of the text roles are computed from the palette
    }
}

void RepositoriesPage::retranslateUi()
{
    m_title->setText(tr("My repositories"));
    m_subtitle->setText(tr("All the repositories of your GitHub account. Clone one with a single click, publish a "
                           "release with files or change who can see it."));

    m_noTokenTitle->setText(tr("Connect your GitHub account"));
    m_noTokenText->setText(tr("To list your repositories RepoLift needs your personal access token. It is stored in "
                              "KWallet, never in a plain file."));
    m_noTokenButton->setText(tr("Add token…"));
    m_retry->setText(tr("Try again"));
    m_errorToken->setText(tr("Open token settings"));
    updateIcons();
    updateErrorTexts();

    m_search->setPlaceholderText(tr("Search by name, description or language…"));
    m_search->setToolTip(tr("Type part of a name or a word from the description (Ctrl+F)"));
    const QStringList filters{tr("All repositories"), tr("Public"),   tr("Private"),
                              tr("Forks"),            tr("Archived"), tr("I can push to")};
    for (int index = 0; index < m_filter->count() && index < filters.size(); ++index) {
        m_filter->setItemText(index, filters.at(index));
    }
    m_filter->setToolTip(tr("Show only some of the repositories"));
    m_refresh->setText(tr("Refresh"));
    m_refresh->setToolTip(tr("Download the list of repositories again (F5)"));
    m_model.retranslate();

    m_detailPlaceholder->setText(tr("Select a repository to see its details and actions."));
    m_languageKey->setText(tr("Language"));
    m_updatedKey->setText(tr("Updated"));
    m_branchKey->setText(tr("Default branch"));
    m_sshKey->setText(tr("SSH address"));
    m_copySsh->setIdleText(tr("Copy"));
    m_copySsh->setToolTip(tr("Copy the SSH address of the repository"));
    m_cloneHeading->setText(tr("On this computer"));
    m_changeFolder->setText(tr("Change folder…"));
    m_changeFolder->setToolTip(tr("Choose the folder where repositories are cloned"));
    m_manageHeading->setText(tr("Manage"));
    m_openWeb->setText(tr("Open on GitHub"));
    m_openWeb->setToolTip(tr("Open the repository page in your web browser"));
    m_release->setText(tr("Publish release…"));
    m_release->setToolTip(tr("Create a release with a tag and upload files such as binaries or packages"));

    updateListState();
    updateStatusText();
    updateDetails();
}

} // namespace rl
