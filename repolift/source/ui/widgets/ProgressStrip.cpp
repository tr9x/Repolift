/*
 * RepoLift — progress strip implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/widgets/ProgressStrip.hpp"

#include "core/Theme.hpp"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>

namespace rl {

ProgressStrip::ProgressStrip(QWidget* parent)
    : QWidget(parent)
{
    setFixedHeight(6);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    m_slide.setStartValue(0.0);
    m_slide.setEndValue(1.0);
    m_slide.setDuration(1300);
    m_slide.setLoopCount(-1);
    m_slide.setEasingCurve(QEasingCurve::InOutSine);
    connect(&m_slide, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_phase = value.toReal();
        update();
    });

    m_ease.setDuration(180);
    m_ease.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_ease, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_shown = value.toReal();
        update();
    });
}

void ProgressStrip::setMode(Mode mode)
{
    if (mode == m_mode) {
        return;
    }
    m_mode = mode;
    if (mode == Mode::Indeterminate) {
        m_slide.start();
    } else {
        m_slide.stop();
    }
    if (mode != Mode::Determinate) {
        m_ease.stop();
        m_shown = 0.0;
    }
    update();
}

void ProgressStrip::setIdle()
{
    setMode(Mode::Idle);
}

void ProgressStrip::setIndeterminate()
{
    setMode(Mode::Indeterminate);
}

void ProgressStrip::setPercent(int percent)
{
    if (percent < 0) {
        setIndeterminate();
        return;
    }
    setMode(Mode::Determinate);
    const qreal target = std::clamp(percent, 0, 100) / 100.0;
    m_ease.stop();
    m_ease.setStartValue(m_shown);
    m_ease.setEndValue(target);
    m_ease.start();
}

void ProgressStrip::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPalette& pal = palette();
    const QRectF groove = QRectF(rect());
    const qreal radius = groove.height() / 2.0;

    painter.setPen(Qt::NoPen);
    painter.setBrush(theme::withAlpha(theme::text(pal), m_mode == Mode::Idle ? 16 : 30));
    painter.drawRoundedRect(groove, radius, radius);
    if (m_mode == Mode::Idle) {
        return;
    }

    QPainterPath clip;
    clip.addRoundedRect(groove, radius, radius);
    painter.setClipPath(clip);
    painter.setBrush(theme::accent(pal));

    if (m_mode == Mode::Determinate) {
        painter.drawRoundedRect(QRectF(groove.left(), groove.top(), groove.width() * m_shown, groove.height()), radius,
                                radius);
    } else {
        const qreal chunk = groove.width() * 0.32;
        const qreal x = groove.left() - chunk + (groove.width() + chunk) * m_phase;
        painter.drawRoundedRect(QRectF(x, groove.top(), chunk, groove.height()), radius, radius);
    }
}

} // namespace rl
