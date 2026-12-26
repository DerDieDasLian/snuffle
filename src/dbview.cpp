#include "i18n.h"
#include "dbview.h"
#include "settings.h"
#include "theme.h"
#include <QApplication>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QMenu>
#include <QScrollArea>
#include <QClipboard>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QSplitter>
#include <QTableView>
#include <QThread>
#include <QToolButton>
#include <QVBoxLayout>
QString DbWorker::connectNow(bool *need) {
    auto d = DbDriver::make(m_cfg.kind);
    QString e = d->open(m_cfg, m_pw, need);
    QMutexLocker l(&m_mtx); m_d = e.isEmpty() ? d : nullptr;
    return e;
}
void DbWorker::cancel() { std::shared_ptr<DbDriver> d; { QMutexLocker l(&m_mtx); d = m_d; } if (d) d->cancel(); }
void DbWorker::open(const DbConfig &c, const QString &password) {
    m_cfg = c; m_write = false; m_pw = password.isEmpty() ? Db::password(c) : password;
    bool need = false; QString e = connectNow(&need), note;
    if (e.isEmpty() && !m_pw.isEmpty()) note = Db::remember(c, m_pw);
    emit opened(e, need, note);
}
void DbWorker::setWritable(bool w) {
    QString e = m_d ? m_d->setWritable(w) : L("Not connected");
    if (e.isEmpty()) m_write = w;
    emit writable(m_write, e);
}
void DbWorker::query(int id, const QString &sql, int limit) {
    QElapsedTimer t; t.start(); DbResult out; bool need = false;
    if (!m_d) { QString e = m_cfg.name.isEmpty() ? L("Not connected") : connectNow(&need); if (!e.isEmpty()) { out.error = e; emit result(id, out); return; } }
    out = m_d->run(sql, limit, m_write);
    // Neon und andere legen ruhende Datenbanken schlafen: beim Lesen einmal still neu verbinden
    if (out.lost) { QString e = connectNow(&need); if (e.isEmpty() && !m_write) out = m_d->run(sql, limit, false); }
    out.ms = t.nsecsElapsed() / 1e6;
    emit result(id, out);
}

QVariant DbModel::data(const QModelIndex &i, int role) const {
    if (!i.isValid()) return {};
    const QString &v = r.rows[i.row()][i.column()];
    if (role == Qt::DisplayRole) return v.isNull() ? "NULL" : v.left(300).replace('\n', ' ');
    if (role == Qt::EditRole) return v;
    if (role == Qt::ToolTipRole && v.size() > 40) return v.left(2000).toHtmlEscaped();
    if (role == Qt::ForegroundRole && v.isNull()) return Theme::get().dim;
    return {};
}
QVariant DbModel::headerData(int s, Qt::Orientation o, int role) const {
    if (role != Qt::DisplayRole) return {};
    return o == Qt::Horizontal ? QVariant(r.cols.value(s)) : QVariant(offset + s + 1);
}

DbView::DbView(QWidget *p) : QWidget(p) {
    qRegisterMetaType<DbResult>();
    m_t = new QThread(this);
    m_w = new DbWorker;
    m_w->moveToThread(m_t);
    connect(m_t, &QThread::finished, m_w, &QObject::deleteLater);
    m_t->start();
    m_model = new DbModel(this);
    m_filter = new QLineEdit; m_filter->setPlaceholderText(L("Filter tables"));
    m_tables = new QListWidget; m_tables->setUniformItemSizes(true);
    auto *left = m_left = new QWidget; left->setMinimumWidth(150); auto *ll = new QVBoxLayout(left); ll->setContentsMargins(8, 8, 8, 0); ll->addWidget(m_filter); ll->addWidget(m_tables);
    m_sql = new QPlainTextEdit; m_sql->setObjectName("sql"); m_sql->setPlaceholderText(L("Enter SQL, run it with Ctrl+Enter"));
    m_sql->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont)); m_sql->setFixedHeight(76); m_sql->setTabChangesFocus(true);
    m_run = new QPushButton(L("Run")); m_stop = new QPushButton(L("Cancel")); m_stop->setEnabled(false);
    m_write = new QCheckBox(L("Allow writing"));
    m_view = new QTableView; m_view->setModel(m_model); m_view->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed); m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    m_view->setTabKeyNavigation(false); m_view->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel); m_view->setCornerButtonEnabled(false);
    m_view->verticalHeader()->setDefaultSectionSize(26); m_view->horizontalHeader()->setHighlightSections(false); m_view->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter); m_view->setWordWrap(false);
    m_status = new QLabel; m_status->setObjectName("dim"); m_status->setTextFormat(Qt::PlainText); m_status->setWordWrap(true);
    auto btn = [](const char *ic, const QString &tip) { auto *b = new QToolButton; b->setIcon(Theme::icon(ic)); b->setToolTip(tip); b->setAccessibleName(tip); b->setEnabled(false); return b; };
    m_prev = btn("back", L("Previous page")); m_next = btn("forward", L("Next page"));
    auto *row = new QHBoxLayout; row->addWidget(m_run); row->addWidget(m_stop); row->addWidget(m_write); row->addStretch();
    auto *foot = new QHBoxLayout; m_add = new QPushButton(L("Add row …")); m_del = new QPushButton(L("Delete rows …")); foot->addWidget(m_add); foot->addWidget(m_del); foot->addSpacing(6); foot->addWidget(m_status, 1); foot->addWidget(m_prev); foot->addWidget(m_next);
    auto *right = new QWidget; auto *rl = new QVBoxLayout(right); rl->setContentsMargins(8, 8, 8, 4); m_box = new QWidget; auto *xl = new QVBoxLayout(m_box); xl->setContentsMargins(0, 0, 0, 0); xl->addWidget(m_sql); xl->addLayout(row); rl->addWidget(m_box); rl->addWidget(m_view, 1); rl->addLayout(foot);
    auto *sp = new QSplitter; sp->addWidget(left); sp->addWidget(right); sp->setSizes({190, 600}); sp->setStretchFactor(1, 1);
    auto *l = new QVBoxLayout(this); l->setContentsMargins(0, 0, 0, 0); l->addWidget(sp);

    connect(m_w, &DbWorker::opened, this, [this](QString err, bool need, QString note) {
        if (err.isEmpty()) { m_status->setText(L("Connected")); loadTables(); if (!note.isEmpty()) QMessageBox::information(this, m_cfg.name, note); return; }
        m_status->setText(err);
        if (!need) return;
        bool ok;
        QString pw = QInputDialog::getText(this, m_cfg.name, QString(L("Password for %1@%2")).arg(m_cfg.user, m_cfg.host), QLineEdit::Password, {}, &ok);
        if (ok) connectNow(pw);
    });
    connect(m_w, &DbWorker::result, this, [this](int id, DbResult r) {
        if (id / 10 != m_seq) return;
        id %= 10;
        m_stop->setEnabled(false); m_run->setEnabled(true);
        if (!r.error.isEmpty()) { m_status->setText(r.error); return; }
        if (id == QTables) {
            m_tables->clear();
            for (auto &x : r.rows) {
                auto *it = new QListWidgetItem(Theme::icon("table", Theme::get().dim), (x[0].isEmpty() || x[0] == "public" || (m_cfg.kind == "mysql" && x[0] == m_cfg.db) ? "" : x[0] + ".") + x[1]);
                it->setData(Qt::UserRole + 1, x[0]); it->setData(Qt::UserRole + 2, x[1]); it->setData(Qt::UserRole, (x[0].isEmpty() ? "" : Db::quote(m_cfg, x[0]) + '.') + Db::quote(m_cfg, x[1]));
                m_tables->addItem(it);
            }
            m_status->setText(r.rows.isEmpty() ? L("No tables in this database") : QString(L("%1 tables and views")).arg(r.rows.size()));
            if (m_tables->count()) m_tables->setCurrentRow(0);
            focusMain();
            return;
        }
        if (id == QColumns) {
            for (auto &x : r.rows) m_cols << Column{x[0], x[1], x[3], x[2] == "1" || x[2] == "t", x[4] == "1" || x[4] == "t"};
            updateEdit(); return;
        }
        if (id == QWrite) { m_dirty = r.status; browse(); return; }
        bool more = r.truncated;
        QString s = r.cols.isEmpty() ? r.status : (r.rows.size() == 1 ? L("1 row") : QString(L("%1 rows")).arg(r.rows.size())) + (id == QSql && more ? " " + L("(shortened)") : QString());
        if (id == QBrowse) s = r.rows.isEmpty() ? L("No rows") : QString(L("Rows %1–%2")).arg(m_off + 1).arg(m_off + r.rows.size());
        m_status->setText((m_dirty.isEmpty() ? QString() : L("Saved.") + " ") + s + QString(" · %1 ms").arg(r.ms, 0, 'f', r.ms < 10 ? 1 : 0)); m_dirty.clear();
        m_prev->setEnabled(id == QBrowse && m_off > 0); m_next->setEnabled(id == QBrowse && more);
        m_model->set(std::move(r), id == QBrowse ? m_off : 0);
        for (int i = 0; i < m_model->columnCount(); ++i) { m_view->resizeColumnToContents(i); m_view->setColumnWidth(i, qBound(70, m_view->columnWidth(i) + 16, 280)); }
        updateEdit();
    });
    m_model->edited = [this](int row, int col, const QString &t) { QMetaObject::invokeMethod(this, [=, this] { updateCell(row, col, t); }, Qt::QueuedConnection); };
    connect(m_add, &QPushButton::clicked, this, &DbView::addRow);
    connect(m_del, &QPushButton::clicked, this, [this] {
        QList<int> rows; for (auto &i : m_view->selectionModel()->selectedIndexes()) if (!rows.contains(i.row())) rows << i.row();
        if (rows.isEmpty()) { m_status->setText(L("Select the rows first.")); return; }
        if (!wantWrite()) return;
        if (QMessageBox::question(this, L("Delete rows?"), L("%1 rows are deleted from “%2”. This cannot be undone.").arg(rows.size()).arg(m_plain)) == QMessageBox::Yes) deleteRows(rows);
    });
    connect(m_view, &QTableView::doubleClicked, this, [this](const QModelIndex &i) {
        if (m_table.isEmpty() || (m_model->flags(i) & Qt::ItemIsEditable)) return;
        if (!canEdit()) { m_status->setText(L("Rows of this table cannot be edited because it has no primary key.")); return; }
        if (!m_canWrite) wantWrite();
    });
    connect(m_view, &QWidget::customContextMenuRequested, this, &DbView::cellMenu);
    connect(m_w, &DbWorker::writable, this, [this](bool w, QString e) { QSignalBlocker b(m_write); m_write->setChecked(w); m_canWrite = w; updateEdit(); m_status->setText(!e.isEmpty() ? e : w ? L("Changes are possible now") : L("Read-only")); });
    connect(m_write, &QCheckBox::toggled, this, [this](bool w) {
        if (w) { QSignalBlocker b(m_write); m_write->setChecked(m_canWrite); wantWrite(); } else allowWriting(false);
    });
    connect(m_filter, &QLineEdit::textChanged, this, [this](const QString &f) { for (int i = 0; i < m_tables->count(); ++i) m_tables->item(i)->setHidden(!m_tables->item(i)->text().contains(f, Qt::CaseInsensitive)); });
    auto open = [this](QListWidgetItem *i) { m_table = i->data(Qt::UserRole).toString(); m_schema = i->data(Qt::UserRole + 1).toString(); m_plain = i->data(Qt::UserRole + 2).toString(); m_off = 0; m_order.clear(); m_cols.clear(); browse(); };
    connect(m_tables, &QListWidget::itemActivated, this, open);
    connect(m_tables, &QListWidget::itemClicked, this, open);
    connect(m_prev, &QToolButton::clicked, this, [this] { m_off = qMax(0, m_off - m_page); browse(); });
    connect(m_next, &QToolButton::clicked, this, [this] { m_off += m_page; browse(); });
    m_view->horizontalHeader()->setSectionsClickable(true);
    connect(m_view->horizontalHeader(), &QHeaderView::sectionClicked, this, [this](int c) {
        if (m_table.isEmpty()) return;
        QString n = Db::quote(m_cfg, m_model->r.cols.value(c));
        m_desc = n == m_order && !m_desc; m_order = n; m_off = 0; browse();
    });
    connect(m_run, &QPushButton::clicked, this, [this] { runSql(m_sql->toPlainText()); });
    connect(m_stop, &QPushButton::clicked, this, [this] { m_w->cancel(); });
    for (auto k : {Qt::CTRL | Qt::Key_Return, Qt::CTRL | Qt::Key_Enter}) connect(new QShortcut(k, m_sql, nullptr, nullptr, Qt::WidgetShortcut), &QShortcut::activated, m_run, &QPushButton::click);
    connect(new QShortcut(QKeySequence::Copy, m_view, nullptr, nullptr, Qt::WidgetShortcut), &QShortcut::activated, this, &DbView::copySelection);
    applyPrefs();
}
void DbView::applyPrefs() { m_left->setVisible(cfgB("dbTables")); m_box->setVisible(cfgB("dbSql")); m_view->verticalHeader()->setVisible(cfgB("dbNumbers")); }
DbView::~DbView() { m_w->cancel(); m_t->quit(); m_t->wait(3000); }
QString DbView::statusText() const { return m_status->text(); }
void DbView::focusMain() { if (cfgB("dbTables")) m_tables->setFocus(); else m_view->setFocus(); }
void DbView::openConnection(const DbConfig &c, const QString &password) {
    m_cfg = c;
    m_tables->clear(); m_table.clear(); m_cols.clear(); m_canWrite = false; m_model->set({}, 0); updateEdit();
    { QSignalBlocker b(m_write); m_write->setChecked(false); }
    connectNow(password);
}
void DbView::connectNow(const QString &pw) {
    m_status->setText(L("Connecting …"));
    QMetaObject::invokeMethod(m_w, [this, c = m_cfg, pw] { m_w->open(c, pw); });
}
void DbView::loadTables() {
    int id = ++m_seq * 10 + QTables;
    QMetaObject::invokeMethod(m_w, [this, id, sql = Db::tablesSql(m_cfg)] { m_w->query(id, sql, 20000); });
}
void DbView::browse() {
    m_page = cfgI("dbPage");
    int id = ++m_seq * 10 + QBrowse;
    QString q = "SELECT * FROM " + m_table + (m_order.isEmpty() ? "" : " ORDER BY " + m_order + (m_desc ? " DESC" : "")) + QString(" LIMIT %1 OFFSET %2").arg(m_page + 1).arg(m_off);
    m_status->setText(L("Loading …")); m_stop->setEnabled(true);
    if (m_cols.isEmpty()) QMetaObject::invokeMethod(m_w, [this, id, sql = Db::columnsSql(m_cfg, m_schema, m_plain)] { m_w->query(id - QBrowse + QColumns, sql, 5000); });
    QMetaObject::invokeMethod(m_w, [this, id, q] { m_w->query(id, q, m_page); });
}
void DbView::runSql(const QString &sql) {
    if (sql.trimmed().isEmpty()) return;
    int id = ++m_seq * 10 + QSql;
    m_table.clear(); m_cols.clear(); updateEdit(); m_status->setText(L("Running …")); m_run->setEnabled(false); m_stop->setEnabled(true);
    QMetaObject::invokeMethod(m_w, [this, id, sql] { m_w->query(id, sql, cfgI("dbMax")); });
}
bool DbView::canEdit() const { return !m_table.isEmpty() && std::any_of(m_cols.begin(), m_cols.end(), [](auto &c) { return c.key; }); }
void DbView::allowWriting(bool on) { QMetaObject::invokeMethod(m_w, [on, this] { m_w->setWritable(on); }); }
bool DbView::wantWrite() {
    if (m_canWrite) return true;
    if (QMessageBox::question(this, L("Allow writing?"), L("You can then change and delete data in “%1”. This cannot be undone.").arg(m_cfg.name)) != QMessageBox::Yes) return false;
    allowWriting(true);
    return true; // der Arbeiter fuehrt alles der Reihe nach aus
}
void DbView::updateEdit() {
    m_add->setVisible(!m_table.isEmpty()); m_del->setVisible(!m_table.isEmpty());
    m_add->setEnabled(!m_cols.isEmpty()); m_del->setEnabled(canEdit()); m_del->setToolTip(canEdit() ? QString() : L("Rows of this table cannot be edited because it has no primary key."));
    m_model->editable.clear();
    if (m_canWrite && canEdit()) for (int i = 0; i < m_model->columnCount(); ++i) for (auto &c : m_cols) if (c.name == m_model->r.cols[i] && !c.type.contains("blob", Qt::CaseInsensitive) && !c.type.contains("binary", Qt::CaseInsensitive)) m_model->editable << i;
}
QString DbView::literal(const QString &v) const {
    if (v.isNull()) return "NULL";
    QString q = QString(v).replace('\'', "\'\'");
    if (!v.contains('\\') || m_cfg.kind == "sqlite") return '\'' + q + '\'';
    if (m_cfg.kind == "mysql") return "CONVERT(0x" + QString::fromLatin1(v.toUtf8().toHex()) + " USING utf8mb4)"; // unabhaengig vom Umgang des Servers mit Rueckstrichen
    return "E'" + q.replace('\\', "\\\\") + '\'';
}
QString DbView::where(int row) const {
    QStringList l;
    for (auto &c : m_cols) if (c.key) { int i = m_model->r.cols.indexOf(c.name); if (i < 0 || m_model->r.rows[row][i].isNull()) return {}; l << Db::quote(m_cfg, c.name) + " = " + literal(m_model->r.rows[row][i]); }
    return l.isEmpty() ? QString() : "(" + l.join(" AND ") + ")";
}
void DbView::write(const QString &sql) {
    int id = ++m_seq * 10 + QWrite;
    m_status->setText(L("Saving …"));
    QMetaObject::invokeMethod(m_w, [this, id, sql] { m_w->query(id, sql, 100); });
}
void DbView::updateCell(int row, int col, const QString &t) {
    QString w = row < m_model->rowCount() ? where(row) : QString();
    if (!w.isEmpty()) write("UPDATE " + m_table + " SET " + Db::quote(m_cfg, m_model->r.cols[col]) + " = " + literal(t) + " WHERE " + w);
}
void DbView::deleteRows(QList<int> rows) {
    QStringList l; for (int r : rows) { QString w = where(r); if (w.isEmpty()) return; l << w; }
    if (!l.isEmpty()) write("DELETE FROM " + m_table + " WHERE " + l.join(" OR "));
}
void DbView::insertRow(const QList<std::pair<QString, QString>> &v) {
    QStringList a, b; for (auto &[n, x] : v) { a << Db::quote(m_cfg, n); b << literal(x); }
    write("INSERT INTO " + m_table + (a.isEmpty() ? (m_cfg.kind == "mysql" ? " () VALUES ()" : " DEFAULT VALUES") : " (" + a.join(", ") + ") VALUES (" + b.join(", ") + ")"));
}
void DbView::addRow() {
    if (!wantWrite()) return;
    QDialog d(this); d.setWindowTitle(L("New row in “%1”").arg(m_plain)); d.resize(460, qMin(620, 150 + int(m_cols.size()) * 38));
    auto *in = new QWidget; auto *f = new QFormLayout(in); QList<QLineEdit *> e;
    for (auto &c : m_cols) {
        auto *x = new QLineEdit; e << x;
        x->setPlaceholderText(c.type + " · " + (!c.def.isEmpty() ? L("default: %1").arg(c.def.left(40)) : c.required && !(m_cfg.kind == "sqlite" && c.key) ? L("required") : L("optional")));
        f->addRow(c.name, x);
    }
    auto *sc = new QScrollArea; sc->setWidget(in); sc->setWidgetResizable(true);
    auto *n = new QLabel(L("Empty fields are left out, so the database uses its default.")); n->setObjectName("dim"); n->setWordWrap(true);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Cancel); bb->addButton(L("Add"), QDialogButtonBox::AcceptRole);
    connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept); connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    auto *l = new QVBoxLayout(&d); l->addWidget(sc, 1); l->addWidget(n); l->addWidget(bb);
    if (!e.isEmpty()) e.first()->setFocus();
    if (d.exec() != QDialog::Accepted) return;
    QList<std::pair<QString, QString>> v; for (int i = 0; i < e.size(); ++i) if (!e[i]->text().isEmpty()) v << std::pair{m_cols[i].name, e[i]->text()};
    insertRow(v);
}
void DbView::cellMenu(QPoint p) {
    auto i = m_view->indexAt(p);
    if (!i.isValid()) return;
    QMenu m;
    m.addAction(L("Copy"), [this] { copySelection(); });
    if (!m_table.isEmpty()) {
        auto *e = m.addAction(L("Edit"), [this, i] { if (m_canWrite) m_view->edit(i); else wantWrite(); }); e->setEnabled(canEdit() && (!m_canWrite || m_model->editable.contains(i.column())));
        auto *n = m.addAction(L("Set to NULL"), [this, i] { if (wantWrite()) updateCell(i.row(), i.column(), QString()); }); n->setEnabled(canEdit());
        m.addSeparator(); m.addAction(L("Add row …"), [this] { addRow(); }); m.addAction(L("Delete rows …"), m_del, &QPushButton::click)->setEnabled(canEdit());
    }
    m.exec(m_view->viewport()->mapToGlobal(p));
}
void DbView::copySelection() {
    auto l = m_view->selectionModel()->selectedIndexes();
    std::sort(l.begin(), l.end());
    QString s; int row = -1;
    for (auto &i : l) { if (row >= 0) s += i.row() == row ? '\t' : '\n'; row = i.row(); s += i.data(Qt::EditRole).toString(); }
    if (!s.isEmpty()) QApplication::clipboard()->setText(s);
}
