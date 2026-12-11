/*
 * RepoLift — UI helpers implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/UiHelpers.hpp"

#include "core/IconProvider.hpp"
#include "core/Theme.hpp"

#include <QDesktopServices>
#include <QPainter>
#include <QUrl>

namespace rl::ui {

QPixmap severityPixmap(Severity severity, const QSize& size, const QPalette& palette)
{
    QString name;
    QColor color;
    switch (severity) {
    case Severity::Info:
        name = QStringLiteral("dialog-information");
        color = theme::accent(palette);
        break;
    case Severity::Success:
        name = QStringLiteral("dialog-ok-apply");
        color = theme::success(palette);
        break;
    case Severity::Warning:
        name = QStringLiteral("dialog-warning");
        color = theme::warning(palette);
        break;
    case Severity::Error:
        name = QStringLiteral("dialog-error");
        color = theme::danger(palette);
        break;
    }

    const QIcon icon = icons::get(name);
    QPixmap pixmap = icon.pixmap(size);
    if (QIcon::hasThemeIcon(name) || pixmap.isNull()) {
        return pixmap;  // coloured Breeze icon: keep it as it is
    }

    // Embedded monochrome icon: paint it in the colour of the severity.
    QPainter painter(&pixmap);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(pixmap.rect(), color);
    painter.end();
    return pixmap;
}

bool openInBrowser(const QString& url)
{
    return QDesktopServices::openUrl(QUrl(url));
}

} // namespace rl::ui
