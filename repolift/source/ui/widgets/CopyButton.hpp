/*
 * RepoLift — one-click "copy to clipboard" button with a temporary "Copied!" confirmation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QPushButton>
#include <QString>
#include <QTimer>

#include <functional>

namespace rl {

class CopyButton : public QPushButton {
    Q_OBJECT
public:
    explicit CopyButton(QWidget* parent = nullptr);

    /// Fixed text to copy.
    void setCopyText(const QString& text);
    /// Text computed at click time (always the current content of a field).
    void setCopySource(std::function<QString()> source);
    /// Label shown while idle; an empty string restores the default "Copy".
    void setIdleText(const QString& text);

public slots:
    void copyNow();

signals:
    void copied();

protected:
    void changeEvent(QEvent* event) override;
    bool event(QEvent* event) override;   ///< follows changes of the "role" property (primary button icon)

private:
    void refreshAppearance();

    QString m_text;
    QString m_idleText;
    std::function<QString()> m_source;
    QTimer m_resetTimer;
    bool m_confirmed = false;
    bool m_refreshing = false;   ///< guards refreshAppearance() against PaletteChange re-entry
};

} // namespace rl
