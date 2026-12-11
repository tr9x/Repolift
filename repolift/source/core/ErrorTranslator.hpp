/*
 * RepoLift — turns raw git / ssh / GitHub API errors into friendly, actionable hints.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/Notifier.hpp"

#include <QCoreApplication>
#include <QString>

#include <optional>

namespace rl {

/// One-click remedies that FixExecutor knows how to perform.
enum class FixKind {
    None,
    OpenKeysSettings,
    OpenTokenSettings,
    OpenIdentitySettings,
    PullWithMerge,
    PullUnrelatedHistories,
    AbortMerge,
    SwitchRemoteToSsh,
    TrustDirectory,
    ForgetKnownHost,
    ShowConsole
};

struct ErrorHint {
    Severity severity = Severity::Error;
    QString title;
    QString message;
    FixKind fix = FixKind::None;
    QString fixLabel;
};

class ErrorTranslator {
    Q_DECLARE_TR_FUNCTIONS(ErrorTranslator)
public:
    /// `output` is the combined stdout/stderr of the failed command (or an API error summary).
    /// Returns nothing when no known pattern matches.
    [[nodiscard]] static std::optional<ErrorHint> translate(const QString& output);

    /// Last line of defence: first meaningful line of the output as the message.
    [[nodiscard]] static ErrorHint generic(const QString& operation, const QString& output);
};

} // namespace rl
