/*
 * RepoLift — pre-flight check dialog: large files (GitHub limits) and sensitive files (.env, keys).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/ProjectScanner.hpp"

#include <QDialog>
#include <QHash>
#include <QStringList>

class QComboBox;
class QLabel;
class QPushButton;
class QTreeWidget;

namespace rl {

/// What the user decided for the flagged files.
struct PreflightDecision {
    QStringList excludePaths;   ///< leave out of the commit (and add to .gitignore when untracked)
    QStringList lfsPaths;       ///< track with git-lfs
};

class PreflightDialog : public QDialog {
    Q_OBJECT
public:
    /// `lfsAvailable`: git-lfs is installed, so the "Git LFS" choice is offered.
    PreflightDialog(const FileReport& report, bool lfsAvailable, QWidget* parent = nullptr);

    /// Valid after the dialog was accepted.
    [[nodiscard]] PreflightDecision decision() const { return m_decision; }

protected:
    void changeEvent(QEvent* event) override;
    void accept() override;

private:
    enum class Action { Exclude, SendAnyway, Lfs };

    void populate();
    void retranslateUi();
    void setAllToExclude();
    [[nodiscard]] static QString problemText(const FileIssue& issue);
    [[nodiscard]] Action actionFor(int row) const;

    FileReport m_report;
    bool m_lfsAvailable;
    PreflightDecision m_decision;
    QHash<QString, Action> m_choices;   // path -> remembered choice (survives a re-population)

    QLabel* m_title = nullptr;
    QLabel* m_intro = nullptr;
    QLabel* m_summary = nullptr;
    QTreeWidget* m_tree = nullptr;
    QPushButton* m_excludeAll = nullptr;
    QPushButton* m_cancel = nullptr;
    QPushButton* m_continue = nullptr;
};

} // namespace rl
