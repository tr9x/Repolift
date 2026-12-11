/*
 * RepoLift — runtime language switching (Polish / English) with embedded translations.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QObject>
#include <QString>
#include <QTranslator>

namespace rl {

class Settings;

enum class Language { Polish, English };

/// Installs the translators compiled into the executable (":/i18n/app_pl.qm", ":/i18n/app_en.qm").
/// Installing a translator makes Qt send QEvent::LanguageChange to every widget, which
/// then runs its retranslateUi() — so the whole UI changes at once, without a restart.
class LanguageManager : public QObject {
    Q_OBJECT
public:
    explicit LanguageManager(Settings* settings, QObject* parent = nullptr);

    [[nodiscard]] Language current() const { return m_current; }

    /// Startup: the saved language, or Polish on the very first launch.
    void applySaved();
    void apply(Language language);

    [[nodiscard]] static QString code(Language language);
    [[nodiscard]] static Language fromCode(const QString& code);

signals:
    void languageChanged(rl::Language language);

private:
    void install(Language language);

    Settings* m_settings;
    QTranslator m_appTranslator;
    QTranslator m_qtTranslator;
    Language m_current = Language::Polish;
    bool m_installed = false;
};

} // namespace rl
