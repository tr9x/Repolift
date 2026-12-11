/*
 * RepoLift — language manager implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "core/LanguageManager.hpp"

#include "core/Settings.hpp"

#include <QCoreApplication>
#include <QLibraryInfo>
#include <QLocale>

namespace rl {

LanguageManager::LanguageManager(Settings* settings, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
{
}

QString LanguageManager::code(Language language)
{
    return language == Language::Polish ? QStringLiteral("pl") : QStringLiteral("en");
}

Language LanguageManager::fromCode(const QString& code)
{
    return code.startsWith(QLatin1String("en"), Qt::CaseInsensitive) ? Language::English : Language::Polish;
}

void LanguageManager::applySaved()
{
    const QString saved = m_settings->get<QString>(keys::kLanguage, QStringLiteral("pl"));
    install(fromCode(saved));
    m_installed = true;
}

void LanguageManager::apply(Language language)
{
    if (m_installed && language == m_current) {
        return;
    }
    install(language);
    m_installed = true;
    m_settings->set(keys::kLanguage, code(language));
    emit languageChanged(language);
}

void LanguageManager::install(Language language)
{
    QCoreApplication::removeTranslator(&m_appTranslator);
    QCoreApplication::removeTranslator(&m_qtTranslator);

    const QLocale locale = (language == Language::Polish) ? QLocale(QLocale::Polish, QLocale::Poland)
                                                          : QLocale(QLocale::English, QLocale::UnitedStates);
    QLocale::setDefault(locale);

    if (m_appTranslator.load(QStringLiteral(":/i18n/app_%1.qm").arg(code(language)))) {
        QCoreApplication::installTranslator(&m_appTranslator);
    }
    // Standard dialog texts of Qt itself (file dialog, "Cancel", ...), when installed on the system.
    if (m_qtTranslator.load(locale, QStringLiteral("qtbase"), QStringLiteral("_"),
                            QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
        QCoreApplication::installTranslator(&m_qtTranslator);
    }
    m_current = language;
}

} // namespace rl
