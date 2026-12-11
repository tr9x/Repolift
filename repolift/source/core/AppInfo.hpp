/*
 * RepoLift — application-wide constants (name, author, support data, limits).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QCoreApplication>
#include <QLatin1String>
#include <QString>

#include <cstdint>

namespace rl::app {

inline constexpr QLatin1String kDisplayName{"RepoLift"};
inline constexpr QLatin1String kPackageName{"repolift"};
inline constexpr QLatin1String kOrganization{"Z3r0x30"};
inline constexpr QLatin1String kAuthorName{"Kowolik Krzysztof"};
inline constexpr QLatin1String kAuthorPlain{"Kowolik Krzysztof (Z3r[0x30])"};

// Handle with red square brackets, exactly as required by the author branding.
inline constexpr QLatin1String kAuthorHandleHtml{
    "Z3r<span style=\"color:#E53935; font-weight:bold;\">[</span>0x30"
    "<span style=\"color:#E53935; font-weight:bold;\">]</span>"};

// Voluntary support (bank transfer) data.
inline constexpr QLatin1String kIban{"PL 15 1050 1243 1000 0090 6374 2739"};
inline constexpr QLatin1String kBic{"INGBPLPW"};

// Useful web addresses.
inline constexpr QLatin1String kSshKeysUrl{"https://github.com/settings/keys"};
inline constexpr QLatin1String kClassicTokenUrl{
    "https://github.com/settings/tokens/new?scopes=repo,admin:public_key&description=RepoLift"};
inline constexpr QLatin1String kFineGrainedTokenUrl{
    "https://github.com/settings/personal-access-tokens/new"};

// GitHub file size limits (GitHub uses MiB although it prints "MB").
inline constexpr std::int64_t kLargeFileWarnBytes = 50LL * 1024 * 1024;
inline constexpr std::int64_t kLargeFileBlockBytes = 100LL * 1024 * 1024;

[[nodiscard]] inline QString version()
{
    return QCoreApplication::applicationVersion();
}

[[nodiscard]] inline QString userAgent()
{
    return QStringLiteral("RepoLift/%1").arg(version());
}

} // namespace rl::app
