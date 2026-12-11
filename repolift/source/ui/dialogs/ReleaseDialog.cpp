/*
 * RepoLift — release dialog implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/dialogs/ReleaseDialog.hpp"

#include "core/ErrorTranslator.hpp"
#include "core/IconProvider.hpp"
#include "core/Notifier.hpp"
#include "core/Settings.hpp"
#include "ui/UiHelpers.hpp"
#include "ui/widgets/ProgressStrip.hpp"

#include <QCheckBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QUrl>
#include <QVBoxLayout>

namespace rl {

ReleaseDialog::ReleaseDialog(const AppContext& context, const RepoInfo& repository, QWidget* parent)
    : QDialog(parent)
    , m_ctx(context)
    , m_repo(repository)
{
    setModal(true);
    setAcceptDrops(true);
    setMinimumSize(660, 640);
    resize(740, 720);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(22, 18, 22, 16);
    root->setSpacing(12);

    m_header = ui::makeLabel({}, "title", this);
    root->addWidget(m_header);

    auto* form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(10);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);

    m_tag = new QLineEdit(this);
    m_tag->setText(QStringLiteral("v1.0.0"));
    m_tag->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[A-Za-z0-9._\\-/+]{0,100}")), m_tag));
    m_title = new QLineEdit(this);
    m_title->setText(m_tag->text());
    m_target = new QLineEdit(this);
    m_target->setText(m_repo.defaultBranch.isEmpty() ? QStringLiteral("main") : m_repo.defaultBranch);
    m_notes = new QPlainTextEdit(this);
    m_notes->setMinimumHeight(96);
    m_generateNotes = new QCheckBox(this);

    m_tagLabel = new QLabel(this);
    m_titleLabel = new QLabel(this);
    m_targetLabel = new QLabel(this);
    m_notesLabel = new QLabel(this);
    form->addRow(m_tagLabel, m_tag);
    form->addRow(m_titleLabel, m_title);
    form->addRow(m_targetLabel, m_target);
    form->addRow(m_notesLabel, m_notes);
    form->addRow(QString(), m_generateNotes);
    root->addLayout(form);

    auto* flags = new QHBoxLayout();
    m_prerelease = new QCheckBox(this);
    m_draft = new QCheckBox(this);
    flags->addWidget(m_prerelease);
    flags->addWidget(m_draft);
    flags->addStretch(1);
    root->addLayout(flags);

    // --- assets ---------------------------------------------------------------------------------------
    auto* filesHeader = new QHBoxLayout();
    m_filesLabel = ui::makeLabel({}, "heading", this);
    filesHeader->addWidget(m_filesLabel);
    filesHeader->addStretch(1);
    m_add = new QPushButton(this);
    m_remove = new QPushButton(this);
    filesHeader->addWidget(m_add);
    filesHeader->addWidget(m_remove);
    root->addLayout(filesHeader);

    m_filesList = new QListWidget(this);
    m_filesList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_filesList->setAlternatingRowColors(true);
    m_filesList->setMinimumHeight(110);
    root->addWidget(m_filesList, 1);
    m_dropHint = ui::makeLabel({}, "hint", this);
    root->addWidget(m_dropHint);

    m_error = ui::makeWrappedLabel({}, "error", this);
    m_error->hide();
    root->addWidget(m_error);

    m_progress = new ProgressStrip(this);
    root->addWidget(m_progress);
    m_status = ui::makeLabel({}, "subtle", this);
    root->addWidget(m_status);

    auto* buttons = new QHBoxLayout();
    buttons->addStretch(1);
    m_close = new QPushButton(this);
    m_publish = new QPushButton(this);
    m_publish->setProperty("role", QStringLiteral("primary"));
    m_publish->setDefault(true);
    buttons->addWidget(m_close);
    buttons->addWidget(m_publish);
    root->addLayout(buttons);

    connect(m_tag, &QLineEdit::textChanged, this, [this](const QString& text) {
        if (!m_titleEdited) {
            m_title->setText(text);
        }
        validate();
    });
    connect(m_title, &QLineEdit::textEdited, this, [this] { m_titleEdited = true; });
    connect(m_generateNotes, &QCheckBox::toggled, m_notes, [this](bool on) { m_notes->setEnabled(!on); });
    connect(m_add, &QPushButton::clicked, this, &ReleaseDialog::browseFiles);
    connect(m_remove, &QPushButton::clicked, this, &ReleaseDialog::removeSelectedFiles);
    connect(m_filesList, &QListWidget::itemSelectionChanged, this, &ReleaseDialog::validate);
    connect(m_publish, &QPushButton::clicked, this, &ReleaseDialog::startPublish);
    connect(m_close, &QPushButton::clicked, this, &ReleaseDialog::reject);

    retranslateUi();
    validate();
}

void ReleaseDialog::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QDialog::changeEvent(event);
}

void ReleaseDialog::retranslateUi()
{
    setWindowTitle(tr("Publish release"));
    m_header->setText(tr("Release for %1").arg(m_repo.fullName()));
    m_tagLabel->setText(tr("Tag"));
    m_titleLabel->setText(tr("Title"));
    m_targetLabel->setText(tr("Target branch"));
    m_notesLabel->setText(tr("Notes"));
    m_tag->setToolTip(tr("Version tag, for example v1.0.0. It is created on the target branch when it does not exist yet."));
    m_title->setToolTip(tr("Name of the release shown on GitHub"));
    m_target->setToolTip(tr("Branch (or commit) the new tag points to; ignored when the tag already exists"));
    m_notes->setPlaceholderText(tr("What is new in this version?"));
    m_generateNotes->setText(tr("Generate release notes automatically"));
    m_prerelease->setText(tr("Pre-release"));
    m_draft->setText(tr("Save as draft"));
    m_draft->setToolTip(tr("A draft is visible only to you until you publish it on GitHub"));
    m_filesLabel->setText(tr("Files to upload (binaries, archives)"));
    m_add->setText(tr("Add files…"));
    m_add->setIcon(icons::get(QStringLiteral("list-add")));
    m_remove->setText(tr("Remove"));
    m_remove->setIcon(icons::get(QStringLiteral("list-remove")));
    m_dropHint->setText(tr("You can also drag files into this window."));
    m_close->setText(m_busy ? tr("Cancel upload") : tr("Close"));
    m_publish->setText(tr("Publish release"));
    m_publish->setIcon(icons::get(QStringLiteral("package-x-generic"), icons::Tint::OnAccent));
    m_publish->setToolTip(tr("Create the release on GitHub and upload the files"));
    refreshFileList();
}

void ReleaseDialog::validate()
{
    const bool tagOk = !m_tag->text().trimmed().isEmpty();
    ui::setInvalid(m_tag, !tagOk && !m_tag->text().isEmpty());
    m_publish->setEnabled(tagOk && !m_busy);
    m_remove->setEnabled(!m_busy && !m_filesList->selectedItems().isEmpty());
}

void ReleaseDialog::setBusy(bool busy)
{
    m_busy = busy;
    for (QWidget* widget : std::initializer_list<QWidget*>{m_tag, m_title, m_target, m_notes, m_generateNotes,
                                                            m_prerelease, m_draft, m_add, m_filesList}) {
        widget->setEnabled(!busy);
    }
    if (!busy) {
        m_notes->setEnabled(!m_generateNotes->isChecked());
        m_progress->setIdle();
    }
    m_close->setText(busy ? tr("Cancel upload") : tr("Close"));
    validate();
}

void ReleaseDialog::browseFiles()
{
    const QString start = m_ctx.settings->get<QString>(keys::kLastReleaseDir, QDir::homePath());
    const QStringList chosen = QFileDialog::getOpenFileNames(this, tr("Choose files to upload"), start);
    if (chosen.isEmpty()) {
        return;
    }
    m_ctx.settings->set(keys::kLastReleaseDir, QFileInfo(chosen.first()).absolutePath());
    addFiles(chosen);
}

void ReleaseDialog::addFiles(const QStringList& paths)
{
    for (const QString& path : paths) {
        const QFileInfo info(path);
        if (info.isFile() && !m_files.contains(info.absoluteFilePath())) {
            m_files << info.absoluteFilePath();
        }
    }
    refreshFileList();
}

void ReleaseDialog::removeSelectedFiles()
{
    const auto selected = m_filesList->selectedItems();
    for (const QListWidgetItem* item : selected) {
        m_files.removeAll(item->data(Qt::UserRole).toString());
    }
    refreshFileList();
    validate();
}

void ReleaseDialog::refreshFileList()
{
    m_filesList->clear();
    for (const QString& path : std::as_const(m_files)) {
        const QFileInfo info(path);
        const QString prefix = m_uploaded.contains(path) ? QStringLiteral("✓  ") : QString();
        auto* item = new QListWidgetItem(QStringLiteral("%1%2   (%3)").arg(prefix, info.fileName(), ui::humanSize(info.size())),
                                         m_filesList);
        item->setData(Qt::UserRole, path);
        item->setToolTip(path);
    }
}

void ReleaseDialog::dragEnterEvent(QDragEnterEvent* event)
{
    if (!m_busy && event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void ReleaseDialog::dropEvent(QDropEvent* event)
{
    QStringList paths;
    for (const QUrl& url : event->mimeData()->urls()) {
        if (url.isLocalFile()) {
            paths << url.toLocalFile();
        }
    }
    addFiles(paths);
}

void ReleaseDialog::reject()
{
    if (m_busy) {
        m_cancelRequested = true;
        if (m_reply) {
            m_reply->abort();   // the upload callback then finishes the cancellation
        } else {
            setBusy(false);
            m_status->setText(tr("Cancelled."));
        }
        return;
    }
    QDialog::reject();
}

void ReleaseDialog::clearError()
{
    m_error->clear();
    m_error->hide();
}

void ReleaseDialog::showError(const QString& operation, const QString& output)
{
    const std::optional<ErrorHint> hint = ErrorTranslator::translate(output);
    const ErrorHint shown = hint ? *hint : ErrorTranslator::generic(operation, output);
    m_error->setText(shown.title + (shown.message.isEmpty() ? QString() : QStringLiteral("\n") + shown.message));
    m_error->show();
    m_status->clear();
}

// --- publishing ----------------------------------------------------------------------------------------

void ReleaseDialog::startPublish()
{
    clearError();
    if (!m_ctx.github->hasToken()) {
        showError(tr("Publishing the release"), QStringLiteral("HTTP 401: Bad credentials"));
        return;
    }
    const QString tag = m_tag->text().trimmed();
    setBusy(true);
    m_cancelRequested = false;
    m_totalBytes = 0;
    for (const QString& path : std::as_const(m_files)) {
        m_totalBytes += QFileInfo(path).size();
    }
    m_doneBytes = 0;
    m_index = 0;

    if (m_release.id != 0 && m_releaseTag == tag) {
        m_status->setText(tr("Continuing with the release %1…").arg(tag));
        m_progress->setIndeterminate();
        uploadNext();
        return;
    }

    ReleaseRequest request;
    request.owner = m_repo.owner;
    request.repo = m_repo.name;
    request.tag = tag;
    request.title = m_title->text().trimmed().isEmpty() ? tag : m_title->text().trimmed();
    request.notes = m_notes->toPlainText();
    request.generateNotes = m_generateNotes->isChecked();
    request.targetBranch = m_target->text().trimmed();
    request.draft = m_draft->isChecked();
    request.prerelease = m_prerelease->isChecked();

    m_status->setText(tr("Creating release %1…").arg(tag));
    m_progress->setIndeterminate();
    m_ctx.github->createRelease(request, this, [this, tag](const ApiResult<ReleaseInfo>& result) {
        if (m_cancelRequested) {
            setBusy(false);
            m_status->setText(tr("Cancelled."));
            return;
        }
        if (result.ok) {
            m_release = result.value;
            m_releaseTag = tag;
            uploadNext();
            return;
        }
        if (result.error.code == QLatin1String("already_exists")) {
            const auto answer = QMessageBox::question(
                this, tr("Release already exists"),
                tr("A release for the tag \"%1\" already exists. Add the files to that release?").arg(tag));
            if (answer == QMessageBox::Yes) {
                useExistingRelease();
                return;
            }
            setBusy(false);
            m_status->clear();
            return;
        }
        setBusy(false);
        showError(tr("Creating the release"), result.error.summary());
    });
}

void ReleaseDialog::useExistingRelease()
{
    const QString tag = m_tag->text().trimmed();
    m_status->setText(tr("Reading the existing release %1…").arg(tag));
    m_ctx.github->getReleaseByTag(m_repo.owner, m_repo.name, tag, this, [this, tag](const ApiResult<ReleaseInfo>& result) {
        if (!result.ok) {
            setBusy(false);
            showError(tr("Reading the release"), result.error.summary());
            return;
        }
        m_release = result.value;
        m_releaseTag = tag;
        uploadNext();
    });
}

void ReleaseDialog::uploadNext()
{
    while (m_index < m_files.size() && m_uploaded.contains(m_files.at(m_index))) {
        m_doneBytes += QFileInfo(m_files.at(m_index)).size();
        ++m_index;
    }
    if (m_cancelRequested) {
        setBusy(false);
        m_status->setText(tr("Cancelled."));
        return;
    }
    if (m_index >= m_files.size()) {
        finishSuccess();
        return;
    }

    const QString path = m_files.at(m_index);
    const QString name = QFileInfo(path).fileName();
    const auto existing = m_release.assets.constFind(name);
    if (existing != m_release.assets.constEnd()) {
        const auto answer = QMessageBox::question(
            this, tr("File already uploaded"),
            tr("The release already contains a file named \"%1\". Replace it?").arg(name),
            QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::Yes);
        if (answer == QMessageBox::Cancel) {
            setBusy(false);
            m_status->setText(tr("Cancelled."));
            return;
        }
        if (answer == QMessageBox::No) {
            m_doneBytes += QFileInfo(path).size();
            ++m_index;
            uploadNext();
            return;
        }
        m_status->setText(tr("Removing the old %1…").arg(name));
        m_ctx.github->deleteReleaseAsset(m_repo.owner, m_repo.name, existing.value(), this,
                                         [this, name](const ApiResult<bool>& result) {
                                             if (!result.ok) {
                                                 setBusy(false);
                                                 showError(tr("Replacing the file"), result.error.summary());
                                                 return;
                                             }
                                             m_release.assets.remove(name);
                                             uploadCurrent();
                                         });
        return;
    }
    uploadCurrent();
}

void ReleaseDialog::uploadCurrent()
{
    const QString path = m_files.at(m_index);
    const QString name = QFileInfo(path).fileName();
    const qint64 fileSize = QFileInfo(path).size();
    m_status->setText(tr("Uploading %1 (%2 of %3)…").arg(name).arg(m_index + 1).arg(m_files.size()));

    m_reply = m_ctx.github->uploadReleaseAsset(
        m_release, path, this,
        [this](qint64 sent, qint64) {
            if (m_totalBytes > 0) {
                m_progress->setPercent(static_cast<int>((m_doneBytes + sent) * 100 / m_totalBytes));
            }
        },
        [this, path, fileSize](const ApiResult<QString>& result) {
            m_reply = nullptr;
            if (m_cancelRequested) {
                setBusy(false);
                m_status->setText(tr("Cancelled."));
                return;
            }
            if (!result.ok) {
                setBusy(false);
                showError(tr("Uploading the file"), result.error.summary());
                return;
            }
            m_uploaded.insert(path);
            m_doneBytes += fileSize;
            ++m_index;
            refreshFileList();
            uploadNext();
        });
    if (m_reply == nullptr && m_busy && !m_cancelRequested) {
        // The file could not even be opened; the callback was already scheduled and reports the problem.
        m_progress->setIndeterminate();
    }
}

void ReleaseDialog::finishSuccess()
{
    setBusy(false);
    m_status->setText(tr("Done."));

    Notice notice;
    notice.severity = Severity::Success;
    notice.title = tr("Release %1 published").arg(m_releaseTag);
    notice.message = tr("%1 file(s) uploaded to %2.").arg(m_files.size()).arg(m_repo.fullName());
    if (!m_release.htmlUrl.isEmpty()) {
        const QString url = m_release.htmlUrl;
        notice.actionLabel = tr("Open on GitHub");
        notice.action = [url] { ui::openInBrowser(url); };
    }
    m_ctx.notifier->post(notice);
    QDialog::accept();
}

} // namespace rl
