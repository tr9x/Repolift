/*
 * RepoLift — thin animated progress bar (determinate and "busy" sliding mode).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QVariantAnimation>
#include <QWidget>

namespace rl {

class ProgressStrip : public QWidget {
    Q_OBJECT
public:
    explicit ProgressStrip(QWidget* parent = nullptr);

    void setIdle();
    void setIndeterminate();
    /// 0..100; values below 0 switch to the indeterminate mode.
    void setPercent(int percent);
    [[nodiscard]] bool isActive() const { return m_mode != Mode::Idle; }

    [[nodiscard]] QSize sizeHint() const override { return {200, 6}; }
    [[nodiscard]] QSize minimumSizeHint() const override { return {40, 6}; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    enum class Mode { Idle, Indeterminate, Determinate };

    void setMode(Mode mode);

    Mode m_mode = Mode::Idle;
    qreal m_shown = 0.0;    // determinate: fraction currently drawn (eased towards the target)
    qreal m_phase = 0.0;    // indeterminate: position of the sliding chunk
    QVariantAnimation m_slide;
    QVariantAnimation m_ease;
};

} // namespace rl
