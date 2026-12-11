/*
 * RepoLift — pre-flight dialog implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/dialogs/PreflightDialog.hpp"

#include "core/Theme.hpp"
#include "ui/UiHelpers.hpp"

#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace rl {

namespace {
constexpr int kActionColumn = 3;
}

PreflightDialog::PreflightDialog(const FileReport& report, bool lfsAvailable, QWidget* parent)
    : QDialog(parent)
    , m_report(report)
    , m_lfsAvailable(lfsAvailable)
{
    setModal(true);
    setMinimumSize(760, 460);
    resize(860, 520);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(20, 18, 20, 16);
    root->setSpacing(12);

    auto* head = new QHBoxLayout();
    head->setSpacing(12);
    auto* icon = new QLabel(this);
    icon->setPixmap(ui::severityPixmap(Severity::Warning, QSize(36, 36), palette()));
    head->addWidget(icon, 0, Qt::AlignTop);
    auto* headText = new QVBoxLayout();
    m_title = ui::makeLabel({}, "title", this);
    m_intro = ui::makeWrappedLabel({}, "subtle", this);
    headText->addWidget(m_title);
    headText->addWidget(m_intro);
    head->addLayout(headText, 1);
    root->addLayout(head);

    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(4);
    m_tree->setRootIsDecorated(false);
    m_tree->setUniformRowHeights(true);
    m_tree->setAlternatingRowColors(true);
    m_tree->setSelectionMode(QAbstractItemView::NoSelection);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(kActionColumn, QHeaderView::ResizeToContents);
    root->addWidget(m_tree, 1);

    m_summary = ui::makeWrappedLabel({}, "hint", this);
    root->addWidget(m_summary);

    auto* buttons = new QHBoxLayout();
    m_excludeAll = new QPushButton(this);
    m_excludeAll->setProperty("role", QStringLiteral("flat"));
    buttons->addWidget(m_excludeAll);
    buttons->addStretch(1);
    m_cancel = new QPushButton(this);
    m_continue = new QPushButton(this);
    m_continue->setProperty("role", QStringLiteral("primary"));
    m_continue->setDefault(true);
    buttons->addWidget(m_cancel);
    buttons->addWidget(m_continue);
    root->addLayout(buttons);

    connect(m_excludeAll, &QPushButton::clicked, this, &PreflightDialog::setAllToExclude);
    connect(m_cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_continue, &QPushButton::clicked, this, &QDialog::accept);

    retranslateUi();
}

void PreflightDialog::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QDialog::changeEvent(event);
}

QString PreflightDialog::problemText(const FileIssue& issue)
{
    switch (issue.type) {
    case IssueType::TooLarge:
        return tr("Over 100 MB – GitHub rejects it");
    case IssueType::Large:
        return tr("Over 50 MB – GitHub warns");
    case IssueType::Sensitive:
        switch (issue.sensitive) {
        case SensitiveKind::EnvFile:
            return tr("Environment file – may hold passwords");
        case SensitiveKind::PrivateKey:
            return tr("Private key");
        case SensitiveKind::KeyContainer:
            return tr("Key or certificate file");
        case SensitiveKind::Credentials:
            return tr("Credentials file");
        case SensitiveKind::None:
            break;
        }
        return tr("Sensitive file");
    }
    return {};
}

void PreflightDialog::retranslateUi()
{
    setWindowTitle(tr("Check before sending"));
    m_title->setText(tr("A few files need your attention"));
    m_intro->setText(tr("GitHub rejects files of 100 MB or more and warns about files above 50 MB. "
                        "Passwords, tokens and private keys must never be published. "
                        "Choose what to do with each file – nothing is changed until you continue."));
    m_excludeAll->setText(tr("Exclude all flagged files"));
    m_excludeAll->setToolTip(tr("Leave every flagged file out of the commit"));
    m_cancel->setText(tr("Cancel"));
    m_continue->setText(tr("Continue"));
    m_tree->setHeaderLabels({tr("Problem"), tr("File"), tr("Size"), tr("What to do")});
    populate();
}

void PreflightDialog::populate()
{
    // Remember what the user already chose (a language change re-creates the rows).
    for (int row = 0; row < m_tree->topLevelItemCount(); ++row) {
        const QString path = m_tree->topLevelItem(row)->data(1, Qt::UserRole).toString();
        m_choices.insert(path, actionFor(row));
    }
    m_tree->clear();

    int tooLarge = 0;
    int large = 0;
    int sensitive = 0;
    for (const FileIssue& issue : std::as_const(m_report.issues)) {
        auto* item = new QTreeWidgetItem(m_tree);
        item->setText(0, problemText(issue));
        item->setText(1, issue.path);
        item->setToolTip(1, issue.path);
        item->setData(1, Qt::UserRole, issue.path);
        item->setData(0, Qt::UserRole, static_cast<int>(issue.type));
        item->setText(2, issue.size > 0 ? ui::humanSize(issue.size) : QString());
        item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);

        QColor color = palette().color(QPalette::WindowText);
        switch (issue.type) {
        case IssueType::TooLarge:
            ++tooLarge;
            color = theme::danger(palette());
            break;
        case IssueType::Large:
            ++large;
            color = theme::warning(palette());
            break;
        case IssueType::Sensitive:
            ++sensitive;
            color = theme::danger(palette());
            break;
        }
        item->setForeground(0, color);

        auto* combo = new QComboBox(m_tree);
        combo->addItem(tr("Exclude (.gitignore)"), static_cast<int>(Action::Exclude));
        if (issue.type != IssueType::TooLarge) {
            combo->addItem(tr("Send anyway"), static_cast<int>(Action::SendAnyway));
        }
        if (issue.type != IssueType::Sensitive && m_lfsAvailable) {
            combo->addItem(tr("Track with Git LFS"), static_cast<int>(Action::Lfs));
        }
        const Action remembered = m_choices.value(issue.path, Action::Exclude);
        const int index = combo->findData(static_cast<int>(remembered));
        combo->setCurrentIndex(index >= 0 ? index : 0);
        m_tree->setItemWidget(item, kActionColumn, combo);
    }

    QStringList parts;
    if (tooLarge > 0) {
        parts << tr("Too large: %1").arg(tooLarge);
    }
    if (large > 0) {
        parts << tr("Large: %1").arg(large);
    }
    if (sensitive > 0) {
        parts << tr("Sensitive: %1").arg(sensitive);
    }
    QString summary = parts.join(QStringLiteral("  ·  "));
    if (!m_lfsAvailable && (tooLarge > 0 || large > 0)) {
        summary += QStringLiteral("\n") + tr("Git LFS is not installed (sudo pacman -S git-lfs), so it cannot be offered.");
    }
    m_summary->setText(summary);
}

PreflightDialog::Action PreflightDialog::actionFor(int row) const
{
    QTreeWidgetItem* item = m_tree->topLevelItem(row);
    auto* combo = qobject_cast<QComboBox*>(m_tree->itemWidget(item, kActionColumn));
    return combo ? static_cast<Action>(combo->currentData().toInt()) : Action::Exclude;
}

void PreflightDialog::setAllToExclude()
{
    for (int row = 0; row < m_tree->topLevelItemCount(); ++row) {
        if (auto* combo = qobject_cast<QComboBox*>(m_tree->itemWidget(m_tree->topLevelItem(row), kActionColumn))) {
            combo->setCurrentIndex(combo->findData(static_cast<int>(Action::Exclude)));
        }
    }
}

void PreflightDialog::accept()
{
    PreflightDecision decision;
    bool sensitiveSentAnyway = false;
    for (int row = 0; row < m_tree->topLevelItemCount(); ++row) {
        const QTreeWidgetItem* item = m_tree->topLevelItem(row);
        const QString path = item->data(1, Qt::UserRole).toString();
        const bool isSensitive = static_cast<IssueType>(item->data(0, Qt::UserRole).toInt()) == IssueType::Sensitive;
        switch (actionFor(row)) {
        case Action::Exclude:
            decision.excludePaths << path;
            break;
        case Action::Lfs:
            decision.lfsPaths << path;
            break;
        case Action::SendAnyway:
            sensitiveSentAnyway = sensitiveSentAnyway || isSensitive;
            break;
        }
    }

    if (sensitiveSentAnyway) {
        const auto answer = QMessageBox::warning(
            this, tr("Send sensitive files?"),
            tr("You chose to send files that may contain passwords or private keys. Once they are on GitHub "
               "they stay in the history, even if you delete them later.\n\nDo you really want to send them?"),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
        if (answer != QMessageBox::Yes) {
            return;
        }
    }
    m_decision = decision;
    QDialog::accept();
}

} // namespace rl
