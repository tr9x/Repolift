/*
 * RepoLift — entry point.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "core/AppInfo.hpp"
#include "core/AskpassHelper.hpp"
#include "ui/MainWindow.hpp"

#include <QApplication>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QString>
#include <QStringList>
#include <QTimer>

#ifndef PROJECT_VERSION
#error "PROJECT_VERSION must be defined by CMakeLists.txt (project(... VERSION ...))"
#endif

int main(int argc, char* argv[])
{
    // ssh / ssh-keygen start this very executable to ask for a passphrase (SSH_ASKPASS):
    // answer immediately, without a window and without an event loop.
    if (rl::askpass::isHelperInvocation()) {
        return rl::askpass::runHelper();
    }

    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QString(rl::app::kOrganization));
    QCoreApplication::setApplicationName(QString(rl::app::kPackageName));
    QCoreApplication::setApplicationVersion(QStringLiteral(PROJECT_VERSION));
    // KDE Plasma 6 on Wayland matches the window with repolift.desktop (taskbar icon, grouping).
    QGuiApplication::setDesktopFileName(QStringLiteral("repolift"));
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/repolift.svg")));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Upload local folders to GitHub, sync and release - with SSH keys only."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("folder"), QStringLiteral("Project folder to open on start."),
                                 QStringLiteral("[folder]"));
    parser.process(app);

    rl::MainWindow window;
    window.show();

    const QStringList arguments = parser.positionalArguments();
    if (!arguments.isEmpty()) {
        const QString folder = arguments.first();
        QTimer::singleShot(0, &window, [&window, folder] { window.openFolder(folder); });
    }
    return QApplication::exec();
}
