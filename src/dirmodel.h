#pragma once
#include <QAbstractTableModel>
#include <QHash>
#include <QList>
#include <QSet>
#include <atomic>
#include <functional>
#include <memory>
struct Entry {
    QString dir, name;
    qint64 size = 0, mtime = 0;
    quint32 mode = 0;
    bool isDir = false, isLink = false, open = false; // open: in der Liste aufgeklappt
    int depth = 0;
    QStringList tags;
    QString path() const { return dir.endsWith('/') ? dir + name : dir + '/' + name; }
    bool operator==(const Entry &) const = default;
};
using Entries = QList<Entry>;
using Cancel = std::shared_ptr<std::atomic<bool>>;
enum Column { ColName, ColDate, ColSize, ColKind, ColCount };
struct LoadResult { Entries entries; QString error; };

bool isRemotePath(const QString &path);
QString s3Root(); bool isS3Path(const QString &path);
bool isBucketPath(const QString &path); // der Bucket selbst, nicht sein Inhalt
bool toTrash(const QString &path);      // false: hier gibt es keinen Papierkorb
QString kindOf(const Entry &e);
QString iconOf(const Entry &e);
QString humanSize(qint64 b);
QString humanDate(qint64 t);
void reloadFormats(); // nach geaenderten Einstellungen, nur im GUI-Thread
QString shownName(const Entry &e);
QString extOf(const QString &name);
bool isArchive(const QString &name);

// Alles Folgende ist threadsicher und laeuft im Hintergrund.
LoadResult loadDir(const QString &path, bool hidden, int col, Qt::SortOrder o, const Cancel &c, const QSet<QString> &expanded = {});
LoadResult loadTag(const QString &tag, int col, Qt::SortOrder o, const Cancel &c);
void sortEntries(Entries &e, int col, Qt::SortOrder o);
// Liefert Treffer paketweise; gibt true zurueck, wenn das Limit erreicht wurde.
bool searchTree(const QString &root, const QString &needle, bool hidden, const Cancel &c,
                const std::function<void(Entries)> &emitBatch, int limit = 5000);

class DirModel : public QAbstractTableModel {
    Q_OBJECT
public:
    using QAbstractTableModel::QAbstractTableModel;
    int rowCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : m_view.size(); }
    int columnCount(const QModelIndex & = {}) const override { return ColCount; }
    QVariant data(const QModelIndex &i, int role) const override;
    QVariant headerData(int s, Qt::Orientation o, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &i) const override;
    bool setData(const QModelIndex &i, const QVariant &v, int role) override;
    const Entry &at(int row) const { return m_all[m_view[row]]; }
    const Entries &all() const { return m_all; }
    void setEntries(Entries e);
    void append(const Entries &e);
    void setFilter(const QString &f);
    QString filter() const { return m_filter; }
    int rowOf(const QString &path) const;
    std::function<bool(const Entry &)> want; // Dateiauswahl: nur passende Dateien zeigen
    void refilter() { beginResetModel(); rebuild(); endResetModel(); }
    QString root; // fuer die Zuordnung des Git-Status
    void setGit(QHash<QString, char> g) { if (g == m_git) return; m_git = std::move(g); emit gitChanged(); }
    char git(const Entry &e) const { return m_git.isEmpty() || root.isEmpty() ? 0 : m_git.value(e.path().mid(root == "/" ? 1 : root.size() + 1), 0); }
signals:
    void renameRequested(const QString &path, const QString &name);
    void gitChanged();
private:
    void rebuild();
    bool fits(const Entry &e) const { return (m_filter.isEmpty() || e.name.contains(m_filter, Qt::CaseInsensitive)) && (!want || want(e)); }
    Entries m_all;
    QList<int> m_view;
    QString m_filter;
    QHash<QString, char> m_git;
};
