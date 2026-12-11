/*
 * RepoLift — table model of the user's GitHub repositories (list view of the "My repositories" page).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/GitHubApi.hpp"

#include <QAbstractTableModel>
#include <QList>
#include <QSortFilterProxyModel>

namespace rl {

class RepoModel : public QAbstractTableModel {
    Q_OBJECT
public:
    enum Column { ColumnName = 0, ColumnVisibility, ColumnLanguage, ColumnUpdated, ColumnCount };
    /// SortRole gives a value that sorts correctly (lower-case text, numbers, seconds since epoch).
    /// SearchRole gives the lower-case text the filter looks at.
    enum Role { SortRole = Qt::UserRole + 1, SearchRole };

    explicit RepoModel(QObject* parent = nullptr);

    void setRepositories(QList<RepoInfo> repositories);
    /// Replaces the entry with the same id (after the visibility changed).
    void replaceRepository(const RepoInfo& repository);
    [[nodiscard]] const RepoInfo* repositoryAt(int row) const;
    [[nodiscard]] int rowForId(qint64 id) const;
    [[nodiscard]] int repositoryCount() const { return static_cast<int>(m_repos.size()); }
    /// Re-emits header and texts after a language change.
    void retranslate();

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] int columnCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    [[nodiscard]] QVariant headerData(int section, Qt::Orientation orientation,
                                      int role = Qt::DisplayRole) const override;

private:
    QList<RepoInfo> m_repos;
};

/// Text search + visibility/kind filter over a RepoModel.
class RepoFilterProxy : public QSortFilterProxyModel {
    Q_OBJECT
public:
    enum class Mode { All = 0, Public, Private, Forks, Archived, Writable };

    explicit RepoFilterProxy(QObject* parent = nullptr);

    void setSearchText(const QString& text);
    void setMode(Mode mode);

protected:
    [[nodiscard]] bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;

private:
    QString m_search;
    Mode m_mode = Mode::All;
};

} // namespace rl
