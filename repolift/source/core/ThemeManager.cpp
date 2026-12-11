/*
 * RepoLift — theme manager implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "core/ThemeManager.hpp"

#include "core/Theme.hpp"

#include <QApplication>
#include <QEvent>
#include <QHash>

namespace rl {

namespace {

// Tokens written as @NAME@ are replaced with colours / sizes derived from the palette.
const char kStyleTemplate[] = R"QSS(
QMainWindow, QDialog { background: @WINDOW@; }
QWidget#PageRoot { background: @WINDOW@; }
QScrollArea#PageScroll, QScrollArea#PageScroll > QWidget > QWidget { background: transparent; }
QScrollArea { border: none; background: transparent; }

QToolTip { background: @CARD@; color: @TEXT@; border: 1px solid @BORDER_STRONG@; padding: 5px 8px; }

QToolBar#HeaderBar { background: @WINDOW@; border: none; border-bottom: 1px solid @BORDER@; padding: 6px 12px; spacing: 10px; }
QToolBar#HeaderBar QLabel { background: transparent; }
QStatusBar { background: @WINDOW@; border-top: 1px solid @BORDER@; color: @SUBTLE@; }
QStatusBar::item { border: none; }

QFrame#NavRail { background: @RAIL@; border: none; border-right: 1px solid @BORDER@; }

QFrame[card="true"] { background: @CARD@; border: 1px solid @BORDER@; border-radius: 14px; }

QLabel[role="title"] { font-size: @FS_TITLE@; font-weight: 700; }
QLabel[role="heading"] { font-size: @FS_HEADING@; font-weight: 600; }
QLabel[role="subtle"] { color: @SUBTLE@; }
QLabel[role="hint"] { color: @SUBTLE@; font-size: @FS_SMALL@; }
QLabel[role="mono"] { font-family: monospace; }
QLabel[role="error"] { color: @DANGER@; }
QLabel[role="success"] { color: @SUCCESS@; }
QLabel[role="warning"] { color: @WARNING@; font-size: @FS_SMALL@; }

QLabel[badge] { border-radius: 10px; padding: 2px 10px; font-weight: 600; font-size: @FS_SMALL@; }
QLabel[badge="neutral"] { color: @SUBTLE@; background: @HOVER@; }
QLabel[badge="info"] { color: @ACCENT@; background: @ACCENT_TINT@; }
QLabel[badge="success"] { color: @SUCCESS@; background: @SUCCESS_TINT@; }
QLabel[badge="warning"] { color: @WARNING@; background: @WARNING_TINT@; }
QLabel[badge="danger"] { color: @DANGER@; background: @DANGER_TINT@; }

QFrame#NoticeBar { border-radius: 10px; border: 1px solid @BORDER_STRONG@; background: @CARD@; }
QFrame#NoticeBar[severity="info"] { border-color: @ACCENT@; background: @ACCENT_TINT@; }
QFrame#NoticeBar[severity="success"] { border-color: @SUCCESS@; background: @SUCCESS_TINT@; }
QFrame#NoticeBar[severity="warning"] { border-color: @WARNING@; background: @WARNING_TINT@; }
QFrame#NoticeBar[severity="error"] { border-color: @DANGER@; background: @DANGER_TINT@; }
QFrame#NoticeBar QLabel { background: transparent; }

QFrame#InlineNotice { border-radius: 12px; border: 1px solid @BORDER_STRONG@; background: @CARD@; }
QFrame#InlineNotice[severity="warning"] { border-color: @WARNING@; background: @WARNING_TINT@; }
QFrame#InlineNotice QLabel { background: transparent; }

QFrame#ConsoleDrawer { background: @CARD@; border: none; border-top: 1px solid @BORDER@; }
QPlainTextEdit#ConsoleView { background: @CONSOLE_BG@; border: 1px solid @BORDER@; border-radius: 10px; padding: 6px; font-family: monospace; }

QPushButton { background: @BUTTON@; color: @TEXT@; border: 1px solid @BORDER_STRONG@; border-radius: 8px; padding: 6px 14px; min-height: 20px; }
QPushButton:hover { border-color: @ACCENT@; background: @HOVER@; }
QPushButton:pressed { background: @PRESSED@; }
QPushButton:focus { border-color: @ACCENT@; }
QPushButton:disabled { color: @DISABLED@; border-color: @BORDER@; background: transparent; }
QPushButton[role="primary"] { background: @ACCENT@; color: @ACCENT_TEXT@; border: 1px solid @ACCENT@; font-weight: 600; padding: 8px 20px; }
QPushButton[role="primary"]:hover { background: @ACCENT_HOVER@; border-color: @ACCENT_HOVER@; }
QPushButton[role="primary"]:pressed { background: @ACCENT_PRESSED@; border-color: @ACCENT_PRESSED@; }
QPushButton[role="primary"]:disabled { background: @BORDER@; border-color: @BORDER@; color: @DISABLED@; }
QPushButton[role="flat"] { background: transparent; border: 1px solid transparent; }
QPushButton[role="flat"]:hover { background: @HOVER@; border-color: transparent; }
QPushButton[role="danger"] { color: @DANGER@; border-color: @DANGER@; }
QPushButton[role="danger"]:hover { background: @DANGER_TINT@; }
QPushButton[confirmed="true"] { color: @SUCCESS@; border-color: @SUCCESS@; }
QPushButton[role="primary"][confirmed="true"] { background: @ACCENT@; border-color: @ACCENT@; color: @ACCENT_TEXT@; }

QToolButton { border: 1px solid transparent; border-radius: 8px; padding: 5px; background: transparent; color: @TEXT@; }
QToolButton:hover { background: @HOVER@; }
QToolButton:pressed { background: @PRESSED@; }
QToolButton:checked { background: @ACCENT_TINT@; }
QToolButton:disabled { color: @DISABLED@; }
QToolButton#AccountButton { border: 1px solid @BORDER@; border-radius: 15px; padding: 3px 14px 3px 4px; font-weight: 600; }
QToolButton#AccountButton:hover { background: @HOVER@; border-color: @BORDER_STRONG@; }
QToolButton#LangButton { font-weight: 600; min-width: 26px; }
QToolButton#LangButton:checked { color: @ACCENT@; background: @ACCENT_TINT@; }

QStatusBar { background: @WINDOW@; border-top: 1px solid @BORDER@; color: @SUBTLE@; }
QStatusBar::item { border: none; }
QStatusBar QLabel { background: transparent; }

QLineEdit, QPlainTextEdit, QTextEdit { background: @INPUT@; color: @TEXT@; border: 1px solid @BORDER_STRONG@; border-radius: 8px; padding: 5px 8px; selection-background-color: @ACCENT@; selection-color: @ACCENT_TEXT@; }
QLineEdit:focus, QPlainTextEdit:focus, QTextEdit:focus { border: 1px solid @ACCENT@; }
QLineEdit:disabled, QPlainTextEdit:disabled, QTextEdit:disabled { color: @DISABLED@; background: transparent; border-color: @BORDER@; }
QLineEdit[invalid="true"], QPlainTextEdit[invalid="true"] { border: 1px solid @DANGER@; }
QLineEdit:read-only { background: transparent; }
QPlainTextEdit#ConsoleView:focus { border: 1px solid @BORDER@; }

QListView, QTreeView, QTableView { background: @INPUT@; alternate-background-color: @ALT@; border: 1px solid @BORDER@; border-radius: 10px; outline: 0; selection-background-color: @ACCENT_TINT_STRONG@; selection-color: @TEXT@; }
QListView::item, QTreeView::item, QTableView::item { padding: 4px 6px; border-radius: 6px; }
QTreeView::item, QTableView::item { border-radius: 0; }
QListView::item:hover, QTreeView::item:hover, QTableView::item:hover { background: @HOVER@; }
QListView::item:selected, QTreeView::item:selected, QTableView::item:selected { background: @ACCENT_TINT_STRONG@; color: @TEXT@; }
QHeaderView::section { background: transparent; color: @SUBTLE@; border: none; border-bottom: 1px solid @BORDER@; padding: 6px 8px; font-weight: 600; }
QHeaderView { background: transparent; }
QTableCornerButton::section { background: transparent; border: none; }

QScrollBar:vertical { background: transparent; width: 12px; margin: 2px; }
QScrollBar::handle:vertical { background: @SCROLL@; border-radius: 4px; min-height: 30px; margin: 0 2px; }
QScrollBar::handle:vertical:hover { background: @SCROLL_HOVER@; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; background: none; border: none; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }
QScrollBar:horizontal { background: transparent; height: 12px; margin: 2px; }
QScrollBar::handle:horizontal { background: @SCROLL@; border-radius: 4px; min-width: 30px; margin: 2px 0; }
QScrollBar::handle:horizontal:hover { background: @SCROLL_HOVER@; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; background: none; border: none; }
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: none; }

QTabWidget::pane { border: none; top: 8px; }
QTabBar { background: transparent; }
QTabBar::tab { background: transparent; color: @SUBTLE@; padding: 8px 12px; margin: 0 2px 0 0; border: none; border-radius: 8px; }
QTabBar::tab:hover { background: @HOVER@; color: @TEXT@; }
QTabBar::tab:selected { background: @ACCENT_TINT@; color: @ACCENT@; font-weight: 600; }

QGroupBox { background: transparent; border: 1px solid @BORDER@; border-radius: 12px; margin-top: 14px; padding: 14px 12px 12px 12px; }
QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: 14px; padding: 0 6px; color: @SUBTLE@; }

QSplitter::handle { background: transparent; }
QSplitter::handle:horizontal { width: 10px; }
QSplitter::handle:vertical { height: 10px; }

QMenu { background: @CARD@; border: 1px solid @BORDER_STRONG@; padding: 4px; }
QMenu::item { padding: 6px 20px 6px 12px; border-radius: 6px; }
QMenu::item:selected { background: @ACCENT_TINT_STRONG@; color: @TEXT@; }
QMenu::item:disabled { color: @DISABLED@; }
QMenu::separator { height: 1px; background: @BORDER@; margin: 5px 8px; }

QCheckBox, QRadioButton { spacing: 8px; }
)QSS";

QString points(qreal base, qreal factor)
{
    return QString::number(base * factor, 'f', 1) + QStringLiteral("pt");
}

} // namespace

ThemeManager::ThemeManager(QObject* parent)
    : QObject(parent)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(60);
    connect(&m_debounce, &QTimer::timeout, this, &ThemeManager::apply);
    qApp->installEventFilter(this);
}

bool ThemeManager::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == qApp
        && (event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::ApplicationFontChange)) {
        m_debounce.start();
    }
    return QObject::eventFilter(watched, event);
}

void ThemeManager::apply()
{
    const QString sheet = buildStyleSheet(QGuiApplication::palette(), QGuiApplication::font());
    if (sheet == m_applied) {
        return;  // also breaks any palette-change -> style-sheet -> palette-change loop
    }
    m_applied = sheet;
    qApp->setStyleSheet(sheet);
    emit themeChanged();
}

QString ThemeManager::buildStyleSheet(const QPalette& p, const QFont& font)
{
    using namespace theme;
    const bool dark = isDark(p);
    const QColor accentColor = accent(p);
    const QColor cardColor = card(p);
    const QColor textColor = text(p);
    const QColor windowColor = window(p);

    const qreal baseSize = font.pointSizeF() > 0 ? font.pointSizeF() : 10.0;
    const QColor accentHover = mix(accentColor, dark ? QColor(Qt::white) : QColor(Qt::black), 0.14);
    const QColor accentPressed = mix(accentColor, dark ? QColor(Qt::black) : QColor(Qt::black), 0.22);

    const QHash<QString, QString> tokens{
        {QStringLiteral("WINDOW"), hex(windowColor)},
        {QStringLiteral("CARD"), hex(cardColor)},
        {QStringLiteral("TEXT"), hex(textColor)},
        {QStringLiteral("SUBTLE"), hex(subtleText(p))},
        {QStringLiteral("DISABLED"), hex(p.color(QPalette::Disabled, QPalette::WindowText))},
        {QStringLiteral("BORDER"), hex(border(p))},
        {QStringLiteral("BORDER_STRONG"), hex(borderStrong(p))},
        {QStringLiteral("RAIL"), hex(dark ? mix(windowColor, Qt::black, 0.22) : mix(windowColor, textColor, 0.05))},
        {QStringLiteral("BUTTON"), hex(dark ? mix(cardColor, Qt::white, 0.05) : mix(cardColor, windowColor, 0.5))},
        {QStringLiteral("INPUT"), hex(input(p))},
        {QStringLiteral("ALT"), rgba(withAlpha(textColor, 10))},
        {QStringLiteral("CONSOLE_BG"), hex(dark ? mix(windowColor, Qt::black, 0.45) : mix(base(p), textColor, 0.05))},
        {QStringLiteral("ACCENT"), hex(accentColor)},
        {QStringLiteral("ACCENT_TEXT"), hex(accentText(p))},
        {QStringLiteral("ACCENT_HOVER"), hex(accentHover)},
        {QStringLiteral("ACCENT_PRESSED"), hex(accentPressed)},
        {QStringLiteral("ACCENT_TINT"), rgba(withAlpha(accentColor, 38))},
        {QStringLiteral("ACCENT_TINT_STRONG"), rgba(withAlpha(accentColor, 72))},
        {QStringLiteral("HOVER"), rgba(withAlpha(textColor, 24))},
        {QStringLiteral("PRESSED"), rgba(withAlpha(textColor, 44))},
        {QStringLiteral("SCROLL"), rgba(withAlpha(textColor, 70))},
        {QStringLiteral("SCROLL_HOVER"), rgba(withAlpha(textColor, 120))},
        {QStringLiteral("SUCCESS"), hex(success(p))},
        {QStringLiteral("SUCCESS_TINT"), rgba(withAlpha(success(p), 36))},
        {QStringLiteral("WARNING"), hex(warning(p))},
        {QStringLiteral("WARNING_TINT"), rgba(withAlpha(warning(p), 40))},
        {QStringLiteral("DANGER"), hex(danger(p))},
        {QStringLiteral("DANGER_TINT"), rgba(withAlpha(danger(p), 34))},
        {QStringLiteral("FS_TITLE"), points(baseSize, 1.7)},
        {QStringLiteral("FS_HEADING"), points(baseSize, 1.18)},
        {QStringLiteral("FS_SMALL"), points(baseSize, 0.88)},
    };

    QString sheet = QString::fromLatin1(kStyleTemplate);
    for (auto it = tokens.constBegin(); it != tokens.constEnd(); ++it) {
        sheet.replace(QLatin1Char('@') + it.key() + QLatin1Char('@'), it.value());
    }
    return sheet;
}

} // namespace rl
