/*
 * RepoLift — drag & drop target for a project folder (click or Enter opens the folder chooser).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QFrame>
#include <QString>

class QLabel;

namespace rl {

class DropZone : public QFrame {
    Q_OBJECT
public:
    explicit DropZone(QWidget* parent = nullptr);

    /// Shows the chosen folder (empty path: back to the "drop a folder here" placeholder).
    /// `details` is an optional second line such as "C++ · 128 files · 4.2 MB".
    void setFolder(const QString& path, const QString& details = {});
    [[nodiscard]] QString folder() const { return m_folder; }

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

signals:
    void folderDropped(const QString& path);
    void browseRequested();
    void dropRejected(const QString& reason);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void updateTexts();

    QLabel* m_icon = nullptr;
    QLabel* m_title = nullptr;
    QLabel* m_hint = nullptr;
    QString m_folder;
    QString m_details;
    bool m_dragging = false;
};

} // namespace rl
