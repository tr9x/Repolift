/*
 * RepoLift — generated project files: .gitignore, LICENSE and README.md.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/ProjectScanner.hpp"

#include <QString>
#include <QStringList>

namespace rl {

enum class LicenseKind { None, Mit, Gpl3, Apache2 };

namespace templates {

/// Language specific block + common block (secrets, editors, OS leftovers).
[[nodiscard]] QString gitignore(ProjectKind kind);

/// Full license text. MIT gets the year and holder filled in; GPLv3 and Apache 2.0 are the official texts.
[[nodiscard]] QString license(LicenseKind kind, int year, const QString& holder);

[[nodiscard]] QString readme(const QString& name, const QString& description, LicenseKind license, bool polish);

/// Appends `rules` (skipping duplicates) to an existing .gitignore text; always ends with a newline.
[[nodiscard]] QString appendIgnoreRules(const QString& existing, const QStringList& rules);

/// Anchored, escaped .gitignore rule that matches exactly this relative path ("/dir/file.bin").
[[nodiscard]] QString ignoreRuleForPath(const QString& relativePath);

} // namespace templates

} // namespace rl
