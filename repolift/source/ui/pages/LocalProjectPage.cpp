/*
 * RepoLift — "Local project" page implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/pages/LocalProjectPage.hpp"

#include "core/ActivityLog.hpp"
#include "core/Async.hpp"
#include "core/FixExecutor.hpp"
#include "core/GitHubUrl.hpp"
#include "core/GitService.hpp"
#include "core/IconProvider.hpp"
#include "core/Settings.hpp"
#include "core/Templates.hpp"
#include "core/Theme.hpp"
#include "core/Workflow.hpp"
#include "ui/UiHelpers.hpp"
#include "ui/dialogs/PreflightDialog.hpp"
#include "ui/widgets/DiffView.hpp"
#include "ui/widgets/ElidedLabel.hpp"
#include "ui/widgets/FlowLayout.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGuiApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSaveFile>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QTreeView>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace rl {

namespace {

constexpr int kHistoryLimit = 60;
constexpr int kAutoRefreshMinMs = 3000;

/// Wraps a view in a scroll area: a small window scrolls it instead of squeezing the widgets.
QScrollArea* scrollable(QWidget* content, QWidget* parent)
{
    auto* area = new QScrollArea(parent);
    area->setObjectName(QStringLiteral("PageScroll"));
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setWidget(content);
    return area;
}

bool isValidBranchName(const QString& name)
{
    if (name.isEmpty() || name == QLatin1String("@") || name.startsWith(QLatin1Char('-'))
        || name.startsWith(QLatin1Char('.')) || name.startsWith(QLatin1Char('/')) || name.endsWith(QLatin1Char('/'))
        || name.endsWith(QLatin1Char('.')) || name.endsWith(QLatin1String(".lock")) || name.contains(QLatin1String(".."))
        || name.contains(QLatin1String("//")) || name.contains(QLatin1String("/.")) || name.contains(QLatin1String("@{"))) {
        return false;
    }
    static const QRegularExpression pattern(QStringLiteral(R"(^[^\s~^:?*\[\\]+$)"));
    return pattern.match(name).hasMatch();
}

/// Blocking (worker thread): adds the rules to <root>/.gitignore. Returns an error text, empty on success.
QString appendRulesToGitignore(const QString& root, const QStringList& rules)
{
    const QString path = QDir(root).filePath(QStringLiteral(".gitignore"));
    QString existing;
    if (QFileInfo::exists(path)) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            return file.errorString();
        }
        existing = QString::fromUtf8(file.readAll());
    }
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) {
        return out.errorString();
    }
    out.write(templates::appendIgnoreRules(existing, rules).toUtf8());
    if (!out.commit()) {
        return out.errorString();
    }
    return QString();
}

} // namespace

LocalProjectPage::LocalProjectPage(const AppContext& context, QWidget* parent)
    : PageBase(context, parent)
{
    setAcceptDrops(true);
    m_changesModel.setColumnCount(2);
    buildUi();

    connect(m_emptyChoose, &QPushButton::clicked, this, &LocalProjectPage::chooseFolder);
    connect(m_emptyCreate, &QPushButton::clicked, this, [this] { m_ctx.notifier->openNewProject(m_emptyFolder); });
    connect(m_browse, &QPushButton::clicked, this, &LocalProjectPage::chooseFolder);
    connect(m_reload, &QPushButton::clicked, this, &LocalProjectPage::reload);
    connect(m_folderCombo, &QComboBox::activated, this,
            [this](int index) { openProject(m_folderCombo->itemText(index)); });
    connect(m_branchCombo, &QComboBox::activated, this,
            [this](int index) { switchToBranch(m_branchCombo->itemText(index)); });
    connect(m_newBranch, &QPushButton::clicked, this, &LocalProjectPage::createBranchInteractive);
    connect(m_pull, &QPushButton::clicked, this, &LocalProjectPage::pullChanges);
    connect(m_openWeb, &QPushButton::clicked, this, &LocalProjectPage::openOnGitHub);
    connect(m_httpsFix, &QPushButton::clicked, this,
            [this] { m_ctx.fixes->execute(FixKind::SwitchRemoteToSsh, fixContext()); });

    connect(m_selectAll, &QCheckBox::clicked, this, [this] {
        const int total = m_changesModel.rowCount();
        setAllChecked(checkedPaths().size() < total);
    });
    connect(&m_changesModel, &QStandardItemModel::itemChanged, this, [this](QStandardItem* item) {
        if (m_bulk || item->column() != ColumnFile) {
            return;
        }
        m_checked.insert(item->data(PathRole).toString(), item->checkState() == Qt::Checked);
        updateSelectionSummary();
        updateControls();
    });
    connect(m_changesView->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
            [this](const QModelIndex& current, const QModelIndex&) {
                const QStandardItem* item = current.isValid() ? m_changesModel.item(current.row(), ColumnFile) : nullptr;
                showDiffFor(item != nullptr ? item->data(PathRole).toString() : QString());
            });
    connect(m_message, &QPlainTextEdit::textChanged, this, [this] {
        if (m_message->property("invalid").toBool()) {
            m_message->setProperty("invalid", false);
            ui::repolish(m_message);
        }
        updateControls();
    });
    connect(m_commitPush, &QPushButton::clicked, this, [this] { startCommit(true); });
    connect(m_commitOnly, &QPushButton::clicked, this, [this] { startCommit(false); });
    connect(m_history, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        QGuiApplication::clipboard()->setText(item->data(0, Qt::UserRole).toString());
        m_ctx.notifier->status(tr("Commit hash copied: %1").arg(item->text(0)));
    });
    connect(m_split, &QSplitter::splitterMoved, this,
            [this] { m_ctx.settings->set(keys::kLocalSplitter, m_split->saveState()); });
    connect(m_rightSplit, &QSplitter::splitterMoved, this,
            [this] { m_ctx.settings->set(keys::kLocalRightSplitter, m_rightSplit->saveState()); });

    auto* browse = new QShortcut(QKeySequence::Open, this);
    connect(browse, &QShortcut::activated, this, &LocalProjectPage::chooseFolder);
    auto* commitAndPush = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return), this);
    connect(commitAndPush, &QShortcut::activated, this, [this] {
        if (m_commitPush->isEnabled()) {
            startCommit(true);
        }
    });
    auto* commitOnly = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Return), this);
    connect(commitOnly, &QShortcut::activated, this, [this] {
        if (m_commitOnly->isEnabled()) {
            startCommit(false);
        }
    });

    loadRecent();
    showEmptyState(EmptyKind::NoProject, QString());
    retranslateUi();
}

// --- construction ----------------------------------------------------------------------------------------------

void LocalProjectPage::buildUi()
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
    m_stack->addWidget(buildEmptyPage());
    m_stack->addWidget(buildMainPage());
    root->addWidget(m_stack, 1);
}

QWidget* LocalProjectPage::buildEmptyPage()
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
    m_emptyIcon = new QLabel(card);
    m_emptyIcon->setAlignment(Qt::AlignCenter);
    m_emptyTitle = ui::makeLabel({}, "heading", card);
    m_emptyTitle->setAlignment(Qt::AlignCenter);
    m_emptyTitle->setWordWrap(true);
    m_emptyText = ui::makeWrappedLabel({}, "subtle", card);
    m_emptyText->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    auto* buttons = new QHBoxLayout();
    buttons->addStretch(1);
    m_emptyChoose = new QPushButton(card);
    ui::setRole(m_emptyChoose, "primary");
    m_emptyCreate = new QPushButton(card);
    buttons->addWidget(m_emptyChoose);
    buttons->addWidget(m_emptyCreate);
    buttons->addStretch(1);
    cardLayout->addWidget(m_emptyIcon);
    cardLayout->addWidget(m_emptyTitle);
    cardLayout->addWidget(m_emptyText);
    cardLayout->addSpacing(6);
    cardLayout->addLayout(buttons);

    layout->addWidget(card, 0, Qt::AlignHCenter);
    layout->addStretch(2);
    return page;
}

QWidget* LocalProjectPage::buildMainPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 14, 0);
    layout->setSpacing(12);

    // --- project / branch card ------------------------------------------------------------------------------
    QFrame* topCard = ui::makeCard(page);
    auto* top = new QGridLayout(topCard);
    top->setContentsMargins(16, 12, 16, 12);
    top->setHorizontalSpacing(10);
    top->setVerticalSpacing(10);
    m_folderLabel = new QLabel(topCard);
    m_folderCombo = new QComboBox(topCard);
    m_folderCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_folderCombo->setMinimumContentsLength(24);
    m_browse = new QPushButton(topCard);
    m_browse->setIcon(icons::get(QStringLiteral("document-open")));
    m_reload = new QPushButton(topCard);
    m_reload->setIcon(icons::get(QStringLiteral("view-refresh")));
    top->addWidget(m_folderLabel, 0, 0);
    top->addWidget(m_folderCombo, 0, 1);
    top->addWidget(m_browse, 0, 2);
    top->addWidget(m_reload, 0, 3);

    m_branchLabel = new QLabel(topCard);
    m_branchCombo = new QComboBox(topCard);
    m_branchCombo->setMinimumWidth(170);
    m_newBranch = new QPushButton(topCard);
    m_newBranch->setIcon(icons::get(QStringLiteral("list-add")));
    m_syncBadge = ui::makeBadge({}, "neutral", topCard);
    m_remoteCaption = ui::makeLabel({}, "hint", topCard);
    m_remoteLabel = new ElidedLabel(topCard);
    ui::setRole(m_remoteLabel, "hint");
    m_pull = new QPushButton(topCard);
    m_pull->setIcon(icons::get(QStringLiteral("go-down")));
    m_openWeb = new QPushButton(topCard);
    m_openWeb->setIcon(icons::get(QStringLiteral("internet-web-browser")));
    auto* branchRow = new FlowLayout(10, 8);   // wraps when the window is narrow
    branchRow->addWidget(m_branchCombo);
    branchRow->addWidget(m_newBranch);
    branchRow->addWidget(m_syncBadge);
    branchRow->addWidget(m_pull);
    branchRow->addWidget(m_openWeb);
    top->addWidget(m_branchLabel, 1, 0, Qt::AlignTop);
    top->addLayout(branchRow, 1, 1, 1, 3);
    top->addWidget(m_remoteCaption, 2, 0);
    top->addWidget(m_remoteLabel, 2, 1, 1, 3);
    top->setColumnStretch(1, 1);
    layout->addWidget(topCard);

    // --- HTTPS remote warning -----------------------------------------------------------------------------------
    m_httpsWarning = new QFrame(page);
    m_httpsWarning->setObjectName(QStringLiteral("InlineNotice"));
    m_httpsWarning->setProperty("severity", QStringLiteral("warning"));
    auto* warningLayout = new QHBoxLayout(m_httpsWarning);
    warningLayout->setContentsMargins(16, 10, 16, 10);
    warningLayout->setSpacing(12);
    m_httpsIcon = new QLabel(m_httpsWarning);
    m_httpsIcon->setFixedSize(24, 24);
    auto* warningText = new QVBoxLayout();
    warningText->setSpacing(2);
    m_httpsTitle = ui::makeLabel({}, "heading", m_httpsWarning);
    m_httpsText = ui::makeWrappedLabel({}, nullptr, m_httpsWarning);
    warningText->addWidget(m_httpsTitle);
    warningText->addWidget(m_httpsText);
    m_httpsFix = new QPushButton(m_httpsWarning);
    warningLayout->addWidget(m_httpsIcon, 0, Qt::AlignTop);
    warningLayout->addLayout(warningText, 1);
    warningLayout->addWidget(m_httpsFix, 0, Qt::AlignVCenter);
    m_httpsWarning->hide();
    layout->addWidget(m_httpsWarning);

    // --- splitter: changes + commit | diff + history ------------------------------------------------------------------
    m_split = new QSplitter(Qt::Horizontal, page);
    m_split->setChildrenCollapsible(false);

    auto* left = new QWidget(m_split);
    auto* leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 6, 0);
    leftLayout->setSpacing(8);
    auto* changesHeader = new QHBoxLayout();
    m_changesHeading = ui::makeLabel({}, "heading", left);
    m_selectionLabel = ui::makeLabel({}, "hint", left);
    changesHeader->addWidget(m_changesHeading);
    changesHeader->addStretch(1);
    changesHeader->addWidget(m_selectionLabel);
    leftLayout->addLayout(changesHeader);
    m_selectAll = new QCheckBox(left);
    m_selectAll->setTristate(true);
    leftLayout->addWidget(m_selectAll);

    m_changesStack = new QStackedWidget(left);
    m_changesView = new QTreeView(m_changesStack);
    m_changesView->setModel(&m_changesModel);
    m_changesView->setRootIsDecorated(false);
    m_changesView->setUniformRowHeights(true);
    m_changesView->setAlternatingRowColors(true);
    m_changesView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_changesView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_changesView->setTextElideMode(Qt::ElideMiddle);
    m_changesView->header()->setStretchLastSection(false);
    m_changesView->header()->setSectionResizeMode(ColumnFile, QHeaderView::Stretch);
    m_changesView->header()->setSectionResizeMode(ColumnStatus, QHeaderView::ResizeToContents);
    m_noChanges = ui::makeWrappedLabel({}, "subtle", m_changesStack);
    m_noChanges->setAlignment(Qt::AlignCenter);
    m_changesStack->addWidget(m_changesView);
    m_changesStack->addWidget(m_noChanges);
    m_changesStack->setMinimumHeight(140);
    leftLayout->addWidget(m_changesStack, 1);

    m_messageLabel = new QLabel(left);
    m_message = new QPlainTextEdit(left);
    m_message->setTabChangesFocus(true);
    m_message->setMinimumHeight(64);
    m_message->setMaximumHeight(110);
    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(10);
    m_commitOnly = new QPushButton(left);
    m_commitOnly->setIcon(icons::get(QStringLiteral("vcs-commit")));
    m_commitPush = new QPushButton(left);
    ui::setRole(m_commitPush, "primary");
    m_commitPush->setIcon(icons::get(QStringLiteral("go-up"), icons::Tint::OnAccent));
    buttons->addWidget(m_commitOnly);
    buttons->addStretch(1);
    buttons->addWidget(m_commitPush);
    m_commitHint = ui::makeWrappedLabel({}, "hint", left);
    leftLayout->addWidget(m_messageLabel);
    leftLayout->addWidget(m_message);
    leftLayout->addLayout(buttons);
    leftLayout->addWidget(m_commitHint);

    m_rightSplit = new QSplitter(Qt::Vertical, m_split);
    m_rightSplit->setChildrenCollapsible(false);
    auto* diffPane = new QWidget(m_rightSplit);
    auto* diffLayout = new QVBoxLayout(diffPane);
    diffLayout->setContentsMargins(6, 0, 0, 0);
    diffLayout->setSpacing(8);
    auto* diffHeader = new QHBoxLayout();
    m_diffHeading = ui::makeLabel({}, "heading", diffPane);
    m_diffFile = new ElidedLabel(diffPane);
    ui::setRole(m_diffFile, "hint");
    diffHeader->addWidget(m_diffHeading);
    diffHeader->addWidget(m_diffFile, 1);
    m_diff = new DiffView(diffPane);
    diffLayout->addLayout(diffHeader);
    diffLayout->addWidget(m_diff, 1);

    auto* historyPane = new QWidget(m_rightSplit);
    auto* historyLayout = new QVBoxLayout(historyPane);
    historyLayout->setContentsMargins(6, 0, 0, 0);
    historyLayout->setSpacing(8);
    m_historyHeading = ui::makeLabel({}, "heading", historyPane);
    m_history = new QTreeWidget(historyPane);
    m_history->setColumnCount(4);
    m_history->setRootIsDecorated(false);
    m_history->setUniformRowHeights(true);
    m_history->setAlternatingRowColors(true);
    m_history->setSelectionMode(QAbstractItemView::SingleSelection);
    m_history->header()->setStretchLastSection(false);
    m_history->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_history->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_history->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_history->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    historyLayout->addWidget(m_historyHeading);
    historyLayout->addWidget(m_history, 1);

    m_rightSplit->addWidget(diffPane);
    m_rightSplit->addWidget(historyPane);
    m_rightSplit->setStretchFactor(0, 3);
    m_rightSplit->setStretchFactor(1, 2);
    m_split->addWidget(left);
    m_split->addWidget(m_rightSplit);
    m_split->setStretchFactor(0, 5);
    m_split->setStretchFactor(1, 6);
    m_split->setSizes({440, 560});
    m_split->restoreState(m_ctx.settings->get<QByteArray>(keys::kLocalSplitter));
    m_rightSplit->restoreState(m_ctx.settings->get<QByteArray>(keys::kLocalRightSplitter));
    // Project and branch stay in view; only the changes / diff area scrolls when the window is low.
    layout->addWidget(scrollable(m_split, page), 1);
    return page;
}

// --- empty state ------------------------------------------------------------------------------------------------------

void LocalProjectPage::showEmptyState(EmptyKind kind, const QString& folder)
{
    m_emptyKind = kind;
    m_emptyFolder = folder;
    updateEmptyTexts();
    m_stack->setCurrentIndex(0);
}

void LocalProjectPage::updateEmptyTexts()
{
    const QString name = QDir::toNativeSeparators(m_emptyFolder);
    m_emptyIcon->setPixmap(icons::get(QStringLiteral("folder-open")).pixmap(QSize(56, 56)));
    switch (m_emptyKind) {
    case EmptyKind::NoProject:
        m_emptyTitle->setText(tr("Open a project"));
        m_emptyText->setText(tr("Choose a folder that already contains a git repository, or drop the folder onto this "
                                "window. You will see its changes, can commit them and send them to GitHub."));
        m_emptyCreate->hide();
        break;
    case EmptyKind::NotRepository:
        m_emptyTitle->setText(tr("This folder is not a git repository yet"));
        m_emptyText->setText(tr("\"%1\" has no git history. Use \"New project\" to create the repository on GitHub and "
                                "send the files for the first time.")
                                 .arg(name));
        m_emptyCreate->show();
        break;
    case EmptyKind::Failed:
        m_emptyTitle->setText(tr("The project cannot be opened"));
        m_emptyText->setText(tr("Git could not read \"%1\". The reason is shown in the message at the top of the "
                                "window.")
                                 .arg(name));
        m_emptyCreate->hide();
        break;
    }
    m_emptyChoose->setText(tr("Choose folder…"));
    m_emptyCreate->setText(tr("Create a repository for this folder"));
}

// --- opening a project -------------------------------------------------------------------------------------------------

void LocalProjectPage::loadRecent()
{
    const QSignalBlocker blocker(m_folderCombo);
    m_folderCombo->clear();
    const QStringList recent = m_ctx.settings->get<QStringList>(keys::kRecentProjects);
    for (const QString& path : recent) {
        if (QFileInfo(path).isDir()) {
            m_folderCombo->addItem(path);
            m_folderCombo->setItemData(m_folderCombo->count() - 1, QDir::toNativeSeparators(path), Qt::ToolTipRole);
        }
    }
    const int index = m_folderCombo->findText(m_root);
    m_folderCombo->setCurrentIndex(index);
}

void LocalProjectPage::chooseFolder()
{
    if (m_busy) {
        return;
    }
    const QString start = !m_root.isEmpty() ? QFileInfo(m_root).absolutePath() : QDir::homePath();
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose the project folder"), start,
                                                          QFileDialog::ShowDirsOnly);
    if (!dir.isEmpty()) {
        openProject(dir);
    }
}

void LocalProjectPage::openProject(const QString& folder)
{
    if (m_busy) {
        m_ctx.notifier->status(tr("Wait until the current operation is finished."));
        return;
    }
    const QFileInfo info(folder);
    if (!info.exists() || !info.isDir()) {
        m_ctx.notifier->notify(Severity::Warning, tr("This is not a folder"),
                               tr("Choose the folder that contains your project."));
        return;
    }
    resolveRepository(QDir::cleanPath(info.absoluteFilePath()));
}

void LocalProjectPage::resolveRepository(const QString& folder)
{
    const int token = ++m_reloadToken;
    m_ctx.git->topLevel(folder, this, [this, folder, token](const QString& root) {
        if (token != m_reloadToken) {
            return;
        }
        if (!root.isEmpty()) {
            adoptRoot(QDir::cleanPath(root));
            return;
        }
        // Either "not a repository" or git refused to read it (for example "dubious ownership"): ask
        // for the status to learn which one it is.
        m_ctx.git->status(folder, this, [this, folder, token](bool ok, const RepoStatus&, const QString& error) {
            if (token != m_reloadToken) {
                return;
            }
            if (ok) {
                adoptRoot(folder);
                return;
            }
            const bool notRepository = error.contains(QLatin1String("not a git repository"), Qt::CaseInsensitive);
            if (!notRepository) {
                FixContext context;
                context.repoPath = folder;
                context.refresh = [this, folder] { resolveRepository(folder); };
                m_ctx.fixes->report(tr("Opening the project"), error, context);
            }
            m_root.clear();
            m_status = RepoStatus{};
            showEmptyState(notRepository ? EmptyKind::NotRepository : EmptyKind::Failed, folder);
            updateControls();
        });
    });
}

void LocalProjectPage::adoptRoot(const QString& root)
{
    if (root != m_root) {
        m_checked.clear();
        m_selectedPath.clear();
        m_message->clear();
        m_status = RepoStatus{};
        m_remoteUrl.clear();
        m_repoRef.reset();
        populateChanges();
        populateHistory({});
    }
    m_root = root;
    m_ctx.settings->set(keys::kLocalProject, root);
    m_ctx.settings->pushRecent(keys::kRecentProjects, root, 10);
    loadRecent();
    m_stack->setCurrentIndex(1);
    reload();
}

void LocalProjectPage::onActivated()
{
    if (!m_restored) {
        m_restored = true;
        const QString saved = m_ctx.settings->get<QString>(keys::kLocalProject, QString());
        if (m_root.isEmpty() && !saved.isEmpty() && QFileInfo(saved).isDir()) {
            resolveRepository(saved);
            return;
        }
    }
    if (!m_root.isEmpty() && (!m_lastReload.isValid() || m_lastReload.elapsed() > 1000)) {
        reload();
    }
}

void LocalProjectPage::refresh()
{
    if (!m_root.isEmpty()) {
        reload();
    } else if (!m_emptyFolder.isEmpty()) {
        resolveRepository(m_emptyFolder);
    }
}

bool LocalProjectPage::event(QEvent* event)
{
    // Coming back from the editor: show the changes made meanwhile.
    if (event->type() == QEvent::WindowActivate && !m_root.isEmpty() && !m_busy
        && (!m_lastReload.isValid() || m_lastReload.elapsed() > kAutoRefreshMinMs)) {
        QTimer::singleShot(0, this, &LocalProjectPage::reload);
    }
    return PageBase::event(event);
}

void LocalProjectPage::changeEvent(QEvent* event)
{
    PageBase::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        applyChangeColors();
        m_httpsIcon->setPixmap(ui::severityPixmap(Severity::Warning, QSize(24, 24), palette()));
        m_emptyIcon->setPixmap(icons::get(QStringLiteral("folder-open")).pixmap(QSize(56, 56)));
    }
}

void LocalProjectPage::dragEnterEvent(QDragEnterEvent* event)
{
    if (!m_busy && event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void LocalProjectPage::dropEvent(QDropEvent* event)
{
    const QList<QUrl> urls = event->mimeData()->urls();
    for (const QUrl& url : urls) {
        if (url.isLocalFile() && QFileInfo(url.toLocalFile()).isDir()) {
            event->acceptProposedAction();
            openProject(url.toLocalFile());
            return;
        }
    }
    m_ctx.notifier->status(tr("Please drop a folder, not a file."));
    event->ignore();
}

// --- loading the repository state ------------------------------------------------------------------------------

void LocalProjectPage::reload()
{
    if (m_root.isEmpty() || m_busy) {
        return;
    }
    const int token = ++m_reloadToken;
    m_loading = true;
    m_lastReload.restart();
    m_ctx.git->status(m_root, this, [this, token](bool ok, const RepoStatus& status, const QString& error) {
        if (token != m_reloadToken) {
            return;
        }
        m_loading = false;
        if (!ok) {
            m_ctx.fixes->report(tr("Reading the repository"), error, fixContext());
            if (!QFileInfo(m_root).isDir()) {
                const QString lost = m_root;
                m_root.clear();
                showEmptyState(EmptyKind::Failed, lost);
            }
            return;
        }
        applyStatus(status);

        m_ctx.git->branches(m_root, this, [this, token](const QStringList& names) {
            if (token != m_reloadToken) {
                return;
            }
            const QSignalBlocker blocker(m_branchCombo);
            m_branchCombo->clear();
            QStringList sorted = names;
            sorted.sort(Qt::CaseInsensitive);
            m_branchCombo->addItems(sorted);
            QString current = m_status.branch;
            if (m_status.detached) {
                current = tr("(detached HEAD)");
            }
            int index = m_branchCombo->findText(current);
            if (index < 0 && !current.isEmpty()) {   // an unborn branch is not listed by git yet
                m_branchCombo->addItem(current);
                index = m_branchCombo->count() - 1;
            }
            m_branchCombo->setCurrentIndex(index);
        });
        m_ctx.git->log(m_root, kHistoryLimit, this, [this, token](const QList<CommitInfo>& commits) {
            if (token == m_reloadToken) {
                populateHistory(commits);
            }
        });
        m_ctx.git->remoteUrl(m_root, QStringLiteral("origin"), this, [this, token](const QString& url) {
            if (token == m_reloadToken) {
                updateRemote(url);
            }
        });
    });
}

void LocalProjectPage::applyStatus(const RepoStatus& status)
{
    m_status = status;
    m_status.root = m_root;
    populateChanges();
    updateSyncBadge();
    updateControls();
}

QString LocalProjectPage::kindLabel(ChangeKind kind) const
{
    switch (kind) {
    case ChangeKind::Modified: return tr("Modified");
    case ChangeKind::Added: return tr("Added");
    case ChangeKind::Deleted: return tr("Deleted");
    case ChangeKind::Renamed: return tr("Renamed");
    case ChangeKind::Copied: return tr("Copied");
    case ChangeKind::TypeChanged: return tr("Type changed");
    case ChangeKind::Untracked: return tr("New");
    case ChangeKind::Conflicted: return tr("Conflict");
    }
    return tr("Modified");
}

QColor LocalProjectPage::kindColor(ChangeKind kind) const
{
    switch (kind) {
    case ChangeKind::Added:
    case ChangeKind::Untracked:
        return theme::success(palette());
    case ChangeKind::Modified:
        return theme::warning(palette());
    case ChangeKind::Deleted:
    case ChangeKind::Conflicted:
        return theme::danger(palette());
    case ChangeKind::Renamed:
    case ChangeKind::Copied:
    case ChangeKind::TypeChanged:
        break;
    }
    return theme::accent(palette());
}

const FileChange* LocalProjectPage::changeFor(const QString& path) const
{
    for (const FileChange& change : m_status.changes) {
        if (change.path == path) {
            return &change;
        }
    }
    return nullptr;
}

void LocalProjectPage::populateChanges()
{
    const QString previous = m_selectedPath;
    m_changesModel.removeRows(0, m_changesModel.rowCount());
    for (const FileChange& change : m_status.changes) {
        const bool sensitive =
            change.kind != ChangeKind::Deleted && scanner::classifySensitive(change.path) != SensitiveKind::None;
        bool checked = !sensitive;   // secrets are never ticked by default
        const auto remembered = m_checked.constFind(change.path);
        if (remembered != m_checked.constEnd()) {
            checked = remembered.value();
        }

        auto* fileItem = new QStandardItem(change.originalPath.isEmpty()
                                               ? change.path
                                               : change.originalPath + QStringLiteral(" → ") + change.path);
        fileItem->setEditable(false);
        fileItem->setCheckable(true);
        fileItem->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
        fileItem->setData(change.path, PathRole);
        fileItem->setData(static_cast<int>(change.kind), KindRole);
        fileItem->setToolTip(change.path);
        if (sensitive) {
            fileItem->setIcon(icons::get(QStringLiteral("dialog-warning")));
        }
        auto* statusItem = new QStandardItem();
        statusItem->setEditable(false);
        statusItem->setData(static_cast<int>(change.kind), KindRole);
        m_changesModel.appendRow({fileItem, statusItem});
    }
    m_changesModel.sort(ColumnFile, Qt::AscendingOrder);
    applyChangeColors();

    const bool empty = m_changesModel.rowCount() == 0;
    m_changesStack->setCurrentIndex(empty ? 1 : 0);

    // Keep the selection on the same file when it is still there.
    int row = 0;
    for (int index = 0; index < m_changesModel.rowCount(); ++index) {
        if (m_changesModel.item(index, ColumnFile)->data(PathRole).toString() == previous) {
            row = index;
            break;
        }
    }
    if (!empty) {
        m_changesView->setCurrentIndex(m_changesModel.index(row, ColumnFile));
    } else {
        showDiffFor(QString());
    }
    updateSelectionSummary();
}

void LocalProjectPage::applyChangeColors()
{
    for (int row = 0; row < m_changesModel.rowCount(); ++row) {
        QStandardItem* statusItem = m_changesModel.item(row, ColumnStatus);
        if (statusItem == nullptr) {
            continue;
        }
        const auto kind = static_cast<ChangeKind>(statusItem->data(KindRole).toInt());
        statusItem->setText(kindLabel(kind));
        statusItem->setForeground(QBrush(kindColor(kind)));
        QStandardItem* fileItem = m_changesModel.item(row, ColumnFile);
        if (fileItem != nullptr && scanner::classifySensitive(fileItem->data(PathRole).toString()) != SensitiveKind::None
            && kind != ChangeKind::Deleted) {
            fileItem->setToolTip(tr("%1\nThis file looks like a secret (password, key or token), so it is not ticked "
                                    "by default.")
                                     .arg(fileItem->data(PathRole).toString()));
        }
    }
}

QStringList LocalProjectPage::checkedPaths() const
{
    QStringList paths;
    for (int row = 0; row < m_changesModel.rowCount(); ++row) {
        const QStandardItem* item = m_changesModel.item(row, ColumnFile);
        if (item != nullptr && item->checkState() == Qt::Checked) {
            paths << item->data(PathRole).toString();
        }
    }
    return paths;
}

QStringList LocalProjectPage::renameOriginals(const QStringList& newPaths) const
{
    QStringList originals;
    for (const QString& path : newPaths) {
        const FileChange* change = changeFor(path);
        if (change != nullptr && !change->originalPath.isEmpty()) {
            originals << change->originalPath;
        }
    }
    return originals;
}

void LocalProjectPage::setAllChecked(bool checked)
{
    m_bulk = true;
    for (int row = 0; row < m_changesModel.rowCount(); ++row) {
        QStandardItem* item = m_changesModel.item(row, ColumnFile);
        if (item != nullptr) {
            item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
            m_checked.insert(item->data(PathRole).toString(), checked);
        }
    }
    m_bulk = false;
    updateSelectionSummary();
    updateControls();
}

void LocalProjectPage::updateSelectionSummary()
{
    const int total = m_changesModel.rowCount();
    const int checked = static_cast<int>(checkedPaths().size());
    m_selectionLabel->setText(total == 0 ? QString() : tr("Selected: %1 of %2").arg(checked).arg(total));
    const QSignalBlocker blocker(m_selectAll);
    m_selectAll->setEnabled(total > 0 && !m_busy);
    m_selectAll->setCheckState(total == 0 || checked == 0 ? Qt::Unchecked
                                                          : (checked == total ? Qt::Checked : Qt::PartiallyChecked));
}

void LocalProjectPage::showDiffFor(const QString& path)
{
    m_selectedPath = path;
    const int token = ++m_diffToken;
    const FileChange* found = changeFor(path);
    if (found == nullptr) {
        m_diffFile->clear();
        m_diffFile->setToolTip(QString());
        m_diff->setDiffText(QString());
        return;
    }
    const FileChange change = *found;
    const QString shownPath = change.originalPath.isEmpty()
                                  ? change.path
                                  : change.originalPath + QStringLiteral(" → ") + change.path;
    m_diffFile->setText(shownPath);
    m_diffFile->setToolTip(shownPath);
    m_ctx.git->diff(m_root, change, m_status.hasCommits, this, [this, token](const QString& text) {
        if (token != m_diffToken) {
            return;
        }
        m_diff->setDiffText(text.trimmed().isEmpty() ? tr("(There are no text differences to show for this file.)")
                                                     : text);
    });
}

void LocalProjectPage::populateHistory(const QList<CommitInfo>& commits)
{
    m_history->clear();
    for (const CommitInfo& commit : commits) {
        auto* item = new QTreeWidgetItem(m_history, {commit.shortHash, commit.subject, commit.author, commit.date});
        item->setData(0, Qt::UserRole, commit.hash);
        item->setToolTip(0, tr("%1\nDouble-click to copy the full hash.").arg(commit.hash));
        item->setToolTip(1, commit.subject);
    }
}

void LocalProjectPage::updateRemote(const QString& url)
{
    m_remoteUrl = url;
    m_repoRef = parseGitHubRemote(url);
    const bool https = !url.isEmpty() && isHttpsRemote(url) && m_repoRef.has_value();
    m_httpsWarning->setVisible(https);
    if (m_repoRef) {
        m_remoteLabel->setText(m_repoRef->fullName());
        m_remoteLabel->setToolTip(url);
    } else if (url.isEmpty()) {
        m_remoteLabel->setText(tr("No GitHub address yet"));
        m_remoteLabel->setToolTip(QString());
    } else {
        m_remoteLabel->setText(url);
        m_remoteLabel->setToolTip(url);
    }
    updateSyncBadge();
    updateControls();
}

void LocalProjectPage::updateSyncBadge()
{
    if (m_root.isEmpty()) {
        m_syncBadge->hide();
        return;
    }
    m_syncBadge->show();
    if (m_remoteUrl.isEmpty()) {
        ui::setBadge(m_syncBadge, tr("Not on GitHub yet"), "neutral");
    } else if (!m_status.hasCommits) {
        ui::setBadge(m_syncBadge, tr("No commits yet"), "neutral");
    } else if (m_status.upstream.isEmpty()) {
        ui::setBadge(m_syncBadge, tr("Branch not sent yet"), "info");
    } else if (m_status.ahead == 0 && m_status.behind == 0) {
        ui::setBadge(m_syncBadge, tr("Up to date"), "success");
    } else {
        QStringList parts;
        if (m_status.ahead > 0) {
            parts << tr("To send: %1").arg(m_status.ahead);
        }
        if (m_status.behind > 0) {
            parts << tr("To download: %1").arg(m_status.behind);
        }
        ui::setBadge(m_syncBadge, parts.join(QStringLiteral(" · ")), "warning");
    }
}

bool LocalProjectPage::canSendWithoutCommit() const
{
    return !m_remoteUrl.isEmpty() && m_status.hasCommits && !m_status.detached
           && (m_status.ahead > 0 || m_status.upstream.isEmpty());
}

void LocalProjectPage::setBusy(bool busy)
{
    m_busy = busy;
    updateSelectionSummary();
    updateControls();
}

void LocalProjectPage::updateControls()
{
    const bool idle = !m_busy;
    const bool hasRepo = !m_root.isEmpty();
    const int selected = static_cast<int>(checkedPaths().size());
    const bool messageOk = !m_message->toPlainText().trimmed().isEmpty();
    const bool hasChanges = !m_status.changes.isEmpty();

    m_folderCombo->setEnabled(idle);
    m_browse->setEnabled(idle);
    m_reload->setEnabled(idle && hasRepo);
    m_branchCombo->setEnabled(idle && hasRepo && m_status.hasCommits);
    m_newBranch->setEnabled(idle && hasRepo && m_status.hasCommits);
    m_pull->setEnabled(idle && hasRepo && !m_remoteUrl.isEmpty() && m_status.hasCommits);
    m_openWeb->setEnabled(m_repoRef.has_value());
    m_changesView->setEnabled(idle);
    m_message->setReadOnly(!idle);

    const bool commitPossible = idle && hasRepo && selected > 0 && messageOk;
    const bool sendOnly = selected == 0 && canSendWithoutCommit();
    m_commitOnly->setEnabled(commitPossible);
    if (sendOnly) {
        m_commitPush->setText(tr("Send to GitHub"));
        m_commitPush->setEnabled(idle && hasRepo);
    } else {
        m_commitPush->setText(tr("Commit and send to GitHub"));
        m_commitPush->setEnabled(commitPossible);
    }

    QString hint;
    if (m_busy) {
        hint = tr("Working… you can follow every command in the console below.");
    } else if (!hasRepo) {
        hint = QString();
    } else if (selected == 0 && hasChanges) {
        hint = tr("Tick the files you want to include in the commit.");
    } else if (selected == 0 && sendOnly) {
        hint = tr("Everything is committed. Press the button to send the commits to GitHub.");
    } else if (selected == 0) {
        hint = tr("There is nothing to commit.");
    } else if (!messageOk) {
        hint = tr("Write a short commit message first.");
    }
    m_commitHint->setText(hint);
    m_commitHint->setVisible(!hint.isEmpty());
    m_noChanges->setText(tr("No changes – everything is committed."));
}

FixContext LocalProjectPage::fixContext()
{
    FixContext context;
    context.repoPath = m_root;
    context.remoteName = QStringLiteral("origin");
    context.branch = m_status.branch;
    context.hasUpstream = !m_status.upstream.isEmpty();
    context.refresh = [this] { reload(); };
    return context;
}

// --- branch and pull ----------------------------------------------------------------------------------------------------

void LocalProjectPage::switchToBranch(const QString& name)
{
    if (m_busy || name.isEmpty() || name == m_status.branch) {
        return;
    }
    setBusy(true);
    m_ctx.git->switchBranch(m_root, name, this, [this](const ProcessResult& result) {
        setBusy(false);
        if (!result.succeeded) {
            m_ctx.fixes->report(tr("Switching branch"), result.combinedOutput(), fixContext());
        }
        reload();   // also puts the selector back on the real branch after a failure
    });
}

void LocalProjectPage::createBranchInteractive()
{
    if (m_busy || m_root.isEmpty()) {
        return;
    }
    bool accepted = false;
    const QString name = QInputDialog::getText(this, tr("New branch"),
                                               tr("Name of the new branch (it starts from the current one):"),
                                               QLineEdit::Normal, QString(), &accepted)
                             .trimmed();
    if (!accepted || name.isEmpty()) {
        return;
    }
    if (!isValidBranchName(name)) {
        m_ctx.notifier->notify(Severity::Warning, tr("This branch name is not allowed"),
                               tr("Use letters, digits, \"-\", \"_\", \".\" and \"/\"; no spaces."));
        return;
    }
    setBusy(true);
    m_ctx.git->createBranch(m_root, name, this, [this, name](const ProcessResult& result) {
        setBusy(false);
        if (!result.succeeded) {
            m_ctx.fixes->report(tr("Creating a branch"), result.combinedOutput(), fixContext());
        } else {
            m_ctx.notifier->notify(Severity::Success, tr("Branch created"), tr("You are now on \"%1\".").arg(name));
        }
        reload();
    });
}

void LocalProjectPage::pullChanges()
{
    if (m_busy || m_root.isEmpty()) {
        return;
    }
    if (m_remoteUrl.isEmpty() || m_status.detached) {
        Notice notice;
        notice.severity = Severity::Warning;
        notice.title = m_status.detached ? tr("No branch is checked out") : tr("This project is not on GitHub yet");
        notice.message = m_status.detached
                             ? tr("Switch to a branch first.")
                             : tr("There is no GitHub address in this folder, so there is nothing to download.");
        if (!m_status.detached) {
            notice.actionLabel = tr("Create the repository…");
            notice.action = [this] { m_ctx.notifier->openNewProject(m_root); };
        }
        m_ctx.notifier->post(notice);
        return;
    }
    setBusy(true);
    const bool hasUpstream = !m_status.upstream.isEmpty();
    m_ctx.git->pull(m_root, QStringLiteral("origin"), m_status.branch, hasUpstream, PullStrategy::FastForwardOnly, this,
                    [this](const ProcessResult& result) {
                        setBusy(false);
                        if (!result.succeeded) {
                            m_ctx.fixes->report(tr("Pull"), result.combinedOutput(), fixContext());
                        } else {
                            m_ctx.notifier->notify(Severity::Success, tr("The changes were downloaded"),
                                                   tr("Your folder is up to date with GitHub."));
                        }
                        reload();
                    });
}

void LocalProjectPage::openOnGitHub()
{
    if (!m_repoRef) {
        return;
    }
    QString url = m_repoRef->webUrl();
    if (!m_status.upstream.isEmpty() && !m_status.detached && !m_status.branch.isEmpty()) {
        url += QStringLiteral("/tree/") + m_status.branch;
    }
    if (!ui::openInBrowser(url)) {
        m_ctx.notifier->notify(Severity::Warning, tr("Cannot open the browser"), url);
    }
}

// --- commit and push workflow -----------------------------------------------------------------------------------------------

void LocalProjectPage::startCommit(bool push)
{
    if (m_busy || m_root.isEmpty()) {
        return;
    }
    const QStringList paths = checkedPaths();
    const QString message = m_message->toPlainText().trimmed();
    const bool createsCommit = !paths.isEmpty();
    if (createsCommit && message.isEmpty()) {
        m_message->setProperty("invalid", true);
        ui::repolish(m_message);
        m_message->setFocus();
        m_ctx.notifier->notify(Severity::Warning, tr("Write a commit message"),
                               tr("Describe in one short line what you changed."));
        return;
    }
    if (!createsCommit && !(push && canSendWithoutCommit())) {
        return;
    }
    if (push && (m_status.detached || m_status.branch.isEmpty())) {
        m_ctx.notifier->notify(Severity::Error, tr("No branch is checked out"),
                               tr("Switch to a branch (for example main) before sending to GitHub."));
        return;
    }

    auto job = std::make_shared<CommitJob>();
    job->push = push;
    job->message = message;
    job->paths = paths;
    job->branch = m_status.branch;

    m_ctx.notifier->clear();
    setBusy(true);

    auto* workflow = new Workflow(this);
    using StepFunction = void (LocalProjectPage::*)(Workflow*, const JobPtr&);
    const auto add = [this, workflow, job](const QString& title, StepFunction function) {
        workflow->addStep(title, [this, function, job](Workflow& wf) { (this->*function)(&wf, job); });
    };
    if (createsCommit) {
        add(tr("Checking your git identity"), &LocalProjectPage::stepIdentity);
    }
    if (push) {
        add(tr("Checking the GitHub address"), &LocalProjectPage::stepRemote);
    }
    if (createsCommit) {
        add(tr("Checking the files"), &LocalProjectPage::stepFiles);
        add(tr("Updating .gitignore"), &LocalProjectPage::stepIgnore);
        add(tr("Setting up Git LFS"), &LocalProjectPage::stepLfs);
        add(tr("Staging the files"), &LocalProjectPage::stepStage);
        add(tr("Creating the commit"), &LocalProjectPage::stepCommit);
    }
    if (push) {
        add(tr("Sending to GitHub"), &LocalProjectPage::stepPush);
    }
    connect(workflow, &Workflow::finished, this, [this, workflow, job](bool ok, const QString&) {
        workflow->deleteLater();
        onCommitFinished(ok, job);
    });
    workflow->start();
}

void LocalProjectPage::failStep(Workflow* wf, const QString& operation, const QString& output)
{
    m_ctx.fixes->report(operation, output, fixContext());
    wf->fail(operation);
}

void LocalProjectPage::stepIdentity(Workflow* wf, const JobPtr& job)
{
    Q_UNUSED(job)
    m_ctx.git->readIdentity(this, [this, wf](const QString& name, const QString& email) {
        if (name.trimmed().isEmpty() || email.trimmed().isEmpty()) {
            Notice notice;
            notice.severity = Severity::Warning;
            notice.title = tr("Set your git identity first");
            notice.message = tr("Git signs every commit with your name and e-mail address and you have not set them "
                                "yet. Nothing was changed.");
            notice.actionLabel = tr("Open identity settings");
            notice.action = [this] { m_ctx.notifier->openSettings(SettingsTab::Identity); };
            m_ctx.notifier->post(notice);
            wf->fail(tr("Git identity missing"));
            return;
        }
        wf->next();
    });
}

void LocalProjectPage::stepRemote(Workflow* wf, const JobPtr& job)
{
    Q_UNUSED(job)
    m_ctx.git->remoteUrl(m_root, QStringLiteral("origin"), this, [this, wf](const QString& url) {
        if (url.isEmpty()) {
            Notice notice;
            notice.severity = Severity::Warning;
            notice.title = tr("This project is not on GitHub yet");
            notice.message = tr("There is no GitHub address (remote \"origin\") in this folder, so there is nowhere to "
                                "send the commit. Nothing was changed. You can still use \"Commit only\".");
            notice.actionLabel = tr("Create the repository…");
            notice.action = [this] { m_ctx.notifier->openNewProject(m_root); };
            m_ctx.notifier->post(notice);
            wf->fail(tr("No remote"));
            return;
        }
        if (isHttpsRemote(url) && parseGitHubRemote(url)) {
            Notice notice;
            notice.severity = Severity::Warning;
            notice.title = tr("The remote address uses HTTPS");
            notice.message = tr("RepoLift sends files with SSH keys only. Switch the address to SSH and try again. "
                                "Nothing was changed.");
            notice.actionLabel = tr("Switch to SSH");
            notice.action = [this] { m_ctx.fixes->execute(FixKind::SwitchRemoteToSsh, fixContext()); };
            m_ctx.notifier->post(notice);
            wf->fail(tr("HTTPS remote"));
            return;
        }
        wf->next();
    });
}

void LocalProjectPage::stepFiles(Workflow* wf, const JobPtr& job)
{
    runAsync(this, [root = m_root, paths = job->paths] { return scanner::analyzeFiles(root, paths); },
             [this, wf, job](FileReport report) {
                 if (report.issues.isEmpty()) {
                     wf->next();
                     return;
                 }
                 askPreflight(wf, job, report);
             });
}

void LocalProjectPage::askPreflight(Workflow* wf, const JobPtr& job, const FileReport& report)
{
    auto* dialog = new PreflightDialog(report, GitService::lfsInstalled(), this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::finished, this, [this, wf, job, dialog](int result) {
        if (result != QDialog::Accepted) {
            job->cancelled = true;
            wf->fail(tr("Cancelled"));
            return;
        }
        const PreflightDecision decision = dialog->decision();
        for (const QString& path : decision.excludePaths) {
            job->paths.removeAll(path);
            m_checked.insert(path, false);
            const FileChange* change = changeFor(path);
            if (change != nullptr && change->kind == ChangeKind::Untracked) {
                job->ignoreRules << templates::ignoreRuleForPath(path);
            }
            m_ctx.log->info(tr("Left out of the commit: %1").arg(path));
        }
        job->lfsPaths = decision.lfsPaths;
        for (const QString& path : job->lfsPaths) {
            m_ctx.log->info(tr("Will be stored with Git LFS: %1").arg(path));
        }
        if (job->paths.isEmpty()) {
            m_ctx.notifier->notify(Severity::Info, tr("Nothing left to commit"),
                                   tr("All the selected files were left out."));
            job->cancelled = true;
            wf->fail(tr("Nothing left to commit"));
            return;
        }
        wf->next();
    });
    dialog->open();
}

void LocalProjectPage::stepIgnore(Workflow* wf, const JobPtr& job)
{
    if (job->ignoreRules.isEmpty()) {
        wf->next();
        return;
    }
    runAsync(this, [root = m_root, rules = job->ignoreRules] { return appendRulesToGitignore(root, rules); },
             [this, wf, job](QString error) {
                 if (!error.isEmpty()) {
                     failStep(wf, tr("Updating .gitignore"), tr("Cannot write the file .gitignore: %1").arg(error));
                     return;
                 }
                 if (!job->paths.contains(QLatin1String(".gitignore"))) {
                     job->paths << QStringLiteral(".gitignore");
                 }
                 m_ctx.log->info(tr(".gitignore was updated and is part of this commit."));
                 wf->next();
             });
}

void LocalProjectPage::stepLfs(Workflow* wf, const JobPtr& job)
{
    if (job->lfsPaths.isEmpty()) {
        wf->next();
        return;
    }
    m_ctx.git->lfsTrack(m_root, job->lfsPaths, this, [this, wf, job](const ProcessResult& result) {
        if (!result.succeeded) {
            failStep(wf, tr("Setting up Git LFS"), result.combinedOutput());
            return;
        }
        if (!job->paths.contains(QLatin1String(".gitattributes"))) {
            job->paths << QStringLiteral(".gitattributes");
        }
        wf->next();
    });
}

void LocalProjectPage::stepStage(Workflow* wf, const JobPtr& job)
{
    QStringList all = job->paths;
    for (const QString& original : renameOriginals(job->paths)) {
        if (!all.contains(original)) {
            all << original;
        }
    }
    m_ctx.git->stagePaths(m_root, all, this, [this, wf](const ProcessResult& result) {
        if (!result.succeeded) {
            failStep(wf, tr("Staging the files"), result.combinedOutput());
            return;
        }
        wf->next();
    });
}

void LocalProjectPage::stepCommit(Workflow* wf, const JobPtr& job)
{
    m_ctx.git->commit(m_root, job->message, this, [this, wf, job](const ProcessResult& result) {
        if (!result.succeeded) {
            failStep(wf, tr("Creating the commit"), result.combinedOutput());
            return;
        }
        job->commitCreated = true;
        wf->next();
    });
}

void LocalProjectPage::stepPush(Workflow* wf, const JobPtr& job)
{
    m_ctx.git->push(m_root, QStringLiteral("origin"), job->branch, this, [this, wf](const ProcessResult& result) {
        if (!result.succeeded) {
            failStep(wf, tr("Sending to GitHub"), result.combinedOutput());
            return;
        }
        wf->next();
    });
}

void LocalProjectPage::onCommitFinished(bool ok, const JobPtr& job)
{
    if (job->commitCreated) {
        m_message->clear();
        for (const QString& path : job->paths) {
            m_checked.remove(path);
        }
    }
    setBusy(false);

    if (ok) {
        Notice notice;
        notice.severity = Severity::Success;
        if (job->push) {
            notice.title = job->commitCreated ? tr("The commit was created and sent to GitHub")
                                              : tr("The commits were sent to GitHub");
            if (m_repoRef) {
                notice.message = m_repoRef->fullName();
                notice.actionLabel = tr("Open on GitHub");
                notice.action = [this] { openOnGitHub(); };
            }
        } else {
            notice.title = tr("The commit was created");
            notice.message = tr("It is only on this computer. Press \"Send to GitHub\" when you are ready.");
        }
        m_ctx.notifier->post(notice);
    } else if (job->commitCreated) {
        m_ctx.notifier->status(tr("The commit was created, but it was not sent."));
    }
    reload();
}

// --- translations -------------------------------------------------------------------------------------------------------------

void LocalProjectPage::retranslateUi()
{
    m_title->setText(tr("Local project"));
    m_subtitle->setText(tr("Review what changed in a folder, commit the files you choose and send them to GitHub – "
                           "or download the changes made elsewhere."));
    updateEmptyTexts();

    m_folderLabel->setText(tr("Project"));
    m_folderCombo->setToolTip(tr("Recently opened projects"));
    m_browse->setText(tr("Browse…"));
    m_browse->setToolTip(tr("Choose another project folder (Ctrl+O)"));
    m_reload->setText(tr("Refresh"));
    m_reload->setToolTip(tr("Read the state of the folder again (F5)"));
    m_branchLabel->setText(tr("Branch"));
    m_remoteCaption->setText(tr("Remote"));
    m_branchCombo->setToolTip(tr("Switch to another branch"));
    m_newBranch->setText(tr("New branch…"));
    m_newBranch->setToolTip(tr("Create a branch that starts from the current one and switch to it"));
    m_pull->setText(tr("Pull changes"));
    m_pull->setToolTip(tr("Download new commits from GitHub and add them to this branch"));
    m_openWeb->setText(tr("Open on GitHub"));
    m_openWeb->setToolTip(tr("Open the repository in your web browser"));

    m_httpsTitle->setText(tr("This project uses an HTTPS address"));
    m_httpsText->setText(tr("RepoLift works with SSH keys only, so sending files would ask for a password. Switch the "
                            "address of \"origin\" to SSH."));
    m_httpsFix->setText(tr("Switch to SSH"));
    m_httpsFix->setToolTip(tr("Change the address of the remote \"origin\" to its SSH form"));
    m_httpsIcon->setPixmap(ui::severityPixmap(Severity::Warning, QSize(24, 24), palette()));

    m_changesHeading->setText(tr("Changes"));
    m_selectAll->setText(tr("Select all"));
    m_selectAll->setToolTip(tr("Tick or untick every changed file"));
    m_changesModel.setHeaderData(ColumnFile, Qt::Horizontal, tr("File"));
    m_changesModel.setHeaderData(ColumnStatus, Qt::Horizontal, tr("Status"));
    m_messageLabel->setText(tr("Commit message"));
    m_message->setPlaceholderText(tr("Describe what you changed, for example: Fix the crash when the file is missing"));
    m_message->setToolTip(tr("The first line is the summary of the commit"));
    m_commitOnly->setText(tr("Commit only"));
    m_commitOnly->setToolTip(tr("Create the commit on this computer without sending it (Ctrl+Shift+Enter)"));
    m_commitPush->setToolTip(tr("Create the commit and send it to GitHub (Ctrl+Enter)"));

    m_diffHeading->setText(tr("Differences"));
    m_historyHeading->setText(tr("History"));
    m_history->setHeaderLabels({tr("Commit"), tr("Message"), tr("Author"), tr("Date")});

    applyChangeColors();
    updateSelectionSummary();
    updateRemote(m_remoteUrl);
    updateControls();
}

} // namespace rl
