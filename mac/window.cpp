#include "window.h"
#include "branding.h"
#include "db.h"
#include "dbdialog.h"
#include "dbview.h"
#include "dialogs.h"
#include "diffview.h"
#include "dirmodel.h"
#include "fileops.h"
#include "gitpanel.h"
#include "i18n.h"
#include "repos.h"
#include "settings.h"
#include "settingsdialog.h"
#include "sidebar.h"
#include "theme.h"
#include "widgets.h"
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QPointer>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyleHints>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrent>
using namespace Side;
#ifdef Q_OS_MACOS
// Qt oeffnet Listeneintraege auf dem Mac nicht mit der Eingabetaste (dort heisst sie "umbenennen"); unsere Listen haben nichts umzubenennen
struct ReturnOpens : QObject {
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override {
        if (e->type() != QEvent::KeyPress) return false;
        auto *k = static_cast<QKeyEvent *>(e); auto *l = qobject_cast<QListWidget *>(o);
        if (!l || (k->key() != Qt::Key_Return && k->key() != Qt::Key_Enter) || (k->modifiers() & ~Qt::KeypadModifier)) return false;
        const QModelIndex i = l->currentIndex(); if (!i.isValid() || (i.flags() & Qt::ItemIsEditable)) return false;
        const QPointer<QListWidget> alive(l); emit l->activated(i); return !alive;
    }
};
#endif
void prepareEnvironment() {
#ifdef Q_OS_MACOS
    qApp->installEventFilter(new ReturnOpens(qApp));
#endif
    QStringList path = qEnvironmentVariable("PATH").split(':', Qt::SkipEmptyParts);
    for (const QString d : {"/opt/homebrew/bin", "/usr/local/bin"}) if (!path.contains(d) && QFileInfo::exists(d)) path << d;
    qputenv("PATH", path.join(':').toUtf8());
    if (const QString p = QCoreApplication::applicationDirPath() + "/../PlugIns/mariadb"; !qEnvironmentVariableIsSet("MARIADB_PLUGIN_DIR") && QFileInfo(p).isDir()) qputenv("MARIADB_PLUGIN_DIR", QDir::cleanPath(p).toUtf8()); // Anmeldeverfahren von MySQL 8
#ifdef Q_OS_MACOS
    if (!qEnvironmentVariableIsSet("SSL_CERT_FILE") && QFileInfo::exists("/etc/ssl/cert.pem")) qputenv("SSL_CERT_FILE", "/etc/ssl/cert.pem"); // die mitgelieferte Verschluesselung kennt die Zertifikate des Systems sonst nicht
#endif
}
Window::Window() {
    setWindowTitle(Brand::app); setAcceptDrops(true); setMinimumSize(840, 480); resize(1060, 720);
#ifndef Q_OS_MACOS
    if (framelessWanted()) setWindowFlag(Qt::FramelessWindowHint);
#endif
    launch = [](const QString &p, const QStringList &a) { QProcess::startDetached(p, a); };
    m_side = new QListWidget; m_side->setObjectName("sidebar"); m_side->setItemDelegate(new SideDelegate(this, [this] { return m_loc; })); m_side->setContextMenuPolicy(Qt::CustomContextMenu); m_side->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); m_side->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel); m_side->setAccessibleName(L("Sidebar"));
    auto *wrap = new QWidget; wrap->setObjectName("sidewrap"); wrap->setAttribute(Qt::WA_StyledBackground); wrap->setMinimumWidth(170); auto *wl = new QVBoxLayout(wrap); wl->setContentsMargins(0, 10, 0, 6); wl->addWidget(m_side);
    m_git = new GitPanel; m_db = new DbView;
    // Aenderungen erscheinen rechts neben der Git-Leiste, die dann schmaler wird
    m_diff = new DiffView; m_diff->hide(); m_repo = new QSplitter; m_repo->addWidget(m_git); m_repo->addWidget(m_diff); m_repo->setStretchFactor(0, 0); m_repo->setStretchFactor(1, 1); m_repo->setChildrenCollapsible(false); m_repo->setHandleWidth(1);
    // Kopf: Name, Ort und was man damit tun kann
    m_head = new QWidget; m_head->setObjectName("toolbar"); m_head->setAttribute(Qt::WA_StyledBackground);
    m_title = new QLabel; m_title->setObjectName("title"); m_title->setTextFormat(Qt::PlainText); m_sub = new QLabel; m_sub->setObjectName("dim"); m_sub->setTextFormat(Qt::PlainText); m_sub->setContentsMargins(10, 0, 0, 0); m_sub->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto tool = [](const QString &tip) { auto *b = new Tool; b->setToolTip(tip); b->setAccessibleName(tip); b->setIconSize({18, 18}); return b; };
    m_finder = tool(L("Show in Finder")); m_term = tool(L("Open in Terminal")); m_reload = tool(L("Reload"));
    auto *hl = new QHBoxLayout(m_head); hl->setContentsMargins(8, 10, 12, 10); hl->setSpacing(4); auto *names = new QVBoxLayout; names->setSpacing(1); names->addWidget(m_title); names->addWidget(m_sub); hl->addLayout(names, 1); for (auto *b : {m_finder, m_term, m_reload}) hl->addWidget(b);
    connect(m_finder, &QToolButton::clicked, this, [this] { m_act["finder"]->trigger(); }); connect(m_term, &QToolButton::clicked, this, [this] { m_act["terminal"]->trigger(); }); connect(m_reload, &QToolButton::clicked, this, [this] { m_act["reload"]->trigger(); });
    auto *empty = new QWidget; { auto *l = new QVBoxLayout(empty); l->setSpacing(10); l->addStretch();
        m_hello = new QLabel; m_hello->setPixmap(QIcon(":/snuffle.svg").pixmap(QSize(96, 96), devicePixelRatioF())); m_hello->setAlignment(Qt::AlignCenter); l->addWidget(m_hello);
        auto *t = new QLabel(L("Choose a repository or a database on the left")); t->setObjectName("previewname"); t->setAlignment(Qt::AlignCenter); l->addWidget(t); auto *d = new QLabel(L("You can also drop a folder or an SQLite file here.")); d->setObjectName("dim"); d->setAlignment(Qt::AlignCenter); l->addWidget(d);
        auto *h = new QHBoxLayout; h->addStretch(); auto *a = new QPushButton(L("Add repository …")), *b = new QPushButton(L("Add database …")); h->addWidget(a); h->addWidget(b); h->addStretch(); l->addSpacing(8); l->addLayout(h); l->addStretch();
        connect(a, &QPushButton::clicked, this, [this] { m_act["addrepo"]->trigger(); }); connect(b, &QPushButton::clicked, this, [this] { m_act["adddb"]->trigger(); }); }
    m_stack = new QStackedWidget; m_stack->addWidget(empty); m_stack->addWidget(m_repo); m_stack->addWidget(m_db);
    m_jobs = new QWidget; m_jobs->setObjectName("jobs"); m_jobs->setAttribute(Qt::WA_StyledBackground); m_jobText = new QLabel; m_jobText->setTextFormat(Qt::PlainText); m_prog = new QProgressBar; m_prog->setTextVisible(false); m_prog->setFixedWidth(200); auto *stop = new QPushButton(L("Cancel")); auto *jl = new QHBoxLayout(m_jobs); jl->setContentsMargins(14, 6, 10, 6); jl->addWidget(m_jobText, 1); jl->addWidget(m_prog); jl->addWidget(stop); m_jobs->hide();
    auto *right = new QWidget; auto *rl = new QVBoxLayout(right); rl->setContentsMargins(0, 0, 0, 0); rl->setSpacing(0); rl->addWidget(m_head); rl->addWidget(m_stack, 1); rl->addWidget(m_jobs);
    m_split = new QSplitter; m_split->addWidget(wrap); m_split->addWidget(right); m_split->setStretchFactor(1, 1); m_split->setSizes({230, 830}); m_split->setChildrenCollapsible(false); m_split->setHandleWidth(1); setCentralWidget(m_split);

    m_ui = new Repos(this); m_ui->here = [this] { return m_loc.startsWith('/') ? m_loc : QString(); }; m_ui->place = [this] { return m_loc; }; m_ui->known = [this] { return m_repos; };
    connect(m_ui, &Repos::added, this, &Window::take); connect(m_ui, &Repos::published, m_git, &GitPanel::refresh); connect(m_git, &GitPanel::publishWanted, this, [this] { m_ui->publish(m_git->state()); });
    connect(m_git, &GitPanel::diffWanted, this, &Window::showDiff); connect(m_git, &GitPanel::diffClosed, this, &Window::closeDiff); connect(m_git, &GitPanel::loaded, m_diff, [this] { if (!m_git->picking()) m_diff->reload(); }); connect(m_git, &GitPanel::diffFocus, m_diff, [this] { m_diff->text()->setFocus(Qt::TabFocusReason); });
    connect(m_diff, &DiffView::sectionsWanted, m_git, &GitPanel::pickSections); connect(m_diff, &DiffView::solveWanted, m_git, &GitPanel::solve); connect(m_diff, &DiffView::solveWholeWanted, m_git, &GitPanel::solveWhole);
    connect(m_diff, &DiffView::closeWanted, this, &Window::closeDiff); connect(m_diff, &DiffView::discardWanted, m_git, &GitPanel::discard); connect(m_diff, &DiffView::undoWanted, m_git, &GitPanel::undo);
    auto *ops = Ops::self(); auto *tick = new QTimer(this); tick->setInterval(120);
    connect(tick, &QTimer::timeout, this, [this, ops, tick] { const auto a = ops->active(); if (a.isEmpty()) { m_jobs->hide(); tick->stop(); return; } auto &j = a.first(); const int pc = j->percent; m_jobText->setText(j->cancel ? L("Cancelling: %1").arg(j->title) : j->title); m_prog->setRange(0, pc >= 0 ? 100 : 0); if (pc >= 0) m_prog->setValue(pc); m_jobs->show(); });
    connect(ops, &Ops::started, tick, qOverload<>(&QTimer::start)); connect(stop, &QPushButton::clicked, this, [ops] { if (const auto a = ops->active(); !a.isEmpty()) a.first()->cancel = true; });
    connect(ops, &Ops::finished, this, [this](JobPtr j) { if (!j->errors.isEmpty()) tell(this, L("Failed: %1").arg(j->title), j->errors.mid(0, 12).join('\n'), true); });
    connect(m_side, &QListWidget::itemClicked, this, [this](QListWidgetItem *i) { const QString l = i->data(Loc).toString(); if (l == "add:repo") m_ui->add(); else if (l == "add:db") editDb({}); else open(l); });
    connect(m_side, &QListWidget::itemActivated, this, [this](QListWidgetItem *i) { emit m_side->itemClicked(i); });
    connect(m_side, &QWidget::customContextMenuRequested, this, &Window::menu);
    connect(Settings::self(), &Settings::changed, this, &Window::applyPrefs);
    if (auto *h = qApp->styleHints(); h->metaObject()->indexOfSignal("colorSchemeChanged(Qt::ColorScheme)") >= 0) connect(h, SIGNAL(colorSchemeChanged(Qt::ColorScheme)), this, SLOT(schemeChanged()));
    buildMenus(); reloadFormats(); applyPrefs("look");
    QSettings s; restoreGeometry(s.value("geometry").toByteArray()); if (s.contains("sideState")) m_split->restoreState(s.value("sideState").toByteArray());
    for (auto &p : list("repos")) if (QFileInfo::exists(p + "/.git")) m_repos << p;
    rebuild(); updateHead(); scan();
    const QString last = s.value("lastPlace").toString(); if (last.startsWith('/') && QFileInfo::exists(last + "/.git")) open(last); // Datenbanken erst auf Wunsch verbinden
}
void Window::schemeChanged() { if (cfgS("theme") == "auto") applyPrefs("theme"); }
void Window::applyPrefs(const QString &k) {
    static const QSet<QString> look{"tintWindow", "bgColor", "sideColor", "textColor", "look", "theme", "accent", "font", "fontSize"};
    if (look.contains(k)) { Theme::apply(*qApp); m_finder->setIcon(Theme::icon("folder")); m_term->setIcon(Theme::icon("terminal")); m_reload->setIcon(Theme::icon("rotate")); }
    m_git->applyPrefs(); m_diff->applyPrefs(); m_db->applyPrefs(); if (k.startsWith("gitScan")) scan(); if (k == "gitLog") m_git->refresh(); if (k.startsWith("side") || look.contains(k)) rebuild();
}
QAction *Window::add(QMenu *m, const QString &id, const QString &text, const QKeySequence &key, std::function<void()> fn) {
    auto *a = m->addAction(text); a->setShortcut(key); connect(a, &QAction::triggered, this, fn); addAction(a); m_act[id] = a; m_order << id; return a;
}
void Window::buildMenus() {
    auto *f = menuBar()->addMenu(L("File"));
    add(f, "addrepo", L("Add repository …"), QKeySequence("Ctrl+Shift+G"), [this] { m_ui->add(); }); add(f, "adddb", L("Add database …"), QKeySequence("Ctrl+Shift+K"), [this] { editDb({}); }); f->addSeparator();
    auto *cl = f->addAction(L("Close window")); cl->setShortcut(QKeySequence::Close); connect(cl, &QAction::triggered, this, &QWidget::close);
    add(f, "settings", L("Settings …"), QKeySequence("Ctrl+,"), [this] { showSettings(); })->setMenuRole(QAction::PreferencesRole); auto *ab = f->addAction(L("About Snuffle")); ab->setMenuRole(QAction::AboutRole); connect(ab, &QAction::triggered, this, [this] { showSettings()->showPage("About"); });
    auto *q = f->addAction(L("Quit")); q->setMenuRole(QAction::QuitRole); q->setShortcut(QKeySequence("Ctrl+Q")); connect(q, &QAction::triggered, this, &QWidget::close);
    auto *e = menuBar()->addMenu(L("Edit")); // gilt fuer das Feld, in dem man schreibt
    for (auto &[t, k, s] : {std::tuple{L("Undo"), QKeySequence::Undo, "undo"}, {L("Cut"), QKeySequence::Cut, "cut"}, {L("Copy"), QKeySequence::Copy, "copy"}, {L("Paste"), QKeySequence::Paste, "paste"}, {L("Select all"), QKeySequence::SelectAll, "selectAll"}})
        connect(e->addAction(t + '\t' + QKeySequence(k).toString(QKeySequence::NativeText)), &QAction::triggered, this, [s = s] { if (auto *w = QApplication::focusWidget(); w && w->metaObject()->indexOfMethod(QByteArray(s) + "()") >= 0) QMetaObject::invokeMethod(w, s); });
    auto *g = menuBar()->addMenu("Git"); auto git = [this](void (GitPanel::*fn)()) { return [this, fn] { if (m_stack->currentWidget() == m_repo) (m_git->*fn)(); }; };
    add(g, "gitfetch", "Fetch", QKeySequence("Ctrl+Shift+F"), [this] { if (m_stack->currentWidget() == m_repo) m_git->fetch(); }); add(g, "gitpull", "Pull", QKeySequence("Ctrl+Shift+L"), git(&GitPanel::pull)); add(g, "gitpush", "Push", QKeySequence("Ctrl+Shift+P"), git(&GitPanel::push)); g->addSeparator();
    add(g, "gitpublish", L("Publish to GitHub …"), {}, [this] { if (m_stack->currentWidget() == m_repo && m_git->state().ok && m_git->state().remotes.isEmpty()) m_ui->publish(m_git->state()); });
    auto *v = menuBar()->addMenu(L("View"));
    add(v, "reload", L("Reload"), QKeySequence("Ctrl+R"), [this] { scan(); if (m_stack->currentWidget() == m_repo) m_git->refresh(); else if (m_stack->currentWidget() == m_db) m_db->refresh(); });
    add(v, "finder", L("Show in Finder"), QKeySequence("Ctrl+Shift+O"), [this] { reveal(m_loc); }); add(v, "terminal", L("Open in Terminal"), QKeySequence("Ctrl+Shift+T"), [this] { terminal(m_loc); });
    SettingsDialog::loadShortcuts(m_act);
}
void Window::updateHead() {
    const bool repo = m_loc.startsWith('/'), lite = m_loc.startsWith("sqlite:"); DbConfig c = repo || m_loc.isEmpty() ? DbConfig{} : Db::find(m_loc); const bool file = lite || (!c.name.isEmpty() && c.kind == "sqlite");
    m_head->setVisible(!m_loc.isEmpty()); m_title->setText(repo ? Side::label(m_loc) : c.name);
    QString home = repo ? m_loc : file ? c.db : QString(); if (home.startsWith(QDir::homePath() + '/')) home.replace(0, QDir::homePath().size(), "~");
    m_sub->setText(!home.isEmpty() ? home : (Db::provider(c.host).isEmpty() ? QString() : Db::provider(c.host) + "  ·  ") + c.host);
    m_finder->setVisible(repo || file); m_term->setVisible(repo); m_act["finder"]->setEnabled(repo || file); m_act["terminal"]->setEnabled(repo); for (auto k : {"gitfetch", "gitpull", "gitpush", "gitpublish"}) m_act[k]->setEnabled(repo);
    setWindowTitle(m_title->text().isEmpty() ? QString(Brand::app) : m_title->text());
}
void Window::open(const QString &loc, const QString &pw) {
    if (loc.isEmpty() || loc.startsWith("add:")) return;
    const bool same = loc == m_loc && pw.isEmpty(); if (!same) closeDiff(); m_loc = loc;
    if (loc.startsWith('/')) { m_git->setDir(loc); if (same) m_git->refresh(); m_stack->setCurrentWidget(m_repo); }
    else { const DbConfig c = Db::find(loc); if (c.name.isEmpty()) { m_loc.clear(); m_stack->setCurrentIndex(0); } else { if (!same) m_db->openConnection(c, pw); m_stack->setCurrentWidget(m_db); m_db->focusMain(); } }
    updateHead(); m_side->viewport()->update();
}
bool Window::diffOpen() const { return !m_diff->isHidden(); }
void Window::showDiff(const DiffWant &w) {
    const bool was = diffOpen(); m_diff->open(w); m_diff->setVisible(true); m_git->setViewing(true);
    if (!was) { auto *t = m_git->findChild<QTabBar *>(); const int left = qMax(300, t ? t->sizeHint().width() + 28 : 0); m_repo->setSizes({left, qMax(300, m_repo->width() - left)}); } // mit grosser Schrift braucht die Git-Leiste mehr Platz
}
void Window::closeDiff() {
    if (!diffOpen()) return;
    const bool in = m_diff->isAncestorOf(QApplication::focusWidget()); m_git->setViewing(false); m_diff->hide(); m_diff->clear(); if (in) m_git->setFocus();
}
void Window::take(const QString &root, bool show) {
    auto l = list("repos"); if (!l.contains(root)) QSettings().setValue("repos", l << root);
    if (auto h = list("sideHidden"); h.removeAll(root)) QSettings().setValue("sideHidden", h);
    if (!m_repos.contains(root)) m_repos << root;
    rebuild(); if (show) open(root);
}
// Den ganzen Benutzerordner zu durchsuchen wuerde auf dem Mac nach dem Zugriff auf Schreibtisch, Dokumente und Downloads fragen
void Window::scan() {
    QStringList from; if (const QString r = cfgS("gitScanRoot"); !r.isEmpty()) from << r; else for (auto d : {"Projects", "Projekte", "Developer", "Code", "code", "GitHub", "git", "src", "repos"}) if (const QFileInfo f(QDir::homePath() + '/' + d); f.isDir()) if (const QString p = f.canonicalFilePath(); !from.contains(p)) from << p;
    QtConcurrent::run([from, d = cfgI("gitScanDepth"), max = cfgI("gitScanMax"), own = list("repos")] {
        QStringList l; for (auto &r : from) l += Git::scan(r, d); l.removeDuplicates(); l = l.mid(0, max); for (auto &p : own) if (!l.contains(p) && QFileInfo::exists(p + "/.git")) l << p; return l;
    }).then(this, [this](QStringList l) { if (l != m_repos) { m_repos = l; rebuild(); } });
}
void Window::rebuild() {
    m_side->clear(); const QStringList hidden = list("sideHidden");
    auto head = [this](const QString &t) { auto *h = new QListWidgetItem(t, m_side); h->setData(HeadRole, true); h->setFlags(Qt::NoItemFlags); };
    auto item = [&](const QString &t, const QString &loc, const char *icon) { if (hidden.contains(loc)) return; auto *i = new QListWidgetItem(t, m_side); i->setData(Loc, loc); i->setData(IconRole, icon); if (loc.startsWith('/')) i->setToolTip(loc); if (loc == m_loc) m_side->setCurrentItem(i); };
    head(L("Git repositories")); for (auto &r : m_repos) item(Side::label(r), r, "git"); item(L("Add …"), "add:repo", "plus");
    head(L("Databases")); for (auto &c : Db::load()) item(c.name, "db:" + c.name, "db"); item(L("Add …"), "add:db", "plus");
}
void Window::editDb(const DbConfig &old) { QString pw; const QString n = editDatabase(this, old, QDir::homePath(), &pw); if (n.isEmpty()) return; m_loc.clear(); rebuild(); open("db:" + n, pw); rebuild(); }
void Window::forget(const QString &loc) {
    if (loc.startsWith("db:")) { const DbConfig c = Db::find(loc); if (!ask(this, L("Remove “%1”?").arg(c.name), L("Only the entry and its saved password go away. The database stays as it is."), L("Remove"), true)) return; Db::forget(c); auto l = Db::load(); l.removeIf([&](auto &x) { return x.name == c.name; }); Db::save(l); }
    else { auto l = list("repos"); l.removeAll(loc); QSettings().setValue("repos", l); QSettings().setValue("sideHidden", list("sideHidden") << loc); }
    if (m_loc == loc) { closeDiff(); m_loc.clear(); m_stack->setCurrentIndex(0); updateHead(); }
    rebuild();
}
void Window::menu(QPoint p) {
    auto *i = m_side->itemAt(p); const QString l = i ? i->data(Loc).toString() : QString(); QMenu m;
    if (l.startsWith('/')) { m.addAction(L("Show in Finder"), [this, l] { reveal(l); }); m.addAction(L("Open in Terminal"), [this, l] { terminal(l); }); m.addSeparator(); m.addAction(L("Remove from sidebar"), [this, l] { forget(l); }); }
    else if (l.startsWith("db:")) { m.addAction(L("Edit …"), [this, l] { editDb(Db::find(l)); }); m.addAction(L("Remove …"), [this, l] { forget(l); }); }
    else { m.addAction(m_act["addrepo"]); m.addAction(m_act["adddb"]); if (const int n = list("sideHidden").size()) m.addAction(L("Hidden entries: %1").arg(n), [this] { QSettings().remove("sideHidden"); rebuild(); }); }
    m.exec(m_side->viewport()->mapToGlobal(p));
}
void Window::reveal(const QString &loc) { QString p = loc; if (!p.startsWith('/')) p = Db::find(loc).db; if (!p.startsWith('/')) return; launch("/usr/bin/open", QFileInfo(p).isDir() ? QStringList{p} : QStringList{"-R", p}); }
void Window::terminal(const QString &p) { if (p.startsWith('/')) launch("/usr/bin/open", {"-a", "Terminal", p}); }
SettingsDialog *Window::showSettings() {
    if (!m_settings) { m_settings = new SettingsDialog(m_act, m_order, this); m_settings->setAttribute(Qt::WA_DeleteOnClose); connect(m_settings, &QObject::destroyed, this, [this] { m_settings = nullptr; }); connect(m_settings, &SettingsDialog::sidebarChanged, this, &Window::rebuild); }
    m_settings->show(); m_settings->raise(); m_settings->activateWindow(); return m_settings;
}
void Window::changeEvent(QEvent *e) { if (e->type() == QEvent::ActivationChange && isActiveWindow() && m_stack->currentWidget() == m_repo) m_git->refresh(); QMainWindow::changeEvent(e); }
void Window::dragEnterEvent(QDragEnterEvent *e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
void Window::dropEvent(QDropEvent *e) {
    for (auto &u : e->mimeData()->urls()) if (const QString p = u.toLocalFile(); !p.isEmpty()) {
        if (Db::isSqlite(p)) open("sqlite:" + p); else if (const QString r = QFileInfo(p).isDir() ? Git::findRoot(p) : QString(); !r.isEmpty()) take(r, true); else tell(this, L("Snuffle cannot open this"), L("Drop a folder with a Git repository or an SQLite file."));
    }
    e->acceptProposedAction();
}
void Window::closeEvent(QCloseEvent *e) {
    if (!Ops::self()->active().isEmpty()) { if (!ask(this, L("Still working"), L("Something is still running. Cancel it and quit Snuffle?"), L("Quit"), true)) { e->ignore(); return; } Ops::self()->cancelAndWait(); }
    QSettings s; s.setValue("geometry", saveGeometry()); s.setValue("sideState", m_split->saveState()); s.setValue("lastPlace", m_loc); s.sync(); e->accept();
}
