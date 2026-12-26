#include "i18n.h"
#include "chooser.h"
#include "quicklook.h"
#include "dialogs.h"
#include "fileops.h"
#include "pane.h"
#include "preview.h"
#include "remote.h"
#include "settings.h"
#include "sidebar.h"
#include "tags.h"
#include "theme.h"
#include "widgets.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeDatabase>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QShortcut>
#include <QToolButton>
#include <QWindow>
bool ChooserFilter::matches(const QString &f) const {
    if (rules.isEmpty()) return true;
    static QMimeDatabase db; QMimeType t; bool have = false;
    for (auto &[kind, x] : rules) {
        if (kind == 0) { if (x == "*" || QRegularExpression(QRegularExpression::wildcardToRegularExpression(x), QRegularExpression::CaseInsensitiveOption).match(f).hasMatch()) return true; continue; }
        if (x == "*/*" || x == "application/octet-stream") return true;
        if (!have) { t = db.mimeTypeForFile(f, QMimeDatabase::MatchExtension); have = true; }
        if (x.endsWith("/*") ? t.name().startsWith(x.chopped(1)) : t.inherits(x)) return true;
    }
    return false;
}
Chooser::Chooser(const ChooserRequest &r, QWidget *p) : QDialog(p), m_r(r) {
    using M = ChooserRequest;
    const bool folder = r.mode == M::Folder || r.mode == M::SaveMany, bare = framelessWanted(), right = lightsRight();
    setProperty("own", true); setWindowTitle(r.title.isEmpty() ? r.mode == M::Save ? L("Save file") : folder ? L("Choose folder") : L("Open file") : r.title); resize(920, 560);
    reloadFormats(); Pane::showHidden = cfgB("hidden");
    // links
    auto *sw = new QWidget; sw->setObjectName("sidewrap"); sw->setAttribute(Qt::WA_StyledBackground); sw->setFixedWidth(190);
    auto *sl = new QVBoxLayout(sw); sl->setContentsMargins(0, bare && !right ? 0 : 10, 0, 6); sl->setSpacing(0);
    if (bare && !right) { auto *h = new QHBoxLayout; h->setContentsMargins(18, 16, 0, 10); h->addWidget(new Lights(false, false, nullptr, true)); h->addStretch(); sl->addLayout(h); }
    m_side = new QListWidget; m_side->setObjectName("sidebar"); m_side->setAccessibleName(L("Sidebar")); m_side->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); m_side->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    sl->addWidget(m_side, 1);
    // oben
    auto *bar = new QWidget; bar->setObjectName("toolbar"); auto *bl = new QHBoxLayout(bar); bl->setContentsMargins(12, 9, bare && right ? 48 : 14, 9); bl->setSpacing(3);
    auto btn = [&](const char *icon, const QString &tip, const char *key, auto fn) { auto *b = new Tool; b->setIcon(Theme::icon(icon)); b->setIconSize({18, 18}); b->setFocusPolicy(Qt::NoFocus); b->setAccessibleName(tip); auto *s = new QShortcut(QKeySequence(key), this); b->setToolTip(tip + " (" + s->key().toString(QKeySequence::NativeText) + ")"); connect(s, &QShortcut::activated, b, &QToolButton::click); connect(b, &QToolButton::clicked, this, fn); return b; };
    m_pane = new Pane; m_pane->setCompact(); m_prev = new Preview; m_prev->setFixedWidth(230); m_prev->setVisible(cfgB("chooserPreview")); m_prev->applyPrefs();
    QHBoxLayout *in = nullptr; auto pill = [&] { auto *c = new QWidget; c->setObjectName("pill"); c->setAttribute(Qt::WA_StyledBackground); in = new QHBoxLayout(c); in->setContentsMargins(2, 2, 2, 2); in->setSpacing(Theme::get().m3 ? 5 : 1); bl->addWidget(c, 0, Qt::AlignVCenter); };
    pill(); in->addWidget(m_nav[0] = btn("back", L("Back"), "Alt+Left", [this] { m_pane->back(); })); in->addWidget(m_nav[1] = btn("forward", L("Forward"), "Alt+Right", [this] { m_pane->forward(); }));
    m_where = new QLabel; m_where->setObjectName("title"); m_where->setTextFormat(Qt::PlainText);
    auto *what = new QLabel((r.app.isEmpty() ? QString() : r.app + ": ") + windowTitle()); what->setObjectName("dim"); what->setTextFormat(Qt::PlainText); // wer fragt und wonach
    for (auto *x : {m_where, what}) { x->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); x->setAttribute(Qt::WA_TransparentForMouseEvents); }
    auto *tl = new QVBoxLayout; tl->setContentsMargins(8, 0, 8, 0); tl->setSpacing(0); tl->addWidget(m_where); tl->addWidget(what); bl->addLayout(tl, 1);
    pill(); m_mk = btn("newfolder", L("New folder …"), "Ctrl+Shift+N", [this] { newFolder(); }); m_mk->setVisible(r.mode != M::Open); in->addWidget(m_mk);
    auto *eye = btn("eye", L("Hidden files"), "Ctrl+H", [this] { Pane::showHidden = !Pane::showHidden; m_pane->reload(); }); eye->setCheckable(true); eye->setChecked(Pane::showHidden); in->addWidget(eye);
    auto *pv = btn("preview", L("Preview"), "Ctrl+P", [this] { const bool on = m_prev->isHidden(); m_prev->setVisible(on); Settings::self()->set("chooserPreview", on); refresh(); }); pv->setCheckable(true); pv->setChecked(!m_prev->isHidden()); in->addWidget(pv);
    connect(m_pane, &Pane::preview, this, [this, pv] { if (cfgS("spaceKey") == "panel") pv->click(); else if (auto *q = QuickLook::toggle(m_pane, this)) connect(q, &QuickLook::openFile, this, [this] { m_ok->click(); }); });
    m_search = new QLineEdit; m_search->setObjectName("search"); m_search->addAction(Theme::icon("search", Theme::get().dim), QLineEdit::LeadingPosition); m_search->setPlaceholderText(L("Search")); m_search->setClearButtonEnabled(true); m_search->setFixedWidth(150); m_search->installEventFilter(this); bl->addSpacing(6); bl->addWidget(m_search);
    auto *delay = new QTimer(this); delay->setSingleShot(true); delay->setInterval(cfgI("searchDelay")); connect(m_search, &QLineEdit::textChanged, delay, qOverload<>(&QTimer::start)); connect(delay, &QTimer::timeout, this, [this] { m_pane->search(m_search->text()); });
    connect(new QShortcut(QKeySequence("Ctrl+F"), this), &QShortcut::activated, m_search, [this] { m_search->setFocus(); m_search->selectAll(); });
    connect(new QShortcut(QKeySequence("Ctrl+L"), this), &QShortcut::activated, this, [this] { m_pane->pathBar()->show(); m_pane->pathBar()->edit(); });
    connect(new QShortcut(QKeySequence("Ctrl+E"), this), &QShortcut::activated, this, [this] { m_side->setFocus(); });
    connect(new QShortcut(QKeySequence("Ctrl+Return"), this), &QShortcut::activated, this, &Chooser::accept);
    // unten
    auto *foot = new QWidget; foot->setObjectName("jobs"); auto *fl = new QVBoxLayout(foot); fl->setContentsMargins(16, 11, 14, 12); fl->setSpacing(9);
    m_note = new QLabel; m_note->setTextFormat(Qt::PlainText); m_note->setWordWrap(true); m_note->hide(); fl->addWidget(m_note);
    auto *row = new QHBoxLayout; row->setSpacing(8);
    if (r.mode == M::Save) { m_name = new QLineEdit(r.name); auto *nl = new QHBoxLayout; nl->setSpacing(10); auto *lab = new QLabel(L("Name")); lab->setBuddy(m_name); nl->addWidget(lab); nl->addWidget(m_name, 1); m_name->setAccessibleName(L("Name")); fl->addLayout(nl); connect(m_name, &QLineEdit::textChanged, this, &Chooser::refresh); }
    if (r.filters.size() > 1) { m_filter = new Dropdown; for (auto &f : r.filters) m_filter->addItem(f.name); m_filter->setCurrentIndex(r.filter); m_filter->setAccessibleName(L("Kind")); m_filter->setMaximumWidth(260); row->addWidget(m_filter); connect(m_filter, &QComboBox::currentIndexChanged, this, &Chooser::setFilter); }
    for (int i = 0; i < m_r.choices.size(); ++i) {
        auto &c = m_r.choices[i];
        if (c.options.isEmpty()) { auto *b = new QCheckBox(c.label); b->setChecked(c.value == "true"); connect(b, &QCheckBox::toggled, this, [this, i](bool on) { m_r.choices[i].value = on ? "true" : "false"; }); row->addWidget(b); continue; }
        auto *b = new Dropdown; for (auto &o : c.options) b->addItem(o.second, o.first); b->setCurrentIndex(qMax(0, b->findData(c.value))); c.value = b->currentData().toString(); b->setAccessibleName(c.label); auto *t = new QLabel(c.label); t->setTextFormat(Qt::PlainText); row->addWidget(t); row->addWidget(b);
        connect(b, &QComboBox::currentIndexChanged, this, [this, i, b] { m_r.choices[i].value = b->currentData().toString(); });
    }
    row->addStretch();
    auto *no = new QPushButton(L("Cancel")); no->setAutoDefault(false); m_ok = new QPushButton(r.accept.isEmpty() ? r.mode == M::Save || r.mode == M::SaveMany ? L("Save") : folder ? L("Choose") : L("Open") : QString(r.accept).remove(QRegularExpression("_(?=.)")).replace('&', "&&")); m_ok->setDefault(true);
    row->addWidget(no); row->addWidget(m_ok); fl->addLayout(row); connect(no, &QPushButton::clicked, this, &QDialog::reject); connect(m_ok, &QPushButton::clicked, this, &Chooser::accept);
    auto *mid = new QHBoxLayout; mid->setSpacing(0); mid->addWidget(m_pane, 1); mid->addWidget(m_prev);
    auto *rl = new QVBoxLayout; rl->setSpacing(0); rl->addWidget(bar); rl->addLayout(mid, 1); rl->addWidget(foot);
    auto *l = new QHBoxLayout(this); l->setContentsMargins(0, 0, 0, 0); l->setSpacing(0); l->addWidget(sw); l->addLayout(rl, 1);
    if (bare) { bar->installEventFilter(this); sw->installEventFilter(this); if (right) { m_x = new Lights(false, true, this, true); m_x->raise(); } }
    // Liste
    m_pane->setActive(true, false); auto *v = m_pane->view();
    v->setSelectionMode(r.multiple && !m_name ? QAbstractItemView::ExtendedSelection : QAbstractItemView::SingleSelection);
    if (folder) v->faded = [](const Entry &e) { return !e.isDir; };
    connect(m_pane, &Pane::changed, this, [this] { m_where->setText(m_pane->title()); m_nav[0]->setEnabled(m_pane->canBack()); m_nav[1]->setEnabled(m_pane->canForward()); m_mk->setEnabled(!m_pane->dir().isEmpty()); m_side->viewport()->update(); refresh(); });
    connect(m_pane, &Pane::selectionChanged, this, [this] { if (auto s = m_pane->selected(); m_name && s.size() == 1 && !s[0].isDir && v_active()) m_name->setText(s[0].name); refresh(); });
    connect(m_pane, &Pane::loaded, this, &Chooser::refresh);
    connect(m_pane, &Pane::openFile, this, [this] { if (m_r.mode == M::Open || m_name) accept(); });
    connect(m_pane, &Pane::openUri, this, [this](const QString &u) { if (!u.startsWith("file://")) { say(L("Connect to this server in Snuffle first, then it shows up here.")); return; } m_pane->go(QUrl(u).toLocalFile()); });
    connect(m_pane, &Pane::escaped, this, &QDialog::reject);
    connect(m_pane, &Pane::searchEnded, this, [this] { const bool had = !m_search->text().isEmpty(); { QSignalBlocker b(m_search); m_search->clear(); } if (had) m_pane->search({}); m_pane->focusView(); });
    connect(m_pane, &Pane::switchPane, this, [this] { if (m_name) m_name->setFocus(); else m_ok->setFocus(); });
    connect(v, &FileView::dropped, this, [this](const QStringList &l) { if (!l.isEmpty()) take(l[0]); }); // Datei aus einem anderen Fenster hereinziehen
    m_side->setItemDelegate(new SideDelegate(this, [this] { return m_pane->loc(); })); m_side->installEventFilter(this); connect(m_side, &QListWidget::itemClicked, this, &Chooser::openSide);
    connect(Remote::self(), &Remote::devicesChanged, this, &Chooser::fillSide, Qt::QueuedConnection); fillSide();
    setFilter(r.filter);
    QString d = r.dir; if (d.isEmpty() || !QFileInfo(d).isDir()) d = QSettings().value("chooserDir").toString(); if (d.isEmpty() || (!isRemotePath(d) && !QFileInfo(d).isDir())) d = QDir::homePath();
    m_pane->go(QDir::cleanPath(d), r.mode == M::Open ? r.name : QString());
    if (m_name) { m_name->setFocus(); int dot = r.name.lastIndexOf('.'); m_name->setSelection(0, dot > 0 ? dot : r.name.size()); } else m_pane->focusView();
}
bool Chooser::v_active() const { return m_pane->view()->hasFocus(); } // nur bei echter Auswahl den Namen uebernehmen
int Chooser::filter() const { return m_filter ? m_filter->currentIndex() : m_r.filter; }
void Chooser::say(const QString &t) { m_note->setText(t); m_note->setVisible(!t.isEmpty()); }
void Chooser::showEvent(QShowEvent *e) {
    // Kachelnde Oberflaechen lassen Fenster mit fester Groesse schweben. Ohne Elternfenster ist das der einzige Hinweis; danach ist die Groesse wieder frei.
    if (!parentWidget() && !e->spontaneous() && isTiling()) { setFixedSize(size()); QTimer::singleShot(400, this, [this] { setMinimumSize(640, 400); setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX); }); }
    QDialog::showEvent(e);
}
void Chooser::resizeEvent(QResizeEvent *e) { QDialog::resizeEvent(e); if (m_x) m_x->move(width() - m_x->width() - 12, 11); }
void Chooser::fillSide() {
    m_side->clear(); const QStringList hidden = Side::list("sideHidden");
    auto head = [this](const QString &t) { auto *h = new QListWidgetItem(t, m_side); h->setData(Side::HeadRole, true); h->setFlags(Qt::NoItemFlags); };
    auto item = [&](const QString &t, const QString &loc, const QString &icon) { if (hidden.contains(loc)) return; auto *i = new QListWidgetItem(t, m_side); i->setData(Side::Loc, loc); i->setData(Side::IconRole, icon); };
    head(L("Favorites")); for (auto &p : Side::favorites()) item(Side::label(p), p, Side::icon(p));
    if (cfgB("sideDrives") || cfgB("sideServers")) { head(L("Locations")); item(L("Computer"), "/", "drive"); for (auto &d : Remote::self()->devices()) if (d.mounted) item(d.name, d.path, isRemotePath(d.path) ? "server" : "drive"); }
    if (cfgB("sideTags") && m_r.mode == ChooserRequest::Open) { head(L("Tags")); for (auto &d : Tags::defs) { QString n = QString::fromUtf8(d.name); item(Tags::label(n), "tag:" + n, {}); } }
}
void Chooser::openSide(QListWidgetItem *i) { if (!i || i->data(Side::HeadRole).toBool()) return; m_pane->go(i->data(Side::Loc).toString()); m_pane->focusView(); }
void Chooser::setFilter(int i) {
    m_r.filter = i;
    if (i >= 0 && i < m_r.filters.size() && m_r.mode <= ChooserRequest::Save) m_pane->model()->want = [f = m_r.filters[i]](const Entry &e) { return e.isDir || f.matches(e.name); };
    m_pane->model()->refilter(); refresh();
}
QStringList Chooser::picked() const {
    const bool folder = m_r.mode == ChooserRequest::Folder || m_r.mode == ChooserRequest::SaveMany; QStringList l;
    for (auto &e : m_pane->selected()) if (e.isDir == folder) l << e.path();
    if (folder && l.isEmpty() && !m_pane->dir().isEmpty()) l << m_pane->dir(); // nichts markiert: der offene Ordner
    return l;
}
void Chooser::refresh() {
    auto s = m_pane->selected(); qint64 size = 0; for (auto &e : s) if (!e.isDir) size += e.size;
    if (!m_prev->isHidden()) m_prev->show(s.size() == 1 ? &s[0] : nullptr, s.size(), size);
    say({});
    m_ok->setEnabled(m_name ? !m_name->text().trimmed().isEmpty() && (!m_pane->dir().isEmpty() || m_name->text().startsWith('/')) : !picked().isEmpty() || (s.size() == 1 && s[0].isDir));
}
bool Chooser::take(const QString &p) { QFileInfo f(p); if (!f.exists()) return false; if (f.isDir()) m_pane->go(QDir::cleanPath(f.absoluteFilePath())); else m_pane->go(f.absolutePath(), f.fileName()); return true; }
void Chooser::newFolder() {
    bool ok; QString d = m_pane->dir(), n = QInputDialog::getText(this, L("New folder"), L("Name"), QLineEdit::Normal, L("New folder"), &ok).trimmed(); if (!ok || n.isEmpty() || d.isEmpty()) return;
    QString full = (d == "/" ? d : d + '/') + n;
    if (n.contains('/') || n == "." || n == "..") say(L("A name cannot contain a slash.")); else if (QFileInfo::exists(full)) say(L("“%1” already exists here.").arg(n)); else if (!QDir().mkdir(full)) say(L("The folder could not be created.")); else m_pane->go(full);
}
void Chooser::accept() {
    using M = ChooserRequest; QStringList out;
    if (m_name) {
        QString n = m_name->text().trimmed(); if (n.startsWith("~/")) n = QDir::homePath() + n.mid(1);
        if (n.isEmpty()) return;
        QString full = n.startsWith('/') ? QDir::cleanPath(n) : m_pane->dir().isEmpty() ? QString() : QDir::cleanPath(m_pane->dir() + '/' + n);
        if (full.isEmpty()) return;
        QFileInfo f(full);
        if (f.isDir()) { m_name->clear(); m_pane->go(full); return; }
        if (!QFileInfo(f.absolutePath()).isDir()) { say(L("The folder “%1” does not exist.").arg(f.absolutePath())); return; }
        if (f.exists() ? !f.isWritable() : !QFileInfo(f.absolutePath()).isWritable()) { say(L("You are not allowed to save here.")); return; }
        if (f.exists()) { QMessageBox b(QMessageBox::Warning, L("Replace?"), L("Replace “%1”?").arg(f.fileName()), QMessageBox::Cancel, this); b.setTextFormat(Qt::PlainText); b.setInformativeText(L("A file with this name already exists. Its content will be lost.")); auto *y = b.addButton(L("Replace"), QMessageBox::DestructiveRole); b.setDefaultButton(QMessageBox::Cancel); b.exec(); if (b.clickedButton() != y) return; }
        out << full;
    } else {
        out = picked();
        if (out.isEmpty()) { auto s = m_pane->selected(); if (s.size() == 1 && s[0].isDir) m_pane->go(s[0].path()); return; }
        if (!m_r.multiple) out = out.mid(0, 1);
        if (m_r.mode == M::SaveMany) {
            const QString d = out[0]; out.clear(); if (!QFileInfo(d).isWritable()) { say(L("You are not allowed to save here.")); return; }
            for (auto &name : m_r.files) { QString n = name.section('/', -1); if (n.isEmpty() || n == "." || n == "..") n = "file"; int dot = n.lastIndexOf('.'); if (dot <= 0) dot = n.size(); QString full = d + '/' + n; for (int i = 1; QFileInfo::exists(full) || out.contains(full); ++i) full = d + '/' + n.left(dot) + QString(" (%1)").arg(i) + n.mid(dot); out << full; }
        }
    }
    m_paths = out; if (QString d = m_r.mode == M::Folder ? out.value(0) : m_pane->dir(); !d.isEmpty()) QSettings().setValue("chooserDir", d);
    QDialog::accept();
}
bool Chooser::eventFilter(QObject *o, QEvent *e) {
    if (e->type() == QEvent::MouseButtonPress && o != m_search && o != m_side && windowHandle()) windowHandle()->startSystemMove();
    if (e->type() == QEvent::ShortcutOverride && o == m_search && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) { e->accept(); return true; }
    if (e->type() == QEvent::KeyPress) {
        const int k = static_cast<QKeyEvent *>(e)->key(); const bool enter = k == Qt::Key_Return || k == Qt::Key_Enter;
        if (o == m_search && k == Qt::Key_Escape) { if (m_search->text().isEmpty()) reject(); else m_search->clear(); m_pane->focusView(); return true; }
        if (o == m_search && (enter || k == Qt::Key_Down)) { m_pane->focusView(); auto *v = m_pane->view(); if (v->selectionModel()->selectedRows().isEmpty() && m_pane->model()->rowCount()) v->selectionModel()->setCurrentIndex(m_pane->model()->index(0, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows); return true; }
        if (o == m_side && (enter || k == Qt::Key_Right)) { openSide(m_side->currentItem()); return true; }
        if (o == m_side && k == Qt::Key_Tab) { m_pane->focusView(); return true; }
    }
    return QDialog::eventFilter(o, e);
}
static QString one(QWidget *p, const ChooserRequest &r) { Chooser c(r, p); return c.exec() == QDialog::Accepted ? c.paths().value(0) : QString(); }
QString Chooser::file(QWidget *p, const QString &t, const QString &d, const ChooserFilter &f) { ChooserRequest r; r.title = t; r.dir = d; if (!f.rules.isEmpty()) r.filters = {f, {L("All files"), {}}}; return one(p, r); }
QString Chooser::folder(QWidget *p, const QString &t, const QString &d) { ChooserRequest r; r.mode = ChooserRequest::Folder; r.title = t; r.dir = d; return one(p, r); }
QString Chooser::saveAs(QWidget *p, const QString &t, const QString &d, const QString &n) { ChooserRequest r; r.mode = ChooserRequest::Save; r.title = t; r.dir = d; r.name = n; return one(p, r); }
