/*
 * RepoLift — bundle of shared services handed to the pages and dialogs.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

namespace rl {

class ActivityLog;
class FixExecutor;
class GitHubApi;
class GitService;
class LanguageManager;
class Notifier;
class ProcessRunner;
class Settings;
class SshManager;
class TokenStore;

/// Plain bundle of non-owning pointers; the services are owned by the main window.
struct AppContext {
    Settings* settings = nullptr;
    ActivityLog* log = nullptr;
    ProcessRunner* runner = nullptr;
    GitService* git = nullptr;
    GitHubApi* github = nullptr;
    TokenStore* tokens = nullptr;
    SshManager* ssh = nullptr;
    Notifier* notifier = nullptr;
    FixExecutor* fixes = nullptr;
    LanguageManager* language = nullptr;
};

} // namespace rl
