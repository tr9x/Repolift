/*
 * RepoLift — read-only unified diff viewer with coloured added / removed lines.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QPlainTextEdit>
#include <QString>

namespace rl {

class DiffView : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit DiffView(QWidget* parent = nullptr);

    /// Replaces the content; lines starting with + / - / @@ get full-width coloured bands.
    void setDiffText(const QString& text);

protected:
    void changeEvent(QEvent* event) override;

private:
    void applyBands();

    QString m_text;
};

} // namespace rl
