#pragma once
#include <QAbstractTableModel>
#include <QMutex>
#include <QSet>
#include <QWidget>
#include <functional>
#include "db.h"
// Lebt in einem eigenen Thread; das Fenster wartet nie auf die Datenbank.
class DbWorker : public QObject {
    Q_OBJECT
public:
    void open(const DbConfig &c, const QString &password);
    void query(int id, const QString &sql, int limit);
    void setWritable(bool w);
    void cancel(); // aus jedem Thread aufrufbar
signals:
    void opened(QString error, bool needsPassword, QString note);
    void result(int id, DbResult r);
    void writable(bool w, QString error);
private:
    QString connectNow(bool *need);
    std::shared_ptr<DbDriver> m_d; QMutex m_mtx; DbConfig m_cfg; QString m_pw; bool m_write = false;
};
class DbModel : public QAbstractTableModel {
public:
    using QAbstractTableModel::QAbstractTableModel;
    DbResult r; int offset = 0; QSet<int> editable; std::function<void(int row, int col, const QString &text)> edited;
    Qt::ItemFlags flags(const QModelIndex &i) const override { auto f = QAbstractTableModel::flags(i); return editable.contains(i.column()) ? f | Qt::ItemIsEditable : f; }
    bool setData(const QModelIndex &i, const QVariant &v, int role) override { if (role != Qt::EditRole || v.toString() == r.rows[i.row()][i.column()]) return false; edited(i.row(), i.column(), v.toString()); return false; } // die Datenbank liefert den neuen Stand
    void set(DbResult n, int off) { beginResetModel(); r = std::move(n); offset = off; endResetModel(); }
    int rowCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : r.rows.size(); }
    int columnCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : r.cols.size(); }
    QVariant data(const QModelIndex &i, int role) const override;
    QVariant headerData(int s, Qt::Orientation o, int role) const override;
};
class QListWidget; class QTableView; class QLabel; class QPlainTextEdit; class QToolButton; class QCheckBox; class QLineEdit; class QPushButton;
class DbView : public QWidget {
    Q_OBJECT
public:
    explicit DbView(QWidget *p = nullptr);
    ~DbView() override;
    void openConnection(const DbConfig &c, const QString &password = {});
    void focusMain();
    QListWidget *tables() { return m_tables; }
    DbModel *model() { return m_model; }
    QString statusText() const;
    void runSql(const QString &sql);
    void applyPrefs();
    struct Column { QString name, type, def; bool key, required; };
    const QList<Column> &columns() const { return m_cols; }
    bool canEdit() const; // Tabelle offen und mit Primaerschluessel
    void insertRow(const QList<std::pair<QString, QString>> &values); void updateCell(int row, int col, const QString &text); void deleteRows(QList<int> rows); // null-QString = NULL
    void allowWriting(bool on);
    void refresh() { if (m_plain.isEmpty()) loadTables(); else { m_cols.clear(); browse(); } } // ein Agent hat etwas geaendert
signals:
    void message(QString);
private:
    void browse(); void loadTables(); void connectNow(const QString &pw); void copySelection();
    bool wantWrite(); void addRow(); void write(const QString &sql); QString literal(const QString &v) const, where(int row) const; void updateEdit(); void cellMenu(QPoint p);
    enum { QTables = 1, QBrowse, QSql, QColumns, QWrite };
    QList<Column> m_cols; bool m_canWrite = false; QString m_dirty; QPushButton *m_add, *m_del;
    int m_page = 200;
    DbConfig m_cfg; DbWorker *m_w; class QThread *m_t; DbModel *m_model;
    QListWidget *m_tables; QLineEdit *m_filter; QTableView *m_view; QPlainTextEdit *m_sql; QLabel *m_status;
    QPushButton *m_run, *m_stop; QWidget *m_left, *m_box; QToolButton *m_prev, *m_next; QCheckBox *m_write;
    QString m_table, m_schema, m_plain, m_order; bool m_desc = false; int m_off = 0, m_seq = 0;
};
