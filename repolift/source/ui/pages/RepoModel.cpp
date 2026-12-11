/*
 * RepoLift — table model of the user's GitHub repositories.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/pages/RepoModel.hpp"

#include "core/Theme.hpp"

#include <QBrush>
#include <QGuiApplication>
#include <QLocale>

#include <utility>

namespace rl {

RepoModel::RepoModel(QObject* parent)
    : QAbstractTableModel(parent)
{
}

void RepoModel::setRepositories(QList<RepoInfo> repositories)
{
    beginResetModel();
    m_repos = std::move(repositories);
    endResetModel();
}

void RepoModel::replaceRepository(const RepoInfo& repository)
{
    const int row = rowForId(repository.id);
    if (row < 0) {
        return;
    }
    m_repos[row] = repository;
    emit dataChanged(index(row, 0), index(row, ColumnCount - 1));
}

const RepoInfo* RepoModel::repositoryAt(int row) const
{
    if (row < 0 || row >= m_repos.size()) {
        return nullptr;
    }
    return &m_repos.at(row);
}

int RepoModel::rowForId(qint64 id) const
{
    for (int row = 0; row < m_repos.size(); ++row) {
        if (m_repos.at(row).id == id) {
            return row;
        }
    }
    return -1;
}

void RepoModel::retranslate()
{
    emit headerDataChanged(Qt::Horizontal, 0, ColumnCount - 1);
    if (!m_repos.isEmpty()) {
        emit dataChanged(index(0, 0), index(static_cast<int>(m_repos.size()) - 1, ColumnCount - 1));
    }
}

int RepoModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_repos.size());
}

int RepoModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant RepoModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_repos.size()) {
        return {};
    }
    const RepoInfo& repo = m_repos.at(index.row());
    const int column = index.column();

    switch (role) {
    case Qt::DisplayRole:
        switch (column) {
        case ColumnName: return repo.name;
        case ColumnVisibility: return repo.isPrivate ? tr("Private") : tr("Public");
        case ColumnLanguage: return repo.language;
        case ColumnUpdated:
            return repo.updatedAt.isValid() ? QLocale().toString(repo.updatedAt.toLocalTime().date(), QLocale::ShortFormat)
                                            : QString();
        default: break;
        }
        break;
    case Qt::ToolTipRole: {
        QString tip = repo.fullName();
        if (!repo.description.isEmpty()) {
            tip += QLatin1Char('\n') + repo.description;
        }
        QStringList flags;
        if (repo.isFork) {
            flags << tr("Fork");
        }
        if (repo.isArchived) {
            flags << tr("Archived");
        }
        if (!flags.isEmpty()) {
            tip += QLatin1Char('\n') + flags.join(QStringLiteral(" · "));
        }
        if (repo.updatedAt.isValid()) {
            tip += QLatin1Char('\n') + tr("Updated: %1").arg(QLocale().toString(repo.updatedAt.toLocalTime(), QLocale::ShortFormat));
        }
        return tip;
    }
    case Qt::ForegroundRole:
        if (column == ColumnVisibility && repo.isPrivate) {
            return QBrush(theme::success(QGuiApplication::palette()));
        }
        if (column == ColumnName && repo.isArchived) {
            return QBrush(theme::subtleText(QGuiApplication::palette()));
        }
        break;
    case Qt::TextAlignmentRole:
        if (column == ColumnUpdated) {
            return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
        }
        break;
    case SortRole:
        switch (column) {
        case ColumnName: return repo.name.toLower();
        case ColumnVisibility: return repo.isPrivate ? 1 : 0;
        case ColumnLanguage: return repo.language.toLower();
        case ColumnUpdated: return repo.updatedAt.isValid() ? repo.updatedAt.toSecsSinceEpoch() : 0;
        default: break;
        }
        break;
    case SearchRole:
        return (repo.fullName() + QLatin1Char(' ') + repo.description + QLatin1Char(' ') + repo.language).toLower();
    default:
        break;
    }
    return {};
}

QVariant RepoModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QAbstractTableModel::headerData(section, orientation, role);
    }
    switch (section) {
    case ColumnName: return tr("Repository");
    case ColumnVisibility: return tr("Visibility");
    case ColumnLanguage: return tr("Language");
    case ColumnUpdated: return tr("Updated");
    default: break;
    }
    return {};
}

// --- filter proxy -------------------------------------------------------------------------------------------------

RepoFilterProxy::RepoFilterProxy(QObject* parent)
    : QSortFilterProxyModel(parent)
{
    setSortRole(RepoModel::SortRole);
    setSortCaseSensitivity(Qt::CaseInsensitive);
}

void RepoFilterProxy::setSearchText(const QString& text)
{
    m_search = text.trimmed().toLower();
    invalidate();
}

void RepoFilterProxy::setMode(Mode mode)
{
    m_mode = mode;
    invalidate();
}

bool RepoFilterProxy::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const
{
    const auto* repos = qobject_cast<const RepoModel*>(sourceModel());
    if (repos == nullptr) {
        return true;
    }
    const RepoInfo* repo = repos->repositoryAt(sourceRow);
    if (repo == nullptr) {
        return false;
    }
    switch (m_mode) {
    case Mode::All: break;
    case Mode::Public:
        if (repo->isPrivate) {
            return false;
        }
        break;
    case Mode::Private:
        if (!repo->isPrivate) {
            return false;
        }
        break;
    case Mode::Forks:
        if (!repo->isFork) {
            return false;
        }
        break;
    case Mode::Archived:
        if (!repo->isArchived) {
            return false;
        }
        break;
    case Mode::Writable:
        if (!repo->canPush) {
            return false;
        }
        break;
    }
    if (m_search.isEmpty()) {
        return true;
    }
    const QModelIndex index = repos->index(sourceRow, 0, sourceParent);
    const QString haystack = repos->data(index, RepoModel::SearchRole).toString();
    const QStringList words = m_search.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString& word : words) {
        if (!haystack.contains(word)) {
            return false;
        }
    }
    return true;
}

} // namespace rl
