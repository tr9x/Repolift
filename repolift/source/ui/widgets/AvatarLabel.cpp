/*
 * RepoLift — avatar implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/widgets/AvatarLabel.hpp"

#include "core/Theme.hpp"

#include <QPainter>
#include <QPainterPath>

namespace rl {

AvatarLabel::AvatarLabel(int diameter, QWidget* parent)
    : QWidget(parent)
    , m_diameter(diameter)
{
    setFixedSize(diameter, diameter);
}

void AvatarLabel::setAvatar(const QPixmap& pixmap)
{
    m_pixmap = pixmap;
    update();
}

void AvatarLabel::setPlaceholder(const QString& text)
{
    m_placeholder = text.left(1).toUpper();
    update();
}

void AvatarLabel::clear()
{
    m_pixmap = QPixmap();
    m_placeholder.clear();
    update();
}

void AvatarLabel::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const QPalette& pal = palette();
    const QRectF area = QRectF(rect()).adjusted(1, 1, -1, -1);

    if (!m_pixmap.isNull()) {
        QPainterPath clip;
        clip.addEllipse(area);
        painter.setClipPath(clip);
        painter.drawPixmap(area.toRect(), m_pixmap);
        painter.setClipping(false);
    } else {
        painter.setPen(Qt::NoPen);
        painter.setBrush(theme::withAlpha(theme::accent(pal), 60));
        painter.drawEllipse(area);
        if (!m_placeholder.isEmpty()) {
            QFont initial = font();
            initial.setBold(true);
            initial.setPixelSize(std::max(10, m_diameter / 2));
            painter.setFont(initial);
            painter.setPen(theme::accent(pal));
            painter.drawText(area, Qt::AlignCenter, m_placeholder);
        }
    }
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(theme::border(pal), 1.0));
    painter.drawEllipse(area);
}

} // namespace rl
