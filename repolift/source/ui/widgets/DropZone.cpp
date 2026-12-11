/*
 * RepoLift — drop zone implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/widgets/DropZone.hpp"

#include "core/IconProvider.hpp"
#include "core/Theme.hpp"
#include "ui/UiHelpers.hpp"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFontMetrics>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QUrl>
#include <QVBoxLayout>

namespace rl {

DropZone::DropZone(QWidget* parent)
    : QFrame(parent)
{
    setAcceptDrops(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover);
    setMinimumHeight(132);

    m_icon = new QLabel(this);
    m_icon->setAlignment(Qt::AlignCenter);
    m_icon->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_title = ui::makeLabel({}, "heading", this);
    m_title->setAlignment(Qt::AlignCenter);
    m_title->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_hint = ui::makeLabel({}, "hint", this);
    m_hint->setAlignment(Qt::AlignCenter);
    m_hint->setAttribute(Qt::WA_TransparentForMouseEvents);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 16, 20, 16);
    layout->setSpacing(4);
    layout->addStretch(1);
    layout->addWidget(m_icon);
    layout->addWidget(m_title);
    layout->addWidget(m_hint);
    layout->addStretch(1);

    updateTexts();
}

void DropZone::setFolder(const QString& path, const QString& details)
{
    m_folder = path;
    m_details = details;
    updateTexts();
    update();
}

QSize DropZone::sizeHint() const
{
    return {420, 150};
}

QSize DropZone::minimumSizeHint() const
{
    return {240, 132};
}

void DropZone::updateTexts()
{
    const bool hasFolder = !m_folder.isEmpty();
    m_icon->setPixmap(icons::get(hasFolder ? QStringLiteral("folder-open") : QStringLiteral("folder-new"))
                          .pixmap(QSize(44, 44)));
    if (!hasFolder) {
        m_title->setText(tr("Drop a project folder here"));
        m_hint->setText(tr("or click to choose a folder"));
        m_hint->setToolTip({});
        setToolTip(tr("Drag a folder from your file manager onto this area, or press Enter to browse."));
        return;
    }

    m_title->setText(QFileInfo(m_folder).fileName().isEmpty() ? m_folder : QFileInfo(m_folder).fileName());
    const QFontMetrics metrics(m_hint->font());
    const int available = std::max(120, width() - 60);
    QString second = metrics.elidedText(m_folder, Qt::ElideMiddle, available);
    if (!m_details.isEmpty()) {
        second += QLatin1Char('\n') + m_details;
    }
    m_hint->setText(second);
    m_hint->setToolTip(m_folder);
    setToolTip(tr("Click to choose a different folder (or drop one here)."));
}

void DropZone::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPalette& pal = palette();
    const QColor accent = theme::accent(pal);

    QColor fill = theme::withAlpha(theme::text(pal), 9);
    if (m_dragging) {
        fill = theme::withAlpha(accent, 46);
    } else if (underMouse() || hasFocus()) {
        fill = theme::withAlpha(accent, 22);
    }

    QPen pen(m_dragging || hasFocus() || underMouse() ? accent : theme::borderStrong(pal), 1.6);
    pen.setStyle(m_folder.isEmpty() ? Qt::DashLine : Qt::SolidLine);
    painter.setPen(pen);
    painter.setBrush(fill);
    painter.drawRoundedRect(QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5), 14, 14);
}

void DropZone::resizeEvent(QResizeEvent* event)
{
    QFrame::resizeEvent(event);
    if (!m_folder.isEmpty()) {
        updateTexts();  // the elided path depends on the width
    }
}

void DropZone::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        const QList<QUrl> urls = event->mimeData()->urls();
        if (!urls.isEmpty() && urls.first().isLocalFile()) {
            m_dragging = true;
            event->acceptProposedAction();
            update();
            return;
        }
    }
    event->ignore();
}

void DropZone::dragLeaveEvent(QDragLeaveEvent* event)
{
    m_dragging = false;
    update();
    QFrame::dragLeaveEvent(event);
}

void DropZone::dropEvent(QDropEvent* event)
{
    m_dragging = false;
    update();
    const QList<QUrl> urls = event->mimeData()->urls();
    if (urls.isEmpty() || !urls.first().isLocalFile()) {
        return;
    }
    const QString path = urls.first().toLocalFile();
    if (QFileInfo(path).isDir()) {
        event->acceptProposedAction();
        emit folderDropped(path);
    } else {
        emit dropRejected(tr("\"%1\" is a file, not a folder. Drop the whole project folder.")
                              .arg(QFileInfo(path).fileName()));
    }
}

void DropZone::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint())) {
        emit browseRequested();
    }
    QFrame::mouseReleaseEvent(event);
}

void DropZone::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Space) {
        emit browseRequested();
        event->accept();
        return;
    }
    QFrame::keyPressEvent(event);
}

void DropZone::focusInEvent(QFocusEvent* event)
{
    QFrame::focusInEvent(event);
    update();
}

void DropZone::focusOutEvent(QFocusEvent* event)
{
    QFrame::focusOutEvent(event);
    update();
}

void DropZone::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange || event->type() == QEvent::PaletteChange) {
        updateTexts();
    }
    QFrame::changeEvent(event);
}

} // namespace rl
