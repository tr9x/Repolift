/*
 * RepoLift — message bus between pages and the main window (notices, status bar, navigation).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QObject>
#include <QString>

#include <functional>

namespace rl {

enum class Severity { Info, Success, Warning, Error };

enum class Page { NewProject = 0, LocalProject = 1, Repositories = 2, Settings = 3 };

enum class SettingsTab { Keys = 0, Token = 1, Identity = 2, Language = 3, About = 4 };

/// A message shown in the notice bar at the top of the window, optionally with a one-click action.
struct Notice {
    Severity severity = Severity::Info;
    QString title;
    QString message;
    QString actionLabel;
    std::function<void()> action;
    /// Optional: rewrites title, message and actionLabel in the current UI language. The notice bar
    /// calls it when the language changes; a notice without it is dismissed instead of staying
    /// on screen in the previous language.
    std::function<void(Notice&)> retranslate;
};

class Notifier : public QObject {
    Q_OBJECT
public:
    explicit Notifier(QObject* parent = nullptr)
        : QObject(parent)
    {
    }

    void post(const Notice& notice) { emit noticePosted(notice); }
    void clear() { emit noticeCleared(); }
    void status(const QString& text, int timeoutMs = 6000) { emit statusMessage(text, timeoutMs); }
    void navigate(Page page) { emit navigateRequested(page); }
    void openSettings(SettingsTab tab) { emit settingsRequested(tab); }
    void openLocalProject(const QString& folder) { emit localProjectRequested(folder); }
    void openNewProject(const QString& folder) { emit newProjectRequested(folder); }
    void showConsole(bool expand = true) { emit consoleRequested(expand); }

    void notify(Severity severity, const QString& title, const QString& message = {})
    {
        Notice notice;
        notice.severity = severity;
        notice.title = title;
        notice.message = message;
        post(notice);
    }

signals:
    void noticePosted(const rl::Notice& notice);
    void noticeCleared();
    void statusMessage(const QString& text, int timeoutMs);
    void navigateRequested(rl::Page page);
    void settingsRequested(rl::SettingsTab tab);
    void localProjectRequested(const QString& folder);
    void newProjectRequested(const QString& folder);
    void consoleRequested(bool expand);
};

} // namespace rl
