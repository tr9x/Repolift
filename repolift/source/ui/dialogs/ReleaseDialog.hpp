/*
 * RepoLift — "Publish release / upload binaries" dialog.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/AppContext.hpp"
#include "core/GitHubApi.hpp"

#include <QDialog>
#include <QPointer>
#include <QSet>
#include <QStringList>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

namespace rl {

class ProgressStrip;

class ReleaseDialog : public QDialog {
    Q_OBJECT
public:
    ReleaseDialog(const AppContext& context, const RepoInfo& repository, QWidget* parent = nullptr);

protected:
    void changeEvent(QEvent* event) override;
    void reject() override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void retranslateUi();
    void browseFiles();
    void addFiles(const QStringList& paths);
    void removeSelectedFiles();
    void refreshFileList();
    void validate();
    void setBusy(bool busy);
    void showError(const QString& operation, const QString& output);
    void clearError();

    void startPublish();
    void useExistingRelease();
    void uploadNext();
    void uploadCurrent();
    void finishSuccess();

    AppContext m_ctx;
    RepoInfo m_repo;

    QLabel* m_header = nullptr;
    QLabel* m_tagLabel = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_notesLabel = nullptr;
    QLabel* m_targetLabel = nullptr;
    QLabel* m_filesLabel = nullptr;
    QLabel* m_dropHint = nullptr;
    QLabel* m_status = nullptr;
    QLabel* m_error = nullptr;
    QLineEdit* m_tag = nullptr;
    QLineEdit* m_title = nullptr;
    QLineEdit* m_target = nullptr;
    QPlainTextEdit* m_notes = nullptr;
    QCheckBox* m_generateNotes = nullptr;
    QCheckBox* m_prerelease = nullptr;
    QCheckBox* m_draft = nullptr;
    QListWidget* m_filesList = nullptr;
    QPushButton* m_add = nullptr;
    QPushButton* m_remove = nullptr;
    QPushButton* m_publish = nullptr;
    QPushButton* m_close = nullptr;
    ProgressStrip* m_progress = nullptr;

    QStringList m_files;
    QSet<QString> m_uploaded;          // files already stored in this session (skipped on retry)
    ReleaseInfo m_release;
    QString m_releaseTag;
    int m_index = 0;
    qint64 m_totalBytes = 0;
    qint64 m_doneBytes = 0;
    bool m_busy = false;
    bool m_cancelRequested = false;
    bool m_titleEdited = false;
    QPointer<QNetworkReply> m_reply;
};

} // namespace rl
