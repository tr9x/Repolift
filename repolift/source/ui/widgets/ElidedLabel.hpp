/*
 * RepoLift — single-line label that shortens a long text with "…" instead of clipping it.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QLabel>
#include <QString>

namespace rl {

/// Shows `text` on one line; when the label is narrower than the text, the middle of the text
/// is replaced with "…" (the full text stays available through text() and a tooltip).
class ElidedLabel : public QLabel {
    Q_OBJECT
public:
    explicit ElidedLabel(QWidget* parent = nullptr);

    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    bool event(QEvent* event) override;   ///< tooltip with the full text while it is shortened
};

} // namespace rl
