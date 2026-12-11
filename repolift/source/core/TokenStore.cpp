/*
 * RepoLift — token storage implementation (qtkeychain).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "core/TokenStore.hpp"

#include "core/AppInfo.hpp"

#include <qt6keychain/keychain.h>

namespace rl {

namespace {
const QString kEntryKey = QStringLiteral("github-token");
}

TokenStore::TokenStore(QObject* parent)
    : QObject(parent)
{
}

void TokenStore::load()
{
    auto* job = new QKeychain::ReadPasswordJob(QString(app::kDisplayName), this);
    job->setKey(kEntryKey);
    connect(job, &QKeychain::Job::finished, this, [this, job] {
        const QKeychain::Error error = job->error();
        if (error == QKeychain::NoError) {
            m_token = job->textData().trimmed();
            m_persistent = !m_token.isEmpty();
            emit tokenChanged();
            emit operationFinished(Operation::Load, true, QString());
        } else if (error == QKeychain::EntryNotFound) {
            emit operationFinished(Operation::Load, true, QString());
        } else {
            emit operationFinished(Operation::Load, false, job->errorString());
        }
    });
    job->start();
}

void TokenStore::save(const QString& token)
{
    const QString cleaned = token.trimmed();
    m_token = cleaned;
    m_persistent = false;
    emit tokenChanged();

    auto* job = new QKeychain::WritePasswordJob(QString(app::kDisplayName), this);
    job->setKey(kEntryKey);
    job->setTextData(cleaned);
    connect(job, &QKeychain::Job::finished, this, [this, job] {
        const bool ok = job->error() == QKeychain::NoError;
        m_persistent = ok;
        emit operationFinished(Operation::Save, ok, ok ? QString() : job->errorString());
    });
    job->start();
}

void TokenStore::remove()
{
    m_token.clear();
    m_persistent = false;
    emit tokenChanged();

    auto* job = new QKeychain::DeletePasswordJob(QString(app::kDisplayName), this);
    job->setKey(kEntryKey);
    connect(job, &QKeychain::Job::finished, this, [this, job] {
        const QKeychain::Error error = job->error();
        const bool ok = (error == QKeychain::NoError || error == QKeychain::EntryNotFound);
        emit operationFinished(Operation::Remove, ok, ok ? QString() : job->errorString());
    });
    job->start();
}

} // namespace rl
