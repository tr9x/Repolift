/*
 * RepoLift — parsing of GitHub remote URLs (SSH / HTTPS forms).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/GitTypes.hpp"

#include <QRegularExpression>

namespace rl {

/// Understands git@github.com:o/r(.git), ssh://git@github.com/o/r, https://[user@]github.com/o/r(.git), git://...
[[nodiscard]] inline std::optional<RepoRef> parseGitHubRemote(const QString& url)
{
    static const QRegularExpression pattern(QStringLiteral(
        R"(^(?:git@|ssh://git@|https?://(?:[^@/\s]+@)?|git://)github\.com[:/]([^/\s]+)/([^/\s]+?)(?:\.git)?/?$)"));
    const QRegularExpressionMatch match = pattern.match(url.trimmed());
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    return RepoRef{match.captured(1), match.captured(2)};
}

[[nodiscard]] inline bool isHttpsRemote(const QString& url)
{
    return url.trimmed().startsWith(QLatin1String("https://"), Qt::CaseInsensitive)
           || url.trimmed().startsWith(QLatin1String("http://"), Qt::CaseInsensitive);
}

} // namespace rl
