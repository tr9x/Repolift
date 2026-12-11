/*
 * RepoLift — pill switch implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/widgets/PillSwitch.hpp"

#include "core/Theme.hpp"

#include <QFocusEvent>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

namespace rl {

PillSwitch::PillSwitch(QWidget* parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    m_animation.setDuration(150);
    m_animation.setEasingCurve(QEasingCurve::InOutCubic);
    connect(&m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_position = value.toReal();
        update();
    });
}

void PillSwitch::setLabels(const QString& offLabel, const QString& onLabel)
{
    m_offLabel = offLabel;
    m_onLabel = onLabel;
    updateGeometry();
    update();
}

void PillSwitch::setChecked(bool checked, bool animate)
{
    if (checked == m_checked) {
        return;
    }
    m_checked = checked;
    const qreal target = checked ? 1.0 : 0.0;
    m_animation.stop();
    if (animate && isVisible()) {
        m_animation.setStartValue(m_position);
        m_animation.setEndValue(target);
        m_animation.start();
    } else {
        m_position = target;
        update();
    }
    emit toggled(checked);
}

int PillSwitch::halfWidth() const
{
    const QFontMetrics metrics(font());
    return std::max(metrics.horizontalAdvance(m_offLabel), metrics.horizontalAdvance(m_onLabel)) + 40;
}

QSize PillSwitch::sizeHint() const
{
    const QFontMetrics metrics(font());
    return {halfWidth() * 2 + 8, std::max(34, metrics.height() + 16)};
}

QSize PillSwitch::minimumSizeHint() const
{
    return sizeHint();
}

void PillSwitch::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPalette& pal = palette();
    const bool enabled = isEnabled();
    painter.setOpacity(enabled ? 1.0 : 0.45);

    const QRectF outer = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal radius = outer.height() / 2.0;

    // Groove.
    painter.setPen(QPen(hasFocus() ? theme::accent(pal) : theme::borderStrong(pal), hasFocus() ? 2.0 : 1.0));
    painter.setBrush(theme::input(pal));
    painter.drawRoundedRect(outer, radius, radius);

    // Thumb.
    const qreal inset = 3.0;
    const qreal thumbWidth = (outer.width() - 2 * inset) / 2.0;
    const QRectF thumb(outer.left() + inset + m_position * thumbWidth, outer.top() + inset, thumbWidth,
                       outer.height() - 2 * inset);
    painter.setPen(Qt::NoPen);
    painter.setBrush(theme::accent(pal));
    painter.drawRoundedRect(thumb, thumb.height() / 2.0, thumb.height() / 2.0);

    // Labels: the one on top of the thumb is drawn in the highlighted-text colour.
    const QRectF leftHalf(outer.left() + inset, outer.top(), thumbWidth, outer.height());
    const QRectF rightHalf(outer.left() + inset + thumbWidth, outer.top(), thumbWidth, outer.height());
    QFont labelFont = font();
    labelFont.setBold(true);
    painter.setFont(labelFont);
    painter.setPen(m_position < 0.5 ? theme::accentText(pal) : theme::subtleText(pal));
    painter.drawText(leftHalf, Qt::AlignCenter, m_offLabel);
    painter.setPen(m_position >= 0.5 ? theme::accentText(pal) : theme::subtleText(pal));
    painter.drawText(rightHalf, Qt::AlignCenter, m_onLabel);
}

void PillSwitch::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint())) {
        setChecked(event->position().x() >= width() / 2.0);
    }
    QWidget::mouseReleaseEvent(event);
}

void PillSwitch::keyPressEvent(QKeyEvent* event)
{
    switch (event->key()) {
    case Qt::Key_Left:
        setChecked(false);
        break;
    case Qt::Key_Right:
        setChecked(true);
        break;
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        setChecked(!m_checked);
        break;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    event->accept();
}

void PillSwitch::focusInEvent(QFocusEvent* event)
{
    QWidget::focusInEvent(event);
    update();
}

void PillSwitch::focusOutEvent(QFocusEvent* event)
{
    QWidget::focusOutEvent(event);
    update();
}

} // namespace rl
