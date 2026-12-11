/*
 * RepoLift — icon provider implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "core/IconProvider.hpp"

#include "core/Theme.hpp"

#include <QFile>
#include <QGuiApplication>
#include <QIconEngine>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QPixmapCache>
#include <QSvgRenderer>

#include <utility>

namespace rl::icons {

namespace {

/// Monochrome icon that is painted in a colour taken from the *current* palette every time it is
/// drawn. The shape comes either from an embedded SVG or from an icon of the icon theme.
class RecolorIconEngine final : public QIconEngine {
public:
    RecolorIconEngine(QString name, QString svgPath, QIcon themed, Tint tint)
        : m_name(std::move(name))
        , m_svgPath(std::move(svgPath))
        , m_themed(std::move(themed))
        , m_tint(tint)
    {
    }

    [[nodiscard]] QIconEngine* clone() const override
    {
        return new RecolorIconEngine(m_name, m_svgPath, m_themed, m_tint);
    }

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override
    {
        const qreal scale = painter->device() != nullptr ? painter->device()->devicePixelRatioF() : 1.0;
        const QSize pixelSize(qRound(rect.width() * scale), qRound(rect.height() * scale));
        painter->drawPixmap(rect, scaledPixmap(pixelSize, mode, state, scale));
    }

    [[nodiscard]] QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        return scaledPixmap(size, mode, state, 1.0);
    }

    /// `pixelSize` is given in device pixels - that is how QIcon::pixmap() calls this function.
    [[nodiscard]] QPixmap scaledPixmap(const QSize& pixelSize, QIcon::Mode mode, QIcon::State state,
                                       qreal scale) override
    {
        if (pixelSize.isEmpty()) {
            return {};
        }
        const QColor color = tintColor(mode);
        const QString key = QStringLiteral("rl-icon:%1:%2:%3x%4@%5:%6:%7")
                                .arg(m_name)
                                .arg(static_cast<int>(m_tint))
                                .arg(pixelSize.width())
                                .arg(pixelSize.height())
                                .arg(scale)
                                .arg(color.name(QColor::HexArgb))
                                .arg(static_cast<int>(state));
        QPixmap result;
        if (QPixmapCache::find(key, &result)) {
            return result;
        }

        result = shape(pixelSize, scale, state);
        if (result.isNull()) {
            return {};
        }
        {
            QPainter painter(&result);
            painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
            painter.fillRect(result.rect(), color);
        }
        result.setDevicePixelRatio(scale);
        QPixmapCache::insert(key, result);
        return result;
    }

    [[nodiscard]] QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State) override { return size; }

private:
    /// Shape of the icon in device pixels (the colour does not matter, only the alpha channel is kept).
    [[nodiscard]] QPixmap shape(const QSize& pixelSize, qreal scale, QIcon::State state) const
    {
        if (!m_svgPath.isEmpty()) {
            QSvgRenderer renderer(m_svgPath);
            renderer.setAspectRatioMode(Qt::KeepAspectRatio);
            QPixmap pixmap(pixelSize);
            pixmap.fill(Qt::transparent);
            {
                QPainter painter(&pixmap);
                painter.setRenderHint(QPainter::Antialiasing);
                renderer.render(&painter, QRectF(QPointF(0, 0), QSizeF(pixelSize)));
            }
            return pixmap;
        }

        const QSize logicalSize(qRound(pixelSize.width() / scale), qRound(pixelSize.height() / scale));
        QPixmap pixmap = m_themed.pixmap(logicalSize, scale, QIcon::Normal, state);
        if (pixmap.isNull()) {
            return {};
        }
        // Work in plain device pixels from here on.
        pixmap.setDevicePixelRatio(1.0);
        if (pixmap.size() != pixelSize) {
            pixmap = pixmap.scaled(pixelSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        return pixmap;
    }

    /// The colours match the style sheet: normal text, text on the accent colour, disabled text.
    [[nodiscard]] QColor tintColor(QIcon::Mode mode) const
    {
        const QPalette palette = QGuiApplication::palette();
        if (mode == QIcon::Disabled) {
            return palette.color(QPalette::Disabled, QPalette::WindowText);
        }
        if (m_tint == Tint::OnAccent) {
            return theme::accentText(palette);
        }
        return palette.color(QPalette::Active, QPalette::ButtonText);
    }

    QString m_name;
    QString m_svgPath;
    QIcon m_themed;
    Tint m_tint;
};

} // namespace

QIcon get(const QString& name, Tint tint)
{
    const QString svgPath = QStringLiteral(":/icons/fallback/%1.svg").arg(name);
    const bool hasFallback = QFile::exists(svgPath);

    if (tint == Tint::OnAccent) {
        // A recoloured icon must be a plain one-colour shape. The embedded icons are drawn that way;
        // an icon of the theme is only recoloured when there is nothing else (it may be a coloured one).
        if (hasFallback) {
            return QIcon(new RecolorIconEngine(name, svgPath, QIcon(), tint));
        }
        const QIcon themed = QIcon::fromTheme(name);
        if (!themed.isNull()) {
            return QIcon(new RecolorIconEngine(name, QString(), themed, tint));
        }
        return {};
    }

    const QIcon themed = QIcon::fromTheme(name);
    if (!themed.isNull()) {
        return themed;   // the theme (Breeze) already recolours its icons to the desktop palette
    }
    if (hasFallback) {
        return QIcon(new RecolorIconEngine(name, svgPath, QIcon(), tint));
    }
    return {};
}

} // namespace rl::icons
