/*
 * RepoLift — two-state "pill" switch (e.g. Public | Private) with a sliding thumb.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QString>
#include <QVariantAnimation>
#include <QWidget>

namespace rl {

class PillSwitch : public QWidget {
    Q_OBJECT
public:
    explicit PillSwitch(QWidget* parent = nullptr);

    /// `offLabel` is shown on the left, `onLabel` on the right (checked state).
    void setLabels(const QString& offLabel, const QString& onLabel);
    [[nodiscard]] bool isChecked() const { return m_checked; }
    void setChecked(bool checked, bool animate = true);

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

signals:
    void toggled(bool checked);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private:
    [[nodiscard]] int halfWidth() const;

    QString m_offLabel;
    QString m_onLabel;
    bool m_checked = false;
    qreal m_position = 0.0;   // 0 = thumb on the left, 1 = thumb on the right
    QVariantAnimation m_animation;
};

} // namespace rl
