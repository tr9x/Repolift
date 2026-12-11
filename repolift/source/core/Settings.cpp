/*
 * RepoLift — QSettings wrapper implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "core/Settings.hpp"

#include "core/AppInfo.hpp"

namespace rl {

Settings::Settings(QObject* parent)
    : QObject(parent)
    , m_store(QSettings::NativeFormat, QSettings::UserScope, QString(app::kOrganization), QString(app::kPackageName))
{
}

void Settings::set(QLatin1String key, const QVariant& value)
{
    m_store.setValue(QString(key), value);
}

void Settings::remove(QLatin1String key)
{
    m_store.remove(QString(key));
}

void Settings::pushRecent(QLatin1String key, const QString& path, int limit)
{
    QStringList list = get<QStringList>(key);
    list.removeAll(path);
    list.prepend(path);
    while (list.size() > limit) {
        list.removeLast();
    }
    set(key, list);
}

void Settings::sync()
{
    m_store.sync();
}

} // namespace rl
