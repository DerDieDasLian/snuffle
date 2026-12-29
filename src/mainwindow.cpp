#include "i18n.h"
#include "mainwindow.h"
#include "diffview.h"
#include "gitpanel.h"
#include "settings.h"
#include "settingsdialog.h"
#include "branding.h"
#include "updater.h"
#include "widgets.h"
#include "quicklook.h"
#include "pane.h"
#include "dialogs.h"
#include "sidebar.h"
#include "chooser.h"
#include "agent.h"
#include "dbview.h"
#include "preview.h"
#include "remote.h"
#include "s3.h"
#include "tags.h"
#include "theme.h"
#include <malloc.h>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QGridLayout>
#include <QJsonArray>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyleHints>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWindow>
#include <QtConcurrent>
using namespace Side;
void MainWindow::saveList(const char *k, const QStringList &l) const { QSettings().setValue(k, l); }

MainWindow::MainWindow(const QString &start) {
    setWindowTitle("Snuffle");
    m_frameless = framelessWanted();
    if (m_frameless) setWindowFlag(Qt::FramelessWindowHint); // Seiten- und Werkzeugleiste sind dann zugleich Titelleiste
    m_a = new Pane; m_b = new Pane; m_preview = new Preview; m_git = new GitPanel;
    m_side = new QListWidget; m_side->setObjectName("sidebar"); m_side->setItemDelegate(new SideDelegate(this, [this] { return m_active ? m_active->loc() : QString(); }));
    m_side->setContextMenuPolicy(Qt::CustomContextMenu); m_side->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_side->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel); m_side->setAccessibleName(L("Sidebar"));
    m_side->installEventFilter(this);
    m_sideWrap = new QWidget; m_sideWrap->setObjectName("sidewrap"); m_sideWrap->setAttribute(Qt::WA_StyledBackground); m_sideWrap->setMinimumWidth(150); m_sideWrap->installEventFilter(this);
    m_lightsA = new Lights(!isTiling()); m_lightsB = new Lights(!isTiling()); m_lightsR = new Lights(!isTiling(), true);
    auto *sw = new QVBoxLayout(m_sideWrap); sw->setContentsMargins(0, 0, 0, 6); sw->setSpacing(0);
    auto *lr = new QHBoxLayout; lr->setContentsMargins(20, 17, 0, 11); lr->addWidget(m_lightsA); lr->addStretch(); sw->addLayout(lr); sw->addWidget(m_side, 1);
    buildActions();
    m_bar = buildToolbar();
    m_split = new QSplitter; m_split->addWidget(m_a); m_split->addWidget(m_b); m_split->setChildrenCollapsible(false);
    m_panel = new QStackedWidget; m_panel->addWidget(m_preview); m_panel->addWidget(m_git);
    auto *body = new QSplitter; body->setObjectName("body"); m_diff = new DiffView; m_main = new QStackedWidget; m_main->addWidget(m_split); m_main->addWidget(m_diff); body->addWidget(m_main); body->addWidget(m_panel); body->setStretchFactor(0, 1); body->setStretchFactor(1, 0); body->setSizes({900, 300}); body->setChildrenCollapsible(false);
    auto *right = new QWidget; auto *rl = new QVBoxLayout(right); rl->setContentsMargins(0, 0, 0, 0); rl->setSpacing(0); rl->addWidget(m_bar); rl->addWidget(body, 1);
    m_outer = new QSplitter; m_outer->addWidget(m_sideWrap); m_outer->addWidget(right);
    m_outer->setStretchFactor(0, 0); m_outer->setStretchFactor(1, 1); m_outer->setSizes({210, 1100}); m_outer->setChildrenCollapsible(false); m_outer->setHandleWidth(1); body->setHandleWidth(1); m_split->setHandleWidth(1);
    m_jobs = new QWidget; m_jobs->setObjectName("jobs");
    m_jobText = new QLabel; m_prog = new QProgressBar; m_prog->setTextVisible(false); m_prog->setFixedWidth(220);
    auto *stop = m_jobStop = new QToolButton; stop->setToolTip(L("Cancel task")); stop->setAccessibleName(L("Cancel task"));
    auto *jl = new QHBoxLayout(m_jobs); jl->setContentsMargins(12, 4, 8, 4); jl->addWidget(m_jobText, 1); jl->addWidget(m_prog); jl->addWidget(stop);
    m_jobs->hide();
    m_upd = new QWidget; m_upd->setObjectName("jobs"); m_upd->hide();
    m_updText = new QLabel; m_updText->setTextFormat(Qt::PlainText); m_updBtn = new QPushButton;
    auto *news = new QPushButton(L("What's new")), *later = new QPushButton(L("Later"));
    auto *ul = new QHBoxLayout(m_upd); ul->setContentsMargins(14, 6, 10, 6); ul->addWidget(m_updText, 1); ul->addWidget(news); ul->addWidget(later); ul->addWidget(m_updBtn);
    connect(news, &QPushButton::clicked, this, [this] { showSettings("Updates"); });
    connect(later, &QPushButton::clicked, this, [this] { m_hideUpdate = true; showUpdate(); });
    connect(m_updBtn, &QPushButton::clicked, this, [this] { if (Updater::self()->state() == Updater::Ready) restart(); else Updater::self()->install(); });
    connect(Updater::self(), &Updater::changed, this, &MainWindow::showUpdate);
    auto *c = new QWidget; auto *l = new QVBoxLayout(c); l->setContentsMargins(0, 0, 0, 0); l->setSpacing(0);
    l->addWidget(m_outer, 1); l->addWidget(m_upd); l->addWidget(m_jobs);
    setCentralWidget(c);
    hook(m_a); hook(m_b);

    QSettings s;
    resize(1280, 780);
    restoreGeometry(s.value("geometry").toByteArray());
    if (s.contains("sideState")) m_outer->restoreState(s.value("sideState").toByteArray());
    if (s.contains("panelState")) body->restoreState(s.value("panelState").toByteArray());
    m_sideWrap->setVisible(s.value("sidebar", true).toBool());
    m_b->hide();
    activate(m_a);

    connect(m_side, &QListWidget::itemClicked, this, &MainWindow::sideOpen);
    connect(m_side, &QWidget::customContextMenuRequested, this, &MainWindow::sideMenu);
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *n) { for (auto *p : {m_a, m_b}) if (n && p->isAncestorOf(n) && p != m_active) activate(p); });
    m_prevTimer.setSingleShot(true); m_prevTimer.setInterval(50); connect(&m_prevTimer, &QTimer::timeout, this, &MainWindow::updatePreview);
#ifdef __GLIBC__
    // Kurz nach dem Laden gibt Snuffle freien Speicher ans System zurueck, sonst behaelt er den Platz des groessten Ordners
    m_trim.setSingleShot(true); m_trim.setInterval(500); connect(&m_trim, &QTimer::timeout, this, [] { malloc_trim(0); });
#endif
    m_searchTimer.setSingleShot(true); m_searchTimer.setInterval(140); connect(&m_searchTimer, &QTimer::timeout, this, [this] { m_active->search(m_search->text()); });
    connect(Settings::self(), &Settings::changed, this, &MainWindow::applyPrefs);
    // Per Name statt Typ: das fertige Paket wird mit Qt 6.4 gebaut, das Signal gibt es erst ab 6.5
    if (auto *h = qApp->styleHints(); h->metaObject()->indexOfSignal("colorSchemeChanged(Qt::ColorScheme)") >= 0) connect(h, SIGNAL(colorSchemeChanged(Qt::ColorScheme)), this, SLOT(schemeChanged()));
    connect(m_git, &GitPanel::publishWanted, this, &MainWindow::publishRepo);
    connect(m_git, &GitPanel::diffWanted, this, &MainWindow::showDiff); connect(m_git, &GitPanel::diffClosed, this, &MainWindow::closeDiff); connect(m_git, &GitPanel::loaded, m_diff, [this] { if (!m_git->picking()) m_diff->reload(); }); connect(m_git, &GitPanel::diffFocus, m_diff, [this] { m_diff->text()->setFocus(Qt::TabFocusReason); });
    connect(m_diff, &DiffView::sectionsWanted, m_git, &GitPanel::pickSections); connect(m_diff, &DiffView::solveWanted, m_git, &GitPanel::solve); connect(m_diff, &DiffView::solveWholeWanted, m_git, &GitPanel::solveWhole);
    connect(m_diff, &DiffView::closeWanted, this, &MainWindow::closeDiff); connect(m_diff, &DiffView::discardWanted, m_git, &GitPanel::discard); connect(m_diff, &DiffView::undoWanted, m_git, &GitPanel::undo);
    connect(m_git, &GitPanel::repoChanged, this, [this] { for (auto *p : {m_a, m_b}) if (!p->isHidden()) p->reload(); });

    auto *ops = Ops::self();
    connect(stop, &QToolButton::clicked, this, [ops] { if (!ops->active().isEmpty()) ops->active().first()->cancel = true; });
    m_jobTimer.setInterval(120);
    connect(&m_jobTimer, &QTimer::timeout, this, [this, ops] {
        auto a = ops->active();
        if (a.isEmpty()) { m_jobs->hide(); m_jobTimer.stop(); return; }
        auto &j = a.first();
        qint64 t = j->total, d = j->done;
        m_jobText->setText((j->cancel ? L("Cancelling: %1").arg(j->title) : j->title) + (t ? "   " + L("%1 of %2").arg(humanSize(d), humanSize(t)) : "") + (a.size() > 1 ? "   " + L("(+%1 more)").arg(a.size() - 1) : ""));
        const int pc = j->percent; m_prog->setRange(0, t || pc >= 0 ? 1000 : 0); if (pc >= 0) m_prog->setValue(pc * 10); else if (t) m_prog->setValue(qMin<qint64>(1000, d * 1000 / t));
        m_jobs->show();
    });
    connect(ops, &Ops::started, this, [this] { if (!m_jobTimer.isActive()) m_jobTimer.start(); });
    connect(ops, &Ops::finished, this, [this](JobPtr j) {
        for (auto *p : {m_a, m_b}) if (!p->isHidden()) p->reload();
        if (!j->errors.isEmpty()) error((j->errors.size() > 1 ? L("%1: %2 errors").arg(j->title).arg(j->errors.size()) : L("Failed: %1").arg(j->title)), j->errors.mid(0, 12).join('\n'));
    });
    connect(ops, &Ops::created, this, [this](const QString &p) { m_active->selectLater(p); });
    ops->onConflict = [this](const QString &n, bool *all) {
        Alert b(Alert::Question, L("“%1” already exists here.").arg(n), L("Replacing moves the old version to the trash if the drive has one. Otherwise Snuffle asks again."), this);
        b.add(L("Cancel")); b.add(L("Skip")); b.add(L("Replace")); b.add(L("Keep both"), true);
        auto *rest = new QCheckBox(L("Do this for all others")); b.add(rest);
        const int k = b.run(); *all = rest->isChecked();
        return k == 3 ? Conflict::KeepBoth : k == 2 ? Conflict::Replace : k == 1 ? Conflict::Skip : Conflict::Abort;
    };
    ops->onNoTrash = [this](const QString &n, bool *all) {
        Alert b(Alert::Warning, L("Delete the old version of “%1” permanently?").arg(n), L("It cannot be moved to the trash here. If you replace it, it is gone for good."), this);
        b.add(L("Cancel")); b.add(L("Skip")); b.add(L("Replace")); b.add(L("Keep both"), true);
        auto *rest = new QCheckBox(L("Do this for all others")); b.add(rest);
        const int k = b.run(); *all = rest->isChecked();
        return k == 3 ? Conflict::KeepBoth : k == 2 ? Conflict::Replace : k == 1 ? Conflict::Skip : Conflict::Abort;
    };
    ops->onPassword = [this](const QString &a) { return QInputDialog::getText(this, L("Password needed"), L("%1 is encrypted.\nPassword:").arg(a), QLineEdit::Password); };
    auto *rem = Remote::self();
    rem->onPassword = [this](const QString &m, bool needUser, QString *u, QString *pw) {
        QDialog d(this); d.setWindowTitle(L("Sign in"));
        auto *f = new QFormLayout(&d); auto *t = new QLabel(m); t->setTextFormat(Qt::PlainText); t->setWordWrap(true); f->addRow(t);
        auto *ue = new QLineEdit(*u), *pe = new QLineEdit; pe->setEchoMode(QLineEdit::Password);
        if (needUser) f->addRow(L("User"), ue);
        f->addRow(L("Password"), pe);
        auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); f->addRow(bb);
        connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept); connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
        pe->setFocus();
        if (d.exec() != QDialog::Accepted) return false;
        *u = ue->text(); *pw = pe->text();
        return true;
    };
    rem->onQuestion = [this](const QString &m, const QStringList &ch) {
        Alert b(Alert::Question, L("Confirm server"), m, this); for (auto &x : ch) b.add(x); return b.run();
    };
    connect(rem, &Remote::devicesChanged, this, &MainWindow::rebuildSidebar, Qt::QueuedConnection);

    auto *ag = Agent::self();
    ag->view = [this] {
        QJsonArray panes; for (auto *p : {m_a, m_b}) if (!p->isHidden()) { QJsonObject o{{"location", p->isDb() ? "database: " + p->title() : p->loc()}, {"active", p == m_active}, {"selected", QJsonArray::fromStringList(p->selectedPaths().mid(0, 500))}}; if (!p->git().branch.isEmpty()) o["gitBranch"] = p->git().branch; panes << o; }
        return QJsonObject{{"panes", panes}};
    };
    ag->reveal = [this](const QString &p) { QFileInfo f(p); if (f.isDir()) m_active->go(p); else m_active->go(f.absolutePath(), f.fileName()); return QString(); };
    ag->window = this; connect(ag, &Agent::databaseChanged, this, [this](const QString &n) { for (auto *p : {m_a, m_b}) if (p->loc() == "db:" + n && p->db()) p->db()->refresh(); });
    connect(ag, &Agent::used, this, [this] { m_agentBtn->show(); m_agentTimer.start(); });
    m_agentTimer.setSingleShot(true); m_agentTimer.setInterval(60000); connect(&m_agentTimer, &QTimer::timeout, m_agentBtn, &QWidget::hide);
    applyPrefs("start");
    QTimer::singleShot(200, this, [] { Agent::self()->apply(); });
    showPanel(s.value("panel", 0).toInt());
    QString first = start;
    if (first.isEmpty()) { QString w = cfgS("startWhere"), c = w == "last" ? s.value("first").toString() : w == "custom" ? cfgS("startPath") : QString(); first = !c.isEmpty() && !isRemotePath(c) && QFileInfo(c).isDir() ? c : QDir::homePath(); }
    openLocation(first);
    QString sp = cfgS("startSplit");
    if (sp == "on" || (sp == "last" && s.value("split", true).toBool())) setSplit(true);
    m_a->focusView();
    rebuildSidebar();
    QTimer::singleShot(8000, this, [] { Updater::self()->autoCheck(); });
    QString before = s.value("version").toString(); // leer beim allerersten Start
    if (before != Brand::version) { s.setValue("version", Brand::version); if (!before.isEmpty() && cfgB("showNews")) QTimer::singleShot(300, this, [this] { showSettings("Updates"); }); }
    QTimer::singleShot(400, this, &MainWindow::scanRepos); // nicht fuer den Start noetig
}
void MainWindow::scanRepos() {
    if (!cfgB("sideGit")) return;
    QString r = cfgS("gitScanRoot");
    // Selbst hinzugefuegte stehen immer in der Liste, auch wenn die Suche sie nicht findet
    QtConcurrent::run([r = r.isEmpty() ? QDir::homePath() : r, d = cfgI("gitScanDepth"), max = cfgI("gitScanMax"), own = list("repos")] {
        QStringList l = Git::scan(r, d).mid(0, max), mine; for (auto &p : own) if (!l.contains(p) && QFileInfo::exists(p + "/.git")) mine << p; return std::pair{l + mine, mine};
    }).then(this, [this](std::pair<QStringList, QStringList> l) { m_ownRepos = l.second; if (l.first != m_repos) { m_repos = l.first; rebuildSidebar(); } });
}
void MainWindow::showUpdate() {
    auto *u = Updater::self(); auto s = u->state();
    m_upd->setVisible(!m_hideUpdate && (s == Updater::Available || s == Updater::Downloading || s == Updater::Ready || (s == Updater::Failed && !u->version().isEmpty())));
    m_updText->setText(s == Updater::Available ? L("Version %1 is available.").arg(u->version()) : s == Updater::Downloading ? L("Downloading version %1: %2 %").arg(u->version()).arg(u->percent()) : s == Updater::Ready ? L("Version %1 is installed and runs after a restart.").arg(u->version()) : u->error());
    m_updBtn->setText(s == Updater::Ready ? L("Restart") : s == Updater::Failed ? L("Try again") : L("Install")); m_updBtn->setEnabled(s != Updater::Downloading);
}
void MainWindow::restart() { m_restart = true; if (!close()) m_restart = false; }
void MainWindow::refreshIcons() {
    for (auto it = m_icons.begin(); it != m_icons.end(); ++it) m_act[it.key()]->setIcon(Theme::icon(it.value()));
    m_jobStop->setIcon(Theme::icon("close")); m_agentBtn->setIcon(Theme::icon("agent", Theme::get().tint)); m_lens->setIcon(Theme::icon("search", Theme::get().dim));
}
void MainWindow::refreshActive() { bool sp = !m_b->isHidden(); m_a->setActive(m_active == m_a, sp); m_b->setActive(m_active == m_b, sp); }
void MainWindow::schemeChanged() { if (cfgS("theme") == "auto") applyPrefs("theme"); }
void MainWindow::applyPrefs(const QString &k) {
    static const QSet<QString> look{"tintWindow", "bgColor", "sideColor", "textColor", "folderColor", "userStyle", "look", "theme", "accent", "font", "fontSize"};
    if (look.contains(k)) Theme::apply(*qApp);
    if (look.contains(k) || k == "start") refreshIcons();
    reloadFormats();
    Pane::showHidden = cfgB("hidden"); m_act["hidden"]->setChecked(Pane::showHidden);
    for (auto it = m_tb.begin(); it != m_tb.end(); ++it) it.value()->setVisible(cfgB(it.key().toLatin1()));
    m_bar->setVisible(cfgB("toolbar")); m_search->setVisible(cfgB("tbSearch")); for (auto *b : m_nav) b->setVisible(cfgB("tbNav"));
    for (auto *c : m_pills) { bool any = false; for (auto *b : c->findChildren<QToolButton *>()) any |= !b->isHidden(); c->setVisible(any); c->layout()->setSpacing(Theme::get().m3 ? 5 : 1); }
    m_title->setStyleSheet(cfgB("tbTitle") ? QString() : QString("color:transparent")); // haelt weiter den Platz zum Ziehen frei
    const int ic = cfgI("tbIcon"); for (auto *b : m_bar->findChildren<QToolButton *>()) b->setIconSize({ic, ic});
    m_search->setFixedWidth(cfgI("searchWidth")); m_searchTimer.setInterval(cfgI("searchDelay"));
    QString ws = cfgS("windowStyle");
    if (ws == "auto" || ws == "system") ws = cfgS("look") != "mac" ? "right" : "mac"; // "system" ohne Neustart: Rahmen fehlt noch
    bool lights = m_frameless && ws == "mac";
    m_lightsR->setVisible(m_frameless && ws == "right");
    m_lightsA->setVisible(lights); m_lightsB->setVisible(lights && m_sideWrap->isHidden());
    m_preview->applyPrefs(); m_git->applyPrefs(); m_diff->applyPrefs();
    for (auto *p : {m_a, m_b}) p->applyPrefs();
    refreshActive();
    if (k == "start") return;
    if (k == "agent") Agent::self()->apply();
    static const QSet<QString> list{"hidden", "foldersFirst", "naturalSort", "caseSort", "expandable"};
    if (list.contains(k)) for (auto *p : {m_a, m_b}) p->reload();
    if (k.startsWith("gitScan") || k == "sideGit") scanRepos();
    if (k == "gitLog") m_git->refresh();
    if (k.startsWith("side") || look.contains(k)) rebuildSidebar();
    m_prevTimer.start();
}
void MainWindow::quickLook() { if (auto *q = QuickLook::toggle(m_active, this)) connect(q, &QuickLook::openFile, this, &MainWindow::openFile); }
void MainWindow::showPanel(int w) {
    m_want = w; if (w >= 0) m_panel->setCurrentIndex(w);
    m_act["preview"]->setChecked(w == 0); m_act["git"]->setChecked(w == 1);
    fitPanel();
    if (w == 1) { m_git->setDir(m_active->dir()); m_git->refresh(); } else m_prevTimer.start();
}
bool MainWindow::diffOpen() const { return m_main->currentWidget() == m_diff; }
void MainWindow::showDiff(const DiffWant &w) { m_diffLoc = m_active->loc(); m_diff->open(w); m_main->setCurrentWidget(m_diff); m_git->setViewing(true); }
void MainWindow::closeDiff() {
    if (!diffOpen()) return;
    const bool in = m_diff->isAncestorOf(QApplication::focusWidget()); m_git->setViewing(false); m_main->setCurrentWidget(m_split); m_diff->clear(); if (in) m_active->focusView();
}
bool MainWindow::panelVisible() const { return !m_panel->isHidden(); }
// Die Leiste merkt sich, was eingeschaltet ist, zeigt sich aber nur, wenn sie hier etwas zu zeigen hat
void MainWindow::fitPanel() {
    const bool files = !m_active->isDb(), folder = files && !m_active->dir().isEmpty(), known = !folder || m_active->gitKnown(), repo = folder && !m_active->git().root.isEmpty();
    m_act["preview"]->setEnabled(files); if (known) m_act["git"]->setEnabled(repo);
    if (m_want == 1 && !known) return; // git antwortet gleich, bis dahin nicht flackern
    m_panel->setVisible(files && (m_want == 1 ? repo : m_want == 0 && !m_active->selected().isEmpty()));
    if (m_panel->isHidden() || m_want != 1) closeDiff();
}
SettingsDialog *MainWindow::showSettings(const QString &page) { // page: englischer Name aus settings.cpp
    if (!m_settings) { m_settings = new SettingsDialog(m_act, m_order, this); m_settings->setAttribute(Qt::WA_DeleteOnClose); connect(m_settings, &SettingsDialog::restartWanted, this, &MainWindow::restart); connect(m_settings, &SettingsDialog::sidebarChanged, this, &MainWindow::rebuildSidebar); }
    if (!page.isEmpty()) m_settings->showPage(page);
    m_settings->show(); m_settings->raise(); m_settings->activateWindow();
    return m_settings;
}
MainWindow::~MainWindow() {
    disconnect(qApp, nullptr, this, nullptr); Updater::self()->disconnect(this); Agent::self()->disconnect(this); Agent::self()->view = {}; if (Agent::self()->window == this) Agent::self()->window = nullptr; Agent::self()->reveal = {}; Ops::self()->disconnect(this); Remote::self()->disconnect(this);
    for (auto *p : {m_a, m_b}) { p->disconnect(this); p->model()->disconnect(this); p->view()->disconnect(this); p->view()->selectionModel()->disconnect(this); }
}
void MainWindow::hook(Pane *p) {
    connect(p, &Pane::changed, this, [this, p] { if (p == m_active) refreshUi(); });
    connect(p, &Pane::selectionChanged, this, [this, p] { if (p == m_active) { m_prevTimer.start(); } });
    connect(p->view()->selectionModel(), &QItemSelectionModel::currentChanged, this, [this, p] { if (p == m_active) m_prevTimer.start(); });
    connect(p, &Pane::loaded, this, [this, p] { if (p == m_active) m_prevTimer.start(); m_trim.start(); });
    connect(p, &Pane::renameWanted, this, &MainWindow::rename);
    connect(p, &Pane::gitChanged, this, [this, p] { if (p != m_active) return; fitPanel(); if (m_act["git"]->isChecked()) m_git->refresh(); });
    connect(p, &Pane::openFile, this, &MainWindow::openFile);
    connect(p, &Pane::openUri, this, &MainWindow::openLocation);
    connect(p, &Pane::menu, this, &MainWindow::showMenu);
    connect(p, &Pane::preview, this, [this] { if (cfgS("spaceKey") == "panel") m_act["preview"]->trigger(); else quickLook(); });
    connect(p, &Pane::searchEnded, this, [this, p] { if (p == m_active) { bool had = !m_search->text().isEmpty(); { QSignalBlocker b(m_search); m_search->clear(); } if (had) p->search({}); p->focusView(); } });
    connect(p, &Pane::switchPane, this, [this] { if (m_b->isHidden()) { m_side->setFocus(); return; } activate(other()); m_active->focusView(); });
    connect(p->model(), &DirModel::renameRequested, this, [](QString o, QString n) { Ops::self()->rename(o, n); });
    connect(p->view(), &FileView::dropped, this, [](QStringList l, QString d, bool move) { Ops::self()->transfer(l, d, move); });
}
void MainWindow::activate(Pane *p) {
    if (m_active == p) return;
    m_active = p; if (m_main->currentWidget() == m_diff) closeDiff();
    refreshActive();
    { QSignalBlocker b(m_search); m_search->clear(); }
    refreshUi(); m_prevTimer.start();
}
void MainWindow::refreshUi() {
    if (diffOpen() && m_active->loc() != m_diffLoc) closeDiff();
    m_title->setText(m_active->title()); setWindowTitle(m_active->title() + " – Snuffle");
    m_act["back"]->setEnabled(m_active->canBack()); m_act["forward"]->setEnabled(m_active->canForward());
    m_act["up"]->setEnabled(!m_active->dir().isEmpty() && m_active->loc() != "/"); m_act["mkdir"]->setEnabled(!m_active->dir().isEmpty());
    m_search->setEnabled(!m_active->dir().isEmpty());
    m_side->viewport()->update();
    fitPanel(); if (m_act["git"]->isChecked()) m_git->setDir(m_active->dir());
}
void MainWindow::updatePreview() {
    fitPanel();
    if (!m_act["preview"]->isChecked()) return;
    auto s = m_active->selected();
    qint64 size = 0;
    for (auto &e : s) if (!e.isDir) size += e.size;
    m_preview->show(s.size() == 1 ? &s[0] : nullptr, s.size(), size);
}
QAction *MainWindow::add(const QString &id, const QString &text, const QList<QKeySequence> &keys, std::function<void()> fn, const QString &icon) {
    auto *a = new QAction(text, this);
    a->setShortcuts(keys);
    if (!icon.isEmpty()) m_icons[id] = icon;
    // Solange die Aenderungen gross offen sind, ist die Dateiliste verdeckt: nichts darf dort ungesehen etwas tun
    static const QSet<QString> files{"mkdir", "rename", "copy", "cut", "paste", "copypath", "selectall", "toother", "moveother", "trash", "delete", "zip", "unzip"}, back{"back", "forward", "up", "path", "search", "split", "preview", "quicklook"};
    connect(a, &QAction::triggered, this, [this, fn, no = files.contains(id) || id.startsWith("tag"), out = back.contains(id), end = id == "back"] { if (diffOpen()) { if (no) return; if (out) closeDiff(); if (end) return; } fn(); });
    addAction(a);
    m_act[id] = a; m_order << id;
    return a;
}
void MainWindow::buildActions() {
    using K = QKeySequence;
    add("back", L("Back"), {K("Alt+Left")}, [this] { m_active->back(); }, "back");
    add("forward", L("Forward"), {K("Alt+Right")}, [this] { m_active->forward(); }, "forward");
    add("up", L("Parent folder"), {K("Alt+Up")}, [this] { m_active->up(); }, "up");
    add("path", L("Enter path"), {K("Ctrl+L")}, [this] { m_active->pathBar()->edit(); });
    add("search", L("Search in subfolders"), {K("Ctrl+F")}, [this] { m_bar->show(); m_search->show(); m_search->setFocus(); m_search->selectAll(); }, "search");
    add("sidefocus", L("Go to sidebar"), {K("Ctrl+E")}, [this] { m_sideWrap->show(); m_lightsB->hide(); m_side->setFocus(); });
    add("split", L("Split view"), {K("Ctrl+T")}, [this] { setSplit(m_b->isHidden()); }, "split")->setCheckable(true);
    add("preview", L("Preview"), {K("Ctrl+P")}, [this] { showPanel(m_want == 0 ? -1 : 0); }, "preview")->setCheckable(true);
    add("quicklook", L("Quick Look"), {K("Ctrl+Y")}, [this] { quickLook(); }, "eye");
    add("git", L("Git panel"), {K("Ctrl+G")}, [this] { showPanel(m_want == 1 ? -1 : 1); }, "git")->setCheckable(true);
    add("sidebar", L("Show or hide sidebar"), {K("Ctrl+B")}, [this] { m_sideWrap->setVisible(m_sideWrap->isHidden()); applyPrefs("start"); });
    add("hidden", L("Hidden files"), {K("Ctrl+H")}, [] { Settings::self()->set("hidden", !cfgB("hidden")); }, "eye")->setCheckable(true);
    add("refresh", L("Reload"), {K("Ctrl+R")}, [this] { m_active->reload(); });
    add("mkdir", L("New folder …"), {K("F7"), K("Ctrl+Shift+N")}, [this] { newFolder(); }, "newfolder");
    add("rename", L("Rename"), {K("F2")}, [this] { rename(); });
    add("copy", L("Copy"), {K::Copy}, [this] { copyToClipboard(false); });
    add("cut", L("Cut"), {K::Cut}, [this] { copyToClipboard(true); });
    add("paste", L("Paste"), {K::Paste}, [this] { paste(); });
    add("copypath", L("Copy path"), {K("Ctrl+Shift+C")}, [this] { auto l = m_active->selectedPaths(); QApplication::clipboard()->setText(l.isEmpty() ? m_active->dir() : l.join('\n')); });
    add("selectall", L("Select all"), {K::SelectAll}, [this] { if (!m_active->isDb()) m_active->view()->selectAll(); });
    add("toother", L("Copy to the other side"), {K("F5")}, [this] { toOther(false); });
    add("moveother", L("Move to the other side"), {K("F6")}, [this] { toOther(true); });
    add("trash", L("Move to trash"), {K("Del")}, [this] { trash(); });
    add("delete", L("Delete permanently …"), {K("Shift+Del")}, [this] { removeForever(); });
    add("zip", L("Compress to ZIP"), {K("Ctrl+Shift+Z")}, [this] { auto l = m_active->selectedPaths(); if (!l.isEmpty() && !m_active->dir().isEmpty()) Ops::self()->zip(l, m_active->dir()); });
    add("unzip", L("Extract here"), {K("Ctrl+Shift+E")}, [this] { QStringList l; for (auto &e : m_active->selected()) if (!e.isDir && isArchive(e.name)) l << e.path(); if (!l.isEmpty() && !m_active->dir().isEmpty()) Ops::self()->unzip(l, m_active->dir()); });
    for (int i = 0; i < 7; ++i) { QString t = QString::fromUtf8(Tags::defs[i].name); add("tag" + QString::number(i), L("Tag “%1”").arg(Tags::label(t)), {K("Ctrl+" + QString::number(i + 1))}, [this, t] { toggleTag(t); }); }
    add("terminal", L("Open terminal here"), {K("F4")}, [this] { terminal(); }, "terminal");
    add("server", L("Connect to server …"), {K("Ctrl+K")}, [this] { addServer(); });
    add("db", L("Add database …"), {K("Ctrl+Shift+K")}, [this] { addDb(); });
    auto git = [this](auto fn) { return [this, fn] { showPanel(1); if (!m_git->state().ok) { QTimer::singleShot(400, this, [this, fn] { if (m_git->state().ok) fn(m_git); }); return; } fn(m_git); }; };
    add("addrepo", L("Add repository …"), {K("Ctrl+Shift+G")}, [this] { addRepo(); });
    add("gitfetch", "Git: Fetch", {}, git([](GitPanel *g) { if (!g->state().remotes.isEmpty()) g->fetch(); }));
    add("gitpull", "Git: Pull", {K("Ctrl+Shift+L")}, git([](GitPanel *g) { if (!g->state().upstream.isEmpty()) g->pull(); }));
    add("gitpush", "Git: Push", {K("Ctrl+Shift+U")}, git([](GitPanel *g) { if (!g->state().remotes.isEmpty()) g->push(); }));
    add("gitpublish", L("Git: Publish to GitHub …"), {}, git([this](GitPanel *g) { if (g->state().ok && g->state().remotes.isEmpty()) publishRepo(); }));
    add("settings", L("Settings"), {K("Ctrl+,")}, [this] { showSettings(); }, "gear");
    add("help", L("Shortcuts"), {K("F1")}, [this] { help(); }, "help");
    add("quit", L("Quit"), {K("Ctrl+Q"), K("Ctrl+W")}, [this] { close(); });
    SettingsDialog::loadShortcuts(m_act);
}
QWidget *MainWindow::buildToolbar() {
    auto *w = new QWidget; w->setObjectName("toolbar"); w->installEventFilter(this);
    auto *l = new QHBoxLayout(w); l->setContentsMargins(10, 7, 10, 7); l->setSpacing(3);
    QHBoxLayout *in = nullptr;
    auto pill = [&] { auto *c = new QWidget; c->setObjectName("pill"); c->setAttribute(Qt::WA_StyledBackground); in = new QHBoxLayout(c); in->setContentsMargins(2, 2, 2, 2); in->setSpacing(1); m_pills << c; l->addWidget(c, 0, Qt::AlignVCenter); };
    auto btn = [&](const char *id) { auto *b = new Tool; b->setDefaultAction(m_act[id]); b->setIconSize({18, 18}); b->setFocusPolicy(Qt::NoFocus); in->addWidget(b); return b; };
    l->setContentsMargins(12, 9, 14, 9); l->addWidget(m_lightsB); l->addSpacing(4);
    pill(); m_nav[0] = btn("back"); auto *line = new QWidget; line->setObjectName("pillline"); line->setAttribute(Qt::WA_StyledBackground); line->setFixedSize(1, 14); in->addWidget(line); m_nav[1] = btn("forward");
    m_title = new QLabel; m_title->setObjectName("title"); m_title->setTextFormat(Qt::PlainText); m_title->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); m_title->setIndent(0);
    l->addWidget(m_title, 1);
    m_agentBtn = new QToolButton; m_agentBtn->setFocusPolicy(Qt::NoFocus); m_agentBtn->setToolTip(L("An AI agent is using Snuffle")); m_agentBtn->setAccessibleName(m_agentBtn->toolTip()); m_agentBtn->hide(); l->addWidget(m_agentBtn); connect(m_agentBtn, &QToolButton::clicked, this, [this] { showSettings("AI agents"); });
    pill(); for (auto [k, id] : {std::pair{"tbUp", "up"}, {"tbMkdir", "mkdir"}, {"tbHidden", "hidden"}, {"tbTerminal", "terminal"}}) m_tb[k] = btn(id);
    l->addSpacing(4); pill(); for (auto [k, id] : {std::pair{"tbSplit", "split"}, {"tbPreview", "preview"}, {"tbGit", "git"}, {"tbSettings", "settings"}}) m_tb[k] = btn(id);
    l->addSpacing(8);
    m_search = new QLineEdit; m_search->setObjectName("search"); m_lens = m_search->addAction(QIcon(), QLineEdit::LeadingPosition); m_search->setPlaceholderText(L("Search")); m_search->setClearButtonEnabled(true);
    m_search->installEventFilter(this);
    connect(m_search, &QLineEdit::textChanged, this, [this] { m_searchTimer.start(); });
    l->addWidget(m_search); l->addSpacing(2); l->addWidget(m_lightsR);
    return w;
}
bool MainWindow::eventFilter(QObject *o, QEvent *e) {
    if ((o == m_bar || o == m_sideWrap) && m_frameless && windowHandle()) {
        if (e->type() == QEvent::MouseButtonPress && static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton) windowHandle()->startSystemMove();
        if (e->type() == QEvent::MouseButtonDblClick) { if (isMaximized()) showNormal(); else showMaximized(); }
    }
    if (o == m_search && e->type() == QEvent::ShortcutOverride && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) { e->accept(); return true; }
    if (o == m_search && e->type() == QEvent::KeyPress) {
        int k = static_cast<QKeyEvent *>(e)->key();
        if (k == Qt::Key_Escape) { m_searchTimer.stop(); m_search->clear(); m_searchTimer.stop(); m_active->search({}); m_active->focusView(); return true; }
        if (k == Qt::Key_Down || k == Qt::Key_Return || k == Qt::Key_Enter) {
            if (m_searchTimer.isActive()) { m_searchTimer.stop(); m_active->search(m_search->text()); }
            m_active->focusView();
            auto *v = m_active->view();
            if (v->selectionModel()->selectedRows().isEmpty() && m_active->model()->rowCount()) v->selectionModel()->setCurrentIndex(m_active->model()->index(0, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            return true;
        }
    }
    if (o == m_side && e->type() == QEvent::KeyPress) {
        int k = static_cast<QKeyEvent *>(e)->key();
        if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Right) { sideOpen(m_side->currentItem()); return true; }
        if (k == Qt::Key_Escape || k == Qt::Key_Tab) { m_active->focusView(); return true; }
    }
    return QMainWindow::eventFilter(o, e);
}
void MainWindow::changeEvent(QEvent *e) { if (e->type() == QEvent::ActivationChange && isActiveWindow() && m_active) m_active->refreshGit(); QMainWindow::changeEvent(e); }
void MainWindow::setSplit(bool on) {
    if (on == !m_b->isHidden()) { m_act["split"]->setChecked(on); return; }
    if (on && m_b->loc().isEmpty()) { QString p = QSettings().value("second").toString(); m_b->go(p.startsWith('/') && !isRemotePath(p) && QFileInfo(p).isDir() ? p : QDir::homePath()); }
    m_b->setVisible(on);
    if (on) { int w = m_split->width() / 2; m_split->setSizes({w, w}); m_b->reload(); }
    else { // sichtbar bleibt immer die Haelfte, in der man gerade arbeitet
        if (m_active == m_b) { QString l = m_b->loc(); activate(m_a); m_a->go(l); }
        m_a->focusView();
    }
    m_act["split"]->setChecked(on); refreshActive();
}
void MainWindow::openLocation(const QString &loc) {
    static const QRegularExpression remote("^(sftp|ssh|ftp|ftps|smb|dav|davs)://");
    if (loc.startsWith("file://")) { openLocation(QUrl(loc).toLocalFile()); return; }
    if (loc.startsWith("s3://") && list("servers").contains(loc)) { openS3(loc); return; }
    if (remote.match(loc).hasMatch()) {
        QString uri = Remote::stripPassword(loc);
        m_title->setText(L("Connecting …"));
        QPointer<Pane> p = m_active;
        Remote::self()->mount(uri, [this, uri, p](QString path, QString err) {
            refreshUi();
            if (!err.isEmpty()) { error(L("Could not connect"), uri + "\n" + err); return; }
            auto l = list("servers");
            if (!l.contains(uri)) { l << uri; saveList("servers", l); }
            rebuildSidebar();
            if (p) p->go(path);
        });
        return;
    }
    if (loc.startsWith("tag:") || loc.startsWith("db:") || loc.startsWith("sqlite:")) { m_active->go(loc); return; }
    QFileInfo f(loc);
    QString p = f.absoluteFilePath();
    if (!isRemotePath(p) && f.isFile()) { if (cfgS("openSqlite") == "here" && Db::isSqlite(p)) m_active->go("sqlite:" + p); else m_active->go(f.absolutePath(), f.fileName()); } else m_active->go(QDir::cleanPath(p));
}
void MainWindow::openFile(const QString &p) {
    if (cfgS("openSqlite") == "here" && !isRemotePath(p) && Db::isSqlite(p)) { m_active->go("sqlite:" + p); return; }
    if (cfgS("openArchive") == "extract" && isArchive(p) && !m_active->dir().isEmpty() && !p.endsWith(".jar", Qt::CaseInsensitive)) { Ops::self()->unzip({p}, m_active->dir()); return; }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(p))) error(L("Could not open the file"), L("No app is set up for “%1”.").arg(p.section('/', -1)));
}
static const std::pair<const char *, const char *> sectionDefs[] = {{"sideFav", "Favorites"}, {"sideDrives", "Locations"}, {"sideServers", "Server"}, {"sideDbs", "Databases"}, {"sideGit", "Git repositories"}, {"sideTags", "Tags"}};
static QString sectionName(const QString &k) { for (auto &[x, n] : sectionDefs) if (k == QLatin1String(x)) return L(n); return k; }
static QStringList sections() { // eigene Reihenfolge, Unbekanntes und Fehlendes wird ausgeglichen
    QStringList all, r; for (auto &d : sectionDefs) all << d.first;
    for (auto &k : list("sideOrder")) if (all.contains(k) && !r.contains(k)) r << k;
    for (auto &k : all) if (!r.contains(k)) r << k;
    return r;
}
void MainWindow::rebuildSidebar() {
    QString cur = m_side->currentItem() ? m_side->currentItem()->data(Loc).toString() : QString();
    m_side->clear();
    QSettings st; const QStringList hidden = st.value("sideHidden").toStringList(); const QVariantMap names = st.value("sideNames").toMap(); const bool plus = cfgB("sideAdd");
    int n = 0;
    auto item = [&](const QString &t, const QString &loc, const QString &icon) {
        if (hidden.contains(loc) || (!plus && loc.startsWith("add:"))) return;
        QString own = names.value(loc).toString();
        auto *i = new QListWidgetItem(own.isEmpty() ? t : own, m_side); i->setData(Loc, loc); i->setData(IconRole, icon); i->setToolTip(loc.startsWith('/') ? loc : QString()); if (loc == cur) m_side->setCurrentItem(i);
        ++n;
    };
    auto fill = [&](const QString &k) {
        if (k == "sideFav") { for (auto &p : favorites()) item(Side::label(p), p, Side::icon(p)); item(L("Trash"), trashDir(), "trash"); }
        else if (k == "sideDrives") { item(L("Computer"), "/", "drive"); for (auto &d : Remote::self()->devices()) if (!isRemotePath(d.path)) item(d.name, d.mounted ? d.path : "dev:" + QString::number(d.id), "drive"); }
        else if (k == "sideServers") { for (auto &u : list("servers")) { if (u.startsWith("s3://")) { item(S3::Config::from(u).name, "uri:" + u, "server"); continue; } QUrl q(u); item((q.userName().isEmpty() ? "" : q.userName() + "@") + q.host(), "uri:" + u, "server"); } item(L("Connect …"), "add:server", "plus"); }
        else if (k == "sideDbs") { for (auto &c : Db::load()) item(c.name, "db:" + c.name, "db"); item(L("Add …"), "add:db", "plus"); }
        else if (k == "sideGit") { for (auto &r : m_repos) item(r.section('/', -1), r, "git"); item(L("Add …"), "add:repo", "plus"); }
        else if (k == "sideTags") for (auto &d : Tags::defs) item(L(d.name), "tag:" + QString::fromUtf8(d.name), {});
    };
    for (auto &k : sections()) {
        if (!cfgB(k.toLatin1())) continue;
        auto *h = new QListWidgetItem(sectionName(k), m_side); h->setData(HeadRole, true); h->setData(IconRole, k); h->setFlags(Qt::NoItemFlags);
        n = 0; fill(k);
        if (!n) delete h; // leere Bereiche nicht zeigen
    }
}
void MainWindow::sideOpen(QListWidgetItem *i) {
    if (!i) return;
    QString l = i->data(Loc).toString();
    if (l == "add:server") addServer();
    else if (l == "add:db") addDb();
    else if (l == "add:repo") addRepo();
    else if (l.startsWith("uri:")) openLocation(l.mid(4));
    else if (l.startsWith("dev:")) Remote::self()->mountDevice(l.mid(4).toInt(), [this](QString p, QString e) { if (e.isEmpty() && !p.isEmpty()) m_active->go(p); else error(L("Could not open the drive"), e); });
    else if (!l.isEmpty()) { m_active->go(l); if (i->data(IconRole).toString() == "git" && cfgB("gitAuto")) showPanel(1); }
    else return;
    m_active->focusView();
}
void MainWindow::sideMenu(QPoint p) {
    auto *i = m_side->itemAt(p);
    QMenu m;
    auto showMenu = [&] { auto *s = m.addMenu(L("Show")); for (auto &k : sections()) { auto *a = s->addAction(sectionName(k), [k](bool on) { Settings::self()->set(k, on); }); a->setCheckable(true); a->setChecked(cfgB(k.toLatin1())); }
        if (int n = list("sideHidden").size()) { s->addSeparator(); s->addAction(L("Hidden entries: %1").arg(n), [this] { QSettings().remove("sideHidden"); rebuildSidebar(); }); } };
    if (!i || i->data(HeadRole).toBool()) {
        if (i) {
            QString k = i->data(IconRole).toString(); QStringList vis; for (auto &x : sections()) if (cfgB(x.toLatin1())) vis << x;
            auto move = [this, k, vis](int d) { auto o = sections(); int to = o.indexOf(vis.value(vis.indexOf(k) + d)); o.move(o.indexOf(k), to); saveList("sideOrder", o); rebuildSidebar(); };
            m.addAction(L("Move up"), [move] { move(-1); })->setEnabled(vis.indexOf(k) > 0); m.addAction(L("Move down"), [move] { move(1); })->setEnabled(vis.indexOf(k) < vis.size() - 1);
            m.addAction(L("Hide “%1”").arg(sectionName(k)), [k] { Settings::self()->set(k, false); }); m.addSeparator();
        }
        showMenu(); m.exec(m_side->viewport()->mapToGlobal(p)); return;
    }
    QString l = i->data(Loc).toString(), name = i->text();
    if (l.startsWith("uri:s3://")) {
        const QString uri = l.mid(4); const S3::Config c = S3::Config::from(uri);
        m.addAction(L("Disconnect"), [this, c] { leave(c.mountPoint()); S3::disconnect(this, c, [this](QString e) { if (!e.isEmpty()) error(L("Could not disconnect"), e); }); })->setEnabled(S3::mounted(c.mountPoint()));
        m.addAction(L("Edit …"), [this, uri] { addServer(uri); });
        m.addAction(L("Remove from list"), [this, uri, c] { leave(c.mountPoint()); S3::disconnect(this, c, [=, this](QString e) { if (!e.isEmpty()) { error(L("Could not disconnect"), e); return; } auto s = list("servers"); s.removeAll(uri); saveList("servers", s); Db::forget(c.secret()); rebuildSidebar(); }); });
    } else if (l.startsWith("uri:")) {
        m.addAction(L("Disconnect"), [this, l] { QUrl u(l.mid(4)); for (auto &d : Remote::self()->devices()) if (isRemotePath(d.path) && d.path.contains("host=" + u.host())) { for (auto *q : {m_a, m_b}) if (q->loc().startsWith(d.path.section('/', 0, 5))) q->go(QDir::homePath()); Remote::self()->unmount(d.path, [this](QString e) { if (!e.isEmpty()) error(L("Could not disconnect"), e); }); return; } });
        m.addAction(L("Remove from list"), [this, l] { auto s = list("servers"); s.removeAll(l.mid(4)); saveList("servers", s); rebuildSidebar(); });
    } else if (l.startsWith("db:")) {
        const DbConfig c = Db::find(l);
        m.addAction(L("Edit …"), [this, c] { addDb(c); });
        auto *am = m.addMenu(L("AI agents"));
        for (int lv = 0; lv < 3; ++lv) {
            auto *a = am->addAction(lv == 0 ? L("No access") : lv == 1 ? L("May read") : L("May read and change"), [this, l, lv] {
                auto all = Db::load(); for (auto &x : all) if ("db:" + x.name == l) { x.agent = lv > 0; x.agentWrite = lv > 1; } Db::save(all);
                if (lv && !(cfgB("agent") && cfgB("agentDb"))) showSettings("AI agents");
            }); a->setCheckable(true); a->setChecked(lv == (c.agent ? c.agentWrite ? 2 : 1 : 0));
        }
        m.addAction(L("Remove from list"), [this, c] { auto all = Db::load(); all.removeIf([&](auto &x) { return x.name == c.name; }); Db::save(all); Db::forget(c); rebuildSidebar(); });
    }
    else if (l == trashDir()) m.addAction(L("Empty trash …"), [this] {
        if (!ask(this, L("Empty the trash?"), L("All items in the trash are deleted permanently."), L("Empty trash"), true)) return;
        Ops::self()->start(L("Empty trash"), [](Job &j) { if (QProcess::execute("gio", {"trash", "--empty"}) != 0) j.fail(L("Trash"), L("Emptying failed")); });
    });
    else if (l.startsWith('/')) {
        m.addAction(L("Open on the other side"), [this, l] { setSplit(true); other()->go(l); });
        if (i->data(IconRole).toString() == "git" && m_ownRepos.contains(l)) m.addAction(L("Remove from list"), [this, l] { auto s = list("repos"); s.removeAll(l); saveList("repos", s); m_ownRepos.removeAll(l); m_repos.removeAll(l); rebuildSidebar(); scanRepos(); });
        if (favorites().contains(l)) m.addAction(L("Remove from favorites"), [this, l] { auto f = favorites(); f.removeAll(l); saveList("favorites", f); rebuildSidebar(); });
        for (auto &d : Remote::self()->devices()) if (d.path == l) m.addAction(L("Eject"), [this, l] { Remote::self()->unmount(l, [this](QString e) { if (!e.isEmpty()) error(L("Could not eject"), e); }); });
    }
    m.addSeparator();
    if (!l.startsWith("add:")) m.addAction(L("Change name …"), [this, l, name] {
        bool ok; QString n = QInputDialog::getText(this, L("Name in the sidebar"), L("Only changes the label. Leave empty for the original name."), QLineEdit::Normal, name, &ok).trimmed(); if (!ok) return;
        QSettings s; auto x = s.value("sideNames").toMap(); if (n.isEmpty()) x.remove(l); else x[l] = n; s.setValue("sideNames", x); rebuildSidebar(); refreshUi();
        for (int t = 0; t < 7; ++t) m_act["tag" + QString::number(t)]->setText(L("Tag “%1”").arg(Tags::label(QString::fromUtf8(Tags::defs[t].name))));
    });
    m.addAction(L("Hide “%1”").arg(name), [this, l] { auto h = list("sideHidden"); if (!h.contains(l)) h << l; saveList("sideHidden", h); rebuildSidebar(); });
    showMenu();
    m.exec(m_side->viewport()->mapToGlobal(p));
}
void MainWindow::showMenu(QPoint g) {
    auto sel = m_active->selected();
    QString dir = m_active->dir();
    QMenu m;
    if (!sel.isEmpty()) {
        const Entry e = sel[0];
        QStringList paths = m_active->selectedPaths();
        if (sel.size() == 1) m.addAction(e.isDir ? L("Open") : isArchive(e.name) ? L("Extract") : L("Open"), [this, e] { if (e.isDir) m_active->go(e.path()); else openFile(e.path()); });
        if (!e.isDir && cfgB("cmWith")) { auto *ow = m.addMenu(L("Open with")); auto apps = Remote::appsFor(e.path()); for (auto &a : apps) ow->addAction(a.name, [a, paths] { Remote::openWith(a.id, paths); }); ow->setEnabled(!apps.isEmpty()); }
        if (sel.size() == 1 && e.isDir) {
            if (cfgB("cmOther")) m.addAction(L("Open on the other side"), [this, e] { setSplit(true); other()->go(e.path()); });
            if (cfgB("cmFav")) m.addAction(L("Add to favorites"), [this, e] { auto f = favorites(); if (!f.contains(e.path())) f << e.path(); saveList("favorites", f); rebuildSidebar(); });
        }
        if (!dir.isEmpty() && dir == trashDir()) m.addAction(L("Restore"), [paths] {
            Ops::self()->start(L("Restore"), [paths](Job &j) { for (auto &p : paths) { QString n = p.section('/', -1); if (QProcess::execute("gio", {"trash", "--restore", "trash:///" + QString::fromLatin1(QUrl::toPercentEncoding(n))}) != 0) j.fail(n, L("Could not be restored")); } });
        });
        if (m_active->loc().startsWith("tag:") || (!dir.isEmpty() && e.dir != dir)) m.addAction(L("Show in folder"), [this, e] { m_active->go(e.dir, e.name); });
        m.addSeparator();
        if (cfgB("cmClip")) for (auto a : {"copy", "cut"}) m.addAction(m_act[a]);
        if (cfgB("cmOther") && !m_b->isHidden() && !other()->dir().isEmpty()) for (auto a : {"toother", "moveother"}) m.addAction(m_act[a]);
        if (cfgB("cmPath")) m.addAction(m_act["copypath"]);
        if (cfgB("cmRename")) m.addAction(m_act["rename"]);
        m.addSeparator();
        if (!dir.isEmpty()) { if (cfgB("cmZip")) m.addAction(m_act["zip"]); if (std::any_of(sel.cbegin(), sel.cend(), [](auto &x) { return !x.isDir && isArchive(x.name); })) m.addAction(m_act["unzip"]); }
        QMenu *tm = nullptr;
        if (cfgB("cmTags")) for (int i = 0; i < 7; ++i) {
            if (!tm) tm = m.addMenu(L("Tags"));
            QPixmap pm(QSize(16, 16) * 2); pm.fill(Qt::transparent); pm.setDevicePixelRatio(2);
            { QPainter p(&pm); p.setRenderHint(QPainter::Antialiasing); p.setPen(Qt::NoPen); p.setBrush(QColor(Tags::defs[i].color)); p.drawEllipse(3, 3, 10, 10); }
            QString t = QString::fromUtf8(Tags::defs[i].name);
            auto *a = tm->addAction(QIcon(pm), Tags::label(t) + (e.tags.contains(t) ? "  ✓" : ""), [this, t] { toggleTag(t); }); a->setShortcut(QKeySequence("Ctrl+" + QString::number(i + 1)));
        }
        auto &git = m_active->git();
        if (cfgB("cmGit") && !git.root.isEmpty() && !dir.isEmpty()) {
            auto *gm = m.addMenu("Git");
            QString root = git.root;
            auto run = [this, root, paths](QStringList a) { Git::run(this, root, a + QStringList{"--"} + paths, [this](bool ok, QString o) { if (!ok) error(L("Git reported an error"), o); m_active->refreshGit(); }); };
            gm->addAction(L("Stage"), [run] { run({"add"}); });
            gm->addAction(L("Unstage"), [run] { run({"reset", "-q"}); });
            QStringList rel; bool any = false; for (auto &p : paths) { rel << QDir(root).relativeFilePath(QFileInfo(QFileInfo(p).path()).canonicalFilePath() + '/' + p.section('/', -1)); any |= git.status.contains(p.section('/', -1)); }
            auto on = [this, root, rel](void (GitPanel::*f)(const QStringList &)) { return [this, root, rel, f] { showPanel(1); auto *once = new QTimer(this); connect(once, &QTimer::timeout, this, [=, this, n = 0]() mutable { if (m_git->state().ok && m_git->state().root == root && !m_git->busy()) { once->deleteLater(); (m_git->*f)(rel); } else if (++n > 100) once->deleteLater(); }); once->start(50); }; };
            gm->addSeparator(); gm->addAction(L("Show changes"), on(&GitPanel::showFiles))->setEnabled(any); gm->addAction(L("Discard changes …"), on(&GitPanel::discard))->setEnabled(any);
            gm->addSeparator(); gm->addAction(m_act["git"]); gm->addAction(m_act["gitpull"]); gm->addAction(m_act["gitpush"]);
        }
        m.addSeparator();
        if (cfgB("cmTrash")) m.addAction(m_act["trash"]);
        if (cfgB("cmDelete")) m.addAction(m_act["delete"]);
    } else {
        if (!dir.isEmpty()) { m.addAction(m_act["mkdir"]); if (cfgB("cmClip")) m.addAction(m_act["paste"]); if (cfgB("cmTerm")) m.addAction(m_act["terminal"]); }
        if (cfgB("cmGit") && !m_active->git().root.isEmpty()) m.addAction(m_act["git"]);
        m.addSeparator();
        m.addAction(m_act["hidden"]); m.addAction(m_act["refresh"]);
    }
    m.exec(g);
}
void MainWindow::copyToClipboard(bool cut) {
    auto l = m_active->selectedPaths();
    if (l.isEmpty()) return;
    auto *m = new QMimeData;
    QList<QUrl> u;
    QByteArray g = cut ? "cut" : "copy";
    for (auto &p : l) { u << QUrl::fromLocalFile(p); g += '\n' + u.last().toEncoded(); }
    m->setUrls(u);
    m->setText(l.join('\n'));
    m->setData("x-special/gnome-copied-files", g);
    m->setData("application/x-kde-cutselection", cut ? "1" : "0");
    QApplication::clipboard()->setMimeData(m);
    for (auto *p : {m_a, m_b}) { p->view()->cut = cut ? QSet<QString>(l.begin(), l.end()) : QSet<QString>(); p->view()->viewport()->update(); }
}
void MainWindow::paste() {
    if (m_active->dir().isEmpty()) return;
    auto *m = QApplication::clipboard()->mimeData();
    if (!m) return;
    bool cut = m->data("application/x-kde-cutselection").startsWith('1');
    QList<QUrl> urls = m->urls();
    if (m->hasFormat("x-special/gnome-copied-files")) { auto l = m->data("x-special/gnome-copied-files").split('\n'); cut = l.takeFirst().trimmed() == "cut"; if (urls.isEmpty()) for (auto &x : l) urls << QUrl::fromEncoded(x.trimmed()); }
    QStringList p;
    for (auto &u : urls) if (u.isLocalFile()) { QString s = u.toLocalFile(); while (s.size() > 1 && s.endsWith('/')) s.chop(1); p << s; }
    if (p.isEmpty()) return;
    Ops::self()->transfer(p, m_active->dir(), cut);
    if (cut) { QApplication::clipboard()->clear(); for (auto *x : {m_a, m_b}) x->view()->cut.clear(); }
}
void MainWindow::toOther(bool move) {
    auto l = m_active->selectedPaths();
    if (l.isEmpty() || m_b->isHidden() || other()->dir().isEmpty()) return;
    Ops::self()->transfer(l, other()->dir(), move);
}
void MainWindow::newFolder() {
    QString d = m_active->dir();
    if (d.isEmpty()) return;
    bool ok;
    QString n = QInputDialog::getText(this, L("New folder"), L("Name"), QLineEdit::Normal, L("New folder"), &ok).trimmed();
    if (!ok || n.isEmpty()) return;
    if (n.contains('/')) { error(L("Invalid name"), L("A name cannot contain a slash.")); return; }
    Ops::self()->mkdir((d == "/" ? d : d + '/') + n);
}
void MainWindow::rename() {
    if (m_active->isDb() || !m_active->current()) return;
    m_active->view()->edit(m_active->view()->currentIndex().siblingAtColumn(0));
}
void MainWindow::trash() {
    auto l = m_active->selectedPaths();
    if (l.isEmpty()) return;
    if (m_active->dir() == trashDir() || isS3Path(l[0])) { removeForever(); return; }
    if (cfgB("confirmTrash") && !ask(this, L("Move to trash?"), l.size() == 1 ? L("Move “%1” to the trash?").arg(l[0].section('/', -1)) : L("Move %1 items to the trash?").arg(l.size()), L("Move to trash"), false, true)) return;
    Ops::self()->trash(l);
}
void MainWindow::removeForever() {
    auto l = m_active->selectedPaths();
    if (l.isEmpty()) return;
    if (ask(this, l.size() == 1 ? L("Delete “%1” permanently?").arg(l[0].section('/', -1)) : L("Delete %1 items permanently?").arg(l.size()), isS3Path(l[0]) ? L("S3 storage has no trash. The files are gone for good.") : L("This cannot be undone."), L("Delete"), true)) Ops::self()->remove(l);
}
void MainWindow::toggleTag(const QString &t) {
    auto s = m_active->selected();
    if (s.isEmpty()) return;
    bool on = !std::all_of(s.cbegin(), s.cend(), [&](auto &e) { return e.tags.contains(t); });
    for (auto &e : s) {
        QStringList l = e.tags;
        l.removeAll(t);
        if (on) l << t;
        QString err = Tags::write(e.path(), l);
        if (!err.isEmpty()) { error(L("Could not set the tag"), err); break; }
    }
    m_a->reload(); if (!m_b->isHidden()) m_b->reload();
}
void MainWindow::terminal() {
    QString d = m_active->dir();
    if (d.isEmpty()) return;
    QStringList c{cfgS("terminal"), qEnvironmentVariable("TERMINAL"), "xdg-terminal-exec", "ghostty", "kitty", "foot", "alacritty", "wezterm", "konsole", "gnome-terminal", "xterm"};
    for (auto &t : c) if (!t.isEmpty() && !QStandardPaths::findExecutable(t).isEmpty()) {
        QStringList args;
        if (t.endsWith("ghostty")) args << "--working-directory=" + d;
        if (QProcess::startDetached(t, args, d)) return;
    }
    error(L("No terminal found"), L("Enter your terminal app in the settings under General."));
}
static bool runForm(QDialog &d, QFormLayout *f) {
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Cancel); bb->addButton(L("Connect"), QDialogButtonBox::AcceptRole); f->addRow(bb);
    QObject::connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    d.setMinimumWidth(460);
    return d.exec() == QDialog::Accepted;
}
void MainWindow::addServer(const QString &old) {
    const S3::Config was = old.isEmpty() ? S3::Config{} : S3::Config::from(old);
    QDialog d(this); d.setObjectName("server"); d.setWindowTitle(old.isEmpty() ? L("Connect to server") : L("Edit storage"));
    auto *f = new QFormLayout(&d); f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *type = new Dropdown; type->setObjectName("kind"); type->addItem("SSH / SFTP", "sftp"); type->addItem(L("FTP (not encrypted)"), "ftp"); type->addItem(L("FTP with TLS"), "ftps"); type->addItem(L("Windows share (SMB)"), "smb"); type->addItem(L("S3 / Object Storage"), "s3");
    auto *host = new QLineEdit, *user = new QLineEdit, *path = new QLineEdit; auto *port = new QSpinBox;
    port->setRange(0, 65535); port->setButtonSymbols(QAbstractSpinBox::NoButtons); port->setSpecialValueText(L("Default")); host->setPlaceholderText(L("example.org or a name from ~/.ssh/config")); path->setPlaceholderText(L("optional, e.g. /var/www"));
    f->addRow(L("Kind"), type); f->addRow(L("Server"), host); f->addRow(L("Port"), port); f->addRow(L("User"), user); f->addRow(L("Folder"), path);
    // S3
    auto *prov = new Dropdown; prov->setObjectName("provider"); for (auto &[t, k] : {std::pair{"Hetzner", "hetzner"}, {"Amazon AWS", "aws"}, {"Cloudflare R2", "r2"}, {"Backblaze B2", "b2"}}) prov->addItem(t, k); prov->addItem(L("Other"), "other");
    auto *place = new Dropdown; place->setObjectName("place"); place->addItem("Falkenstein (fsn1)", "fsn1"); place->addItem(L("Nuremberg") + " (nbg1)", "nbg1"); place->addItem("Helsinki (hel1)", "hel1");
    auto edit = [](const char *n, const QString &text, const QString &hint = {}) { auto *e = new QLineEdit(text); e->setObjectName(n); e->setPlaceholderText(hint); return e; };
    auto *end = edit("endpoint", was.endpoint), *region = edit("region", was.region), *key = edit("key", was.key), *secret = edit("secret", {}, old.isEmpty() ? QString() : L("Leave empty to keep it")), *bucket = edit("bucket", was.bucket, L("empty: show all buckets")), *name = edit("name", was.name); secret->setEchoMode(QLineEdit::Password);
    auto *save = new QCheckBox(L("Save the secret key in the system keyring")); save->setObjectName("save"); save->setChecked(was.save);
    auto *info = new QLabel; info->setObjectName("dim"); info->setWordWrap(true); info->setTextFormat(Qt::PlainText); info->setMinimumHeight(QFontMetrics(font()).height() * 2); info->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    f->addRow(L("Provider"), prov); f->addRow(L("Location"), place); f->addRow(L("Server"), end); f->addRow(L("Region"), region); f->addRow(L("Access key"), key); f->addRow(L("Secret key"), secret); f->addRow("Bucket", bucket); f->addRow(L("Display name"), name); f->addRow(save); f->addRow(info);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Cancel); auto *ok = bb->addButton(L("Connect"), QDialogButtonBox::AcceptRole); f->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept); connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject); d.setMinimumWidth(500);
    if (!old.isEmpty()) { type->setCurrentIndex(type->findData("s3")); f->setRowVisible(type, false); prov->setCurrentIndex(qMax(0, prov->findData(was.provider))); place->setCurrentIndex(qMax(0, place->findData(was.region))); }
    QStringList taken; for (auto &u : list("servers")) if (u.startsWith("s3:") && u != old) taken << S3::Config::from(u).name.toLower();
    auto read = [&] {
        S3::Config c; c.provider = prov->currentData().toString(); c.key = key->text().trimmed(); c.bucket = bucket->text().trimmed(); c.save = save->isChecked(); c.region = region->text().trimmed(); c.endpoint = end->text().trimmed();
        if (c.provider == "hetzner") { c.region = place->currentData().toString(); c.endpoint = c.region + ".your-objectstorage.com"; } else if (c.provider == "aws") { if (c.region.isEmpty()) c.region = "eu-central-1"; c.endpoint = "s3." + c.region + ".amazonaws.com"; } else if (c.provider == "r2") c.region = "auto";
        if (!c.endpoint.isEmpty() && !c.endpoint.contains("://")) c.endpoint.prepend("https://"); while (c.endpoint.endsWith('/')) c.endpoint.chop(1);
        if (c.provider == "b2" && c.region.isEmpty()) c.region = c.endpoint.section("s3.", 1).section('.', 0, 0);
        const QString base = S3::cleanName(name->text()).isEmpty() ? (c.bucket.isEmpty() ? prov->currentText() : S3::cleanName(c.bucket)) : S3::cleanName(name->text()); c.name = base; for (int n = 2; taken.contains(c.name.toLower()); ++n) c.name = base + ' ' + QString::number(n);
        return c; };
    auto check = [&] {
        const bool s3 = type->currentData() == "s3"; const QString p = prov->currentData().toString(); for (QWidget *w : std::initializer_list<QWidget *>{host, port, user, path}) f->setRowVisible(w, !s3);
        for (QWidget *w : std::initializer_list<QWidget *>{prov, key, secret, bucket, name, save, info}) f->setRowVisible(w, s3);
        f->setRowVisible(place, s3 && p == "hetzner"); f->setRowVisible(end, s3 && p != "hetzner" && p != "aws"); f->setRowVisible(region, s3 && (p == "aws" || p == "other"));
        end->setPlaceholderText(p == "r2" ? "….r2.cloudflarestorage.com" : p == "b2" ? "s3.eu-central-003.backblazeb2.com" : "s3.example.org"); region->setPlaceholderText(p == "aws" ? "eu-central-1" : L("optional"));
        const S3::Config c = read(); const QUrl u(c.endpoint); const bool there = u.isValid() && !u.host().isEmpty() && u.userInfo().isEmpty() && (u.scheme() == "https" || u.scheme() == "http");
        info->setText(S3::program().isEmpty() ? L("This needs the program “rclone”. Install it, then try again:") + ' ' + S3::installHint() : u.scheme() == "http" ? L("Without https, others in the network can read your files.") : p == "hetzner" ? L("You create both keys in the Hetzner Console under Security, S3 credentials.") : L("S3 has no trash: what you delete there is gone."));
        ok->setEnabled(!s3 ? !host->text().trimmed().isEmpty() : !S3::program().isEmpty() && there && !c.key.isEmpty() && !c.bucket.contains('/') && (!old.isEmpty() || !secret->text().trimmed().isEmpty())); ok->setDefault(true); };
    for (auto *e : {host, end, region, key, secret, bucket, name}) connect(e, &QLineEdit::textChanged, &d, check); for (auto *c : {type, prov, place}) connect(c, &QComboBox::currentIndexChanged, &d, [&] { check(); d.adjustSize(); }); check();
    (old.isEmpty() ? host : key)->setFocus();
    if (d.exec() != QDialog::Accepted) return;
    if (type->currentData() == "s3") {
        S3::Config c = read(); QString pw = secret->text().trimmed(); if (pw.isEmpty()) pw = Db::password(was.secret());
        if (old.isEmpty()) { openS3(c.uri(), pw); return; }
        leave(was.mountPoint()); S3::disconnect(this, was, [=, this](QString e) { if (!e.isEmpty()) { error(L("Could not disconnect"), e); return; }
            auto l = list("servers"); const int i = l.indexOf(old); if (i >= 0) l[i] = c.uri(); saveList("servers", l); if (was.key != c.key || was.endpoint != c.endpoint || !c.save) Db::forget(was.secret()); rebuildSidebar(); openS3(c.uri(), pw); });
        return;
    }
    QUrl u; u.setScheme(type->currentData().toString()); u.setHost(host->text().trimmed()); u.setUserName(user->text().trimmed());
    if (port->value()) u.setPort(port->value());
    QString p = path->text().trimmed(); if (!p.isEmpty()) u.setPath(p.startsWith('/') ? p : '/' + p);
    if (!u.isValid() || u.host().isEmpty()) { error(L("Invalid address"), host->text()); return; }
    openLocation(u.toString(QUrl::FullyEncoded));
}
void MainWindow::leave(const QString &root) { for (auto *q : {m_a, m_b}) if (q->loc() == root || q->loc().startsWith(root + '/')) q->go(QDir::homePath()); }
void MainWindow::openS3(const QString &uri, const QString &secret) {
    const S3::Config c = S3::Config::from(uri); if (c.name.isEmpty()) return;
    m_title->setText(L("Connecting …")); QPointer<Pane> p = m_active;
    S3::connect(this, c, secret, [this, uri, c, p](S3::Trouble t, QString err) {
        refreshUi();
        if (t == S3::Secret) {
            bool ok; const QString pw = QInputDialog::getText(this, c.name, (err.isEmpty() ? QString() : err + "\n\n") + L("Secret key for “%1”:").arg(c.key), QLineEdit::Password, {}, &ok).trimmed();
            if (ok && !pw.isEmpty()) openS3(uri, pw); return;
        }
        if (t != S3::None) { error(L("Could not connect"), err); return; }
        if (!err.isEmpty()) error(L("Password not saved"), err);
        auto l = list("servers"); if (!l.contains(uri)) saveList("servers", l << uri);
        rebuildSidebar(); if (p) p->go(c.mountPoint());
    });
}
// In die Liste aufnehmen und auf Wunsch gleich oeffnen
void MainWindow::takeRepo(const QString &root, bool open) {
    auto l = list("repos"); if (!l.contains(root)) saveList("repos", l << root);
    if (auto h = list("sideHidden"); h.removeAll(root)) saveList("sideHidden", h);
    if (!m_repos.contains(root)) m_repos << root;
    rebuildSidebar(); scanRepos();
    if (open) { m_active->go(root); if (cfgB("gitAuto")) showPanel(1); m_active->focusView(); }
}
static bool ghName(const QString &n) { static const QRegularExpression re("^([A-Za-z0-9][A-Za-z0-9-]*/)?[A-Za-z0-9._-]{1,100}$"); return re.match(n).hasMatch() && !n.endsWith("/.") && n != "." && n != ".."; }
static QString ghNameFrom(QString n) { static const QRegularExpression no("[^A-Za-z0-9._-]+"); return n.replace(no, "-"); }
static Dropdown *whoSees() { auto *w = new Dropdown; w->setObjectName("who"); w->addItem(L("Private"), false); w->addItem(L("Public"), true); return w; }
void MainWindow::publish(const QString &root, const Git::GhRepo &r) {
    auto j = Ops::self()->start(L("Publishing “%1” on GitHub").arg(r.name), [root, r](Job &j) { const QString e = Git::ghCreate(root, r, [&j](int p) { j.percent = p; return !j.cancel; }); if (!e.isEmpty()) j.fail(r.name, e); });
    auto *once = new QObject(this); connect(Ops::self(), &Ops::finished, once, [=, this](JobPtr x) { if (x == j) { once->deleteLater(); m_git->refresh(); } });
}
void MainWindow::publishRepo() {
    const RepoState s = m_git->state(); if (!s.ok) return;
    QDialog d(this); d.setObjectName("publish"); d.setWindowTitle(L("Publish to GitHub")); d.setMinimumWidth(500);
    auto *f = new QFormLayout(&d); f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *name = new QLineEdit(ghNameFrom(s.root.section('/', -1))), *about = new QLineEdit; name->setObjectName("name"); about->setObjectName("about"); about->setPlaceholderText(L("optional")); auto *who = whoSees();
    auto *info = new QLabel; info->setObjectName("dim"); info->setWordWrap(true); info->setTextFormat(Qt::PlainText); info->setMinimumHeight(QFontMetrics(font()).height() * 3); info->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    f->addRow(L("Name"), name); f->addRow(L("Description"), about); f->addRow(L("Visible to"), who); f->addRow(info);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Cancel); auto *ok = bb->addButton(L("Publish"), QDialogButtonBox::AcceptRole); f->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept); connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    bool ready = false; QString why;
    auto check = [&] {
        QStringList say; const bool good = ghName(name->text().trimmed());
        if (!why.isEmpty()) say << why; else if (!good) say << L("Use only letters, digits, dots, hyphens and underscores for the name.");
        else { say << (who->currentData().toBool() ? L("Everyone can see it, including all earlier commits.") : L("Only you and people you invite can see it."));
            if (s.log.isEmpty()) say << L("There are no commits yet, so it starts out empty."); else if (!s.files.isEmpty()) say << L("Changes without a commit stay on this computer."); }
        info->setText(say.join(' ')); ok->setEnabled(ready && good);
    };
    connect(name, &QLineEdit::textChanged, &d, check); connect(who, &QComboBox::currentIndexChanged, &d, check); check();
    Git::ghReady(&d, [&](QString e) { why = e; ready = e.isEmpty(); check(); });
    name->setFocus(); name->selectAll();
    if (d.exec() == QDialog::Accepted) publish(s.root, {name->text().trimmed(), about->text().trimmed(), who->currentData().toBool()});
}
void MainWindow::initRepo(const QString &dir, const QString &link, const Git::GhRepo *hub) {
    if (!QDir().mkpath(dir)) { error(L("Could not create the folder"), dir); return; }
    QStringList a{"init", "-q"}; bool set = false; Git::read(dir, {"config", "--get", "init.defaultBranch"}, &set); if (!set) a << "--initial-branch=main";
    const bool up = hub; const Git::GhRepo h = hub ? *hub : Git::GhRepo{};
    Git::run(this, dir, a, [this, dir, link, up, h](bool ok, QString o) {
        if (!ok) { error(L("Git reported an error"), o); return; }
        if (link.isEmpty()) { takeRepo(dir, true); if (up) publish(dir, h); return; }
        Git::run(this, dir, {"remote", "add", "--", "origin", link}, [this, dir](bool ok, QString o) { if (!ok) error(L("Git reported an error"), o); takeRepo(dir, true); });
    });
}
void MainWindow::addRepo() {
    QDialog d(this); d.setObjectName("addRepo"); d.setWindowTitle(L("Add repository")); d.setMinimumWidth(500);
    auto *f = new QFormLayout(&d); f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *kind = new Dropdown; kind->addItem(L("Clone from a link"), "clone"); kind->addItem(L("From my GitHub account"), "mine"); kind->addItem(L("Create a new one"), "new"); kind->addItem(L("Folder on this computer"), "have");
    auto *link = new QLineEdit, *dir = new QLineEdit, *name = new QLineEdit; link->setObjectName("link"); dir->setObjectName("dir"); name->setObjectName("name"); link->setClearButtonEnabled(true);
    auto *fw = new QWidget; auto *fl = new QHBoxLayout(fw); fl->setContentsMargins(0, 0, 0, 0); auto *pick = new QPushButton(L("Choose …")); pick->setAutoDefault(false); fl->addWidget(dir, 1); fl->addWidget(pick);
    auto *info = new QLabel; info->setObjectName("dim"); info->setWordWrap(true); info->setTextFormat(Qt::PlainText); info->setMinimumHeight(QFontMetrics(font()).height() * 2); info->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    auto *hub = new QCheckBox(L("Also create it on GitHub")); hub->setObjectName("hub"); auto *who = whoSees(); QString why; bool ready = false;
    auto *mine = new QWidget; auto *find = new QLineEdit; auto *box = new QListWidget; { auto *v = new QVBoxLayout(mine); v->setContentsMargins(0, 0, 0, 0); v->addWidget(find); v->addWidget(box); }
    find->setObjectName("find"); find->setPlaceholderText(L("Search")); find->setClearButtonEnabled(true); box->setObjectName("plain"); box->setFixedHeight(210); box->setFrameShape(QFrame::NoFrame); box->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); box->setTextElideMode(Qt::ElideRight); QString note; bool asked = false;
    auto *linkText = new QLabel, *dirText = new QLabel; f->addRow(L("Kind"), kind); f->addRow(mine); f->addRow(linkText, link); f->addRow(dirText, fw); f->addRow(L("Name"), name); f->addRow({}, hub); f->addRow(L("Visible to"), who); f->addRow(info);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Cancel); auto *ok = bb->addButton(L("Clone"), QDialogButtonBox::AcceptRole); f->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept); connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    const QString here = m_active->dir(), local = here.isEmpty() || isRemotePath(here) ? QDir::homePath() : here; QString base = QSettings().value("repoDir").toString();
    if (!QFileInfo(base).isDir()) base = m_repos.isEmpty() ? QDir::homePath() : m_repos.first().section('/', 0, -2);
    auto path = [](QString p) { p = p.trimmed(); if (p == "~" || p.startsWith("~/")) p = QDir::homePath() + p.mid(1); return p.startsWith('/') ? QDir::cleanPath(p) : QString(); };
    auto mode = [&] { return kind->currentData().toString(); }; auto target = [&] { return path(dir->text() + '/' + name->text().trimmed()); };
    auto check = [&] {
        const QString m = mode(), l = Git::link(link->text()), n = name->text().trimmed(), to = target(); QString say; bool good = false; const bool gh = m == "new" && hub->isChecked();
        const bool badName = n.isEmpty() || n.contains('/') || n == "." || n == "..", there = !badName && QFileInfo::exists(to), full = there && !QDir(to).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        if (m == "have") { const QString p = path(dir->text()); good = !p.isEmpty() && QFileInfo(p).isDir(); if (!good) say = L("This folder does not exist."); else if (Git::findRoot(p).isEmpty()) say = L("This folder is not a repository yet. Snuffle makes it one, your files stay as they are."); else say = L("Only adds it to the sidebar."); }
        else if (m == "mine" && !why.isEmpty()) say = why;
        else if (m == "mine" && !note.isEmpty()) say = note;
        else if (path(dir->text()).isEmpty()) say = L("Choose the folder to save it in.");
        else if (m == "mine" && !box->currentItem()) say = L("Choose a repository.");
        else if (m == "clone" && l.isEmpty()) say = link->text().trimmed().isEmpty() ? L("Paste the link from GitHub, GitLab, Codeberg or your own server.") : L("This does not look like a link to a repository.");
        else if (gh && !why.isEmpty()) say = why;
        else if (gh && !n.isEmpty() && (!ghName(n) || n.contains('/'))) say = L("Use only letters, digits, dots, hyphens and underscores for the name.");
        else if (gh && QFileInfo::exists(to + "/.git")) say = L("This is a repository already. Add it as a folder, then publish it in the Git panel.");
        else if (m == "new" && !gh && !link->text().trimmed().isEmpty() && l.isEmpty()) say = L("This does not look like a link to a repository.");
        else if (badName) say = L("Give it a name.");
        else if (there && !QFileInfo(to).isDir()) say = L("A file with this name already exists there.");
        else if ((m == "clone" || m == "mine") && full) say = L("“%1” already exists there and is not empty. Choose another name.").arg(n);
        else { good = true; say = m == "new" && full ? L("This folder already exists. Snuffle makes it a repository, your files stay as they are.") : L("Goes into %1").arg(to); }
        if (good && gh && who->currentData().toBool()) say += "\n" + L("Everyone can see it.");
        info->setText(say); ok->setEnabled(good && (!gh || ready));
    };
    auto load = [&] {
        if (asked || !ready || mode() != "mine") return;
        asked = true; note = L("Loading your repositories …");
        Git::ghList(&d, [&](QList<Git::GhItem> l, QString e) {
            note = !e.isEmpty() ? L("GitHub did not answer: %1").arg(e) : l.isEmpty() ? L("Your account has no repositories yet.") : QString();
            for (auto &r : l) { auto *i = new QListWidgetItem(Theme::icon("git", Theme::get().dim), r.name + (r.hidden ? "  ·  " + L("Private") : QString()), box); i->setData(Qt::UserRole, r.link); i->setData(Qt::UserRole + 1, r.name + ' ' + r.about); i->setToolTip(r.about); }
            box->setCurrentRow(0); check();
        });
    };
    QString last; auto sync = [&] {
        const QString m = mode(); if (!last.isEmpty() && last != "have") base = dir->text(); last = m; f->setRowVisible(mine, m == "mine"); f->setRowVisible(link, m == "clone" || (m == "new" && !hub->isChecked())); f->setRowVisible(name, m != "have"); f->setRowVisible(hub, m == "new"); f->setRowVisible(who, m == "new" && hub->isChecked()); linkText->setText(m == "new" ? L("Link (optional)") : L("Link")); link->setPlaceholderText(m == "new" ? L("empty repository to push to") : "https://github.com/…");
        dirText->setText(m == "have" ? L("Folder") : L("Save in")); ok->setText(m == "clone" || m == "mine" ? L("Clone") : m == "new" ? L("Create") : L("Add")); dir->setText(m == "have" ? local : base); load(); check(); d.adjustSize(); (m == "mine" ? find : m == "clone" ? link : m == "new" ? name : dir)->setFocus();
    };
    connect(hub, &QCheckBox::toggled, &d, sync); connect(who, &QComboBox::currentIndexChanged, &d, check); Git::ghReady(&d, [&](QString e) { why = e; ready = e.isEmpty(); load(); check(); });
    connect(box, &QListWidget::currentItemChanged, &d, [&](QListWidgetItem *i) { if (i && (!name->isModified() || name->text().isEmpty())) name->setText(Git::nameOf(i->data(Qt::UserRole).toString())); check(); });
    connect(box, &QListWidget::itemDoubleClicked, &d, [&] { if (ok->isEnabled()) d.accept(); });
    connect(find, &QLineEdit::textChanged, &d, [&](const QString &t) { QListWidgetItem *first = nullptr; for (int i = 0; i < box->count(); ++i) { auto *x = box->item(i); x->setHidden(!x->data(Qt::UserRole + 1).toString().contains(t.trimmed(), Qt::CaseInsensitive)); if (!first && !x->isHidden()) first = x; } box->setCurrentItem(first); check(); });
    connect(kind, &QComboBox::currentIndexChanged, &d, sync); connect(dir, &QLineEdit::textChanged, &d, check); connect(name, &QLineEdit::textChanged, &d, check);
    connect(link, &QLineEdit::textChanged, &d, [&](const QString &t) { if (!name->isModified() || name->text().isEmpty()) name->setText(Git::nameOf(Git::link(t))); check(); });
    connect(pick, &QPushButton::clicked, &d, [&] { const QString p = Chooser::folder(&d, mode() == "have" ? L("Choose repository") : L("Save in"), path(dir->text())); if (!p.isEmpty()) dir->setText(p); });
    // Ein eben kopierter Link steht gleich im Feld
    if (const QString c = QApplication::clipboard()->text().trimmed(); c.size() < 300 && (c.endsWith(".git") || c.startsWith("https://github.com/") || c.startsWith("https://codeberg.org/")) && !Git::link(c).isEmpty()) link->setText(c);
    sync(); link->selectAll();
    if (d.exec() != QDialog::Accepted) return;
    const QString m = mode(), l = m == "mine" ? box->currentItem()->data(Qt::UserRole).toString() : Git::link(link->text());
    if (m == "have") { const QString p = path(dir->text()), root = Git::findRoot(p); if (root.isEmpty()) initRepo(p, {}); else takeRepo(root, true); return; }
    const QString to = target(); QSettings().setValue("repoDir", path(dir->text()));
    if (m == "new") { if (QFileInfo::exists(to + "/.git")) takeRepo(to, true); else if (hub->isChecked()) { const Git::GhRepo r{name->text().trimmed(), {}, who->currentData().toBool()}; initRepo(to, {}, &r); } else initRepo(to, l); return; }
    if (!QDir().mkpath(path(dir->text()))) { error(L("Could not create the folder"), path(dir->text())); return; }
    const QPointer<Pane> pane = m_active; const QString was = pane->loc();
    auto j = Ops::self()->start(L("Cloning “%1”").arg(name->text().trimmed()), [l, to](Job &j) { const QString e = Git::clone(l, to, [&j](int p) { j.percent = p; return !j.cancel; }); if (!e.isEmpty()) j.fail(to.section('/', -1), e); });
    auto *once = new QObject(this);
    connect(Ops::self(), &Ops::finished, once, [=, this](JobPtr x) { if (x != j) return; once->deleteLater(); if (x->errors.isEmpty() && !x->cancel) takeRepo(to, pane && pane == m_active && pane->loc() == was); }); // wer inzwischen woanders ist, bleibt dort
}
void MainWindow::addDb() { addDb(DbConfig{}); }
void MainWindow::addDb(const DbConfig &old) {
    QDialog d(this); d.setWindowTitle(old.name.isEmpty() ? L("Add database") : old.name);
    auto *f = new QFormLayout(&d); f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *link = new QLineEdit; link->setPlaceholderText("postgresql://…"); link->setClearButtonEnabled(true);
    auto *info = new QLabel(L("Paste a link from Neon, Supabase, Railway, PlanetScale or another provider and the fields fill themselves in.")); info->setObjectName("dim"); info->setWordWrap(true); info->setTextFormat(Qt::PlainText); info->setMinimumHeight(QFontMetrics(font()).height() * 2);
    auto *kind = new Dropdown; kind->addItem("PostgreSQL", "postgres"); kind->addItem("MySQL / MariaDB", "mysql"); kind->addItem(L("SQLite file"), "sqlite");
    auto *name = new QLineEdit(old.name), *host = new QLineEdit(old.name.isEmpty() ? "localhost" : old.host), *port = new QLineEdit(old.name.isEmpty() ? "5432" : old.port), *db = new QLineEdit(old.db), *user = new QLineEdit(old.user), *pw = new QLineEdit, *file = new QLineEdit(old.kind == "sqlite" ? old.db : "");
    pw->setEchoMode(QLineEdit::Password); pw->setPlaceholderText(old.name.isEmpty() ? L("is asked for if needed") : L("unchanged")); name->setPlaceholderText(L("anything you like"));
    auto *ssl = new Dropdown; ssl->addItem(L("Automatic"), "auto"); ssl->addItem(L("Required"), "require"); ssl->addItem(L("Required, check certificate"), "verify"); ssl->addItem(L("Off"), "off"); ssl->setCurrentIndex(ssl->findData(old.ssl));
    auto *keep = new QCheckBox(L("Save password in the system keyring")); keep->setChecked(old.name.isEmpty() || old.save);
    auto *fw = new QWidget; auto *fl = new QHBoxLayout(fw); fl->setContentsMargins(0, 0, 0, 0); auto *pick = new QPushButton(L("Choose …")); pick->setAutoDefault(false); fl->addWidget(file, 1); fl->addWidget(pick);
    f->addRow(L("Connection link"), link); f->addRow(info); f->addRow(L("Kind"), kind); f->addRow(L("Display name"), name); f->addRow(L("File"), fw); f->addRow(L("Server"), host); f->addRow(L("Port"), port); f->addRow(L("Database"), db); f->addRow(L("User"), user); f->addRow(L("Password"), pw); f->addRow(L("Encryption"), ssl); f->addRow(keep);
    QString extra = old.extra;
    auto sync = [&] { bool lite = kind->currentData() == "sqlite"; f->setRowVisible(fw, lite); for (QWidget *w : std::initializer_list<QWidget *>{host, port, db, user, pw, ssl, keep}) f->setRowVisible(w, !lite); d.adjustSize(); };
    connect(kind, &QComboBox::currentIndexChanged, &d, [&] { if (port->text() == "5432" || port->text() == "3306" || port->text().isEmpty()) port->setText(kind->currentData() == "mysql" ? "3306" : "5432"); sync(); });
    connect(pick, &QPushButton::clicked, &d, [&] { QString p = Chooser::file(&d, L("SQLite file"), m_active->dir()); if (!p.isEmpty()) file->setText(p); });
    connect(link, &QLineEdit::textChanged, &d, [&](const QString &t) {
        if (t.trimmed().isEmpty()) return;
        DbConfig c; QString p, e = Db::parse(t, &c, &p);
        if (!e.isEmpty()) { info->setText(e); return; }
        QSignalBlocker b(kind); kind->setCurrentIndex(kind->findData(c.kind)); if (name->text().isEmpty() || !name->isModified()) name->setText(c.name.isEmpty() ? c.db.section('/', -1) : c.name);
        host->setText(c.host); port->setText(c.port); (c.kind == "sqlite" ? file : db)->setText(c.db); user->setText(c.user); pw->setText(p); ssl->setCurrentIndex(ssl->findData(c.ssl)); extra = c.extra; sync();
        QString who = Db::provider(c.host); info->setText((who.isEmpty() ? L("Link recognized.") : L("%1 recognized.").arg(who)) + (p.isEmpty() && c.kind != "sqlite" ? " " + L("The link contains no password, please enter it below.") : QString()));
    });
    kind->setCurrentIndex(kind->findData(old.kind)); if (!old.name.isEmpty()) port->setText(old.port);
    sync(); link->setFocus();
    if (!runForm(d, f)) return;
    DbConfig c = old; c.kind = kind->currentData().toString(); const bool lite = c.kind == "sqlite";
    c.name = name->text().trimmed(); c.host = lite ? QString() : host->text().trimmed(); c.port = lite ? QString() : port->text().trimmed(); c.db = (lite ? file : db)->text().trimmed(); c.user = lite ? QString() : user->text().trimmed(); c.ssl = ssl->currentData().toString(); c.extra = extra; c.save = !lite && keep->isChecked();
    if (c.name.isEmpty()) c.name = lite ? c.db.section('/', -1) : c.db + "@" + c.host;
    auto l = Db::load(); QString base = c.name; // Namen sind eindeutig; vorhandene Eintraege nie still ersetzen
    for (int n = 2; c.name != old.name && std::any_of(l.begin(), l.end(), [&](auto &x) { return x.name == c.name; }); ++n) c.name = base + " " + QString::number(n);
    if (!old.name.isEmpty() && (old.id() != c.id() || (old.save && !c.save))) Db::forget(old);
    bool done = false; for (auto &x : l) if (!old.name.isEmpty() && x.name == old.name) { x = c; done = true; }
    if (!done) l << c;
    Db::save(l); rebuildSidebar();
    m_active->openDb("db:" + c.name, pw->text());
}
void MainWindow::help() {
    QDialog d(this); d.setWindowTitle(L("Shortcuts"));
    auto *cols = new QHBoxLayout(&d); cols->setSpacing(44);
    QVBoxLayout *col = nullptr; QGridLayout *g = nullptr;
    auto column = [&] { if (col) col->addStretch(); col = new QVBoxLayout; col->setSpacing(6); cols->addLayout(col); };
    auto group = [&](const QString &t) { if (col->count()) col->addSpacing(14); auto *h = new QLabel(t); h->setObjectName("section"); col->addWidget(h); g = new QGridLayout; g->setHorizontalSpacing(22); g->setVerticalSpacing(5); g->setColumnStretch(0, 1); col->addLayout(g); };
    auto row = [&](const QString &name, const QStringList &keys) {
        auto *t = new QLabel(name); t->setTextFormat(Qt::PlainText); const int r = g->rowCount(); g->addWidget(t, r, 0);
        auto *w = new QWidget; auto *h = new QHBoxLayout(w); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(4);
        for (auto &k : keys) { auto *x = new QLabel(k); x->setObjectName("key"); x->setTextFormat(Qt::PlainText); x->setAlignment(Qt::AlignCenter); h->addWidget(x); }
        g->addWidget(w, r, 1, Qt::AlignRight);
    };
    auto acts = [&](const QStringList &ids) { for (auto &id : ids) if (auto k = m_act[id]->shortcut(); !k.isEmpty()) row(m_act[id]->text().remove(" …"), k.toString(QKeySequence::NativeText).split('+', Qt::SkipEmptyParts)); };
    const bool nav = cfgS("arrowKeys") == "navigate";
    column(); group(L("In the list"));
    row(cfgS("typing") == "filter" ? L("Filter the folder, Esc clears it") : L("Jump to the name"), {L("Typing")}); row(cfgS("enterKey") == "open" ? L("Open") : L("Rename"), {"Enter"});
    row(nav ? L("Enter / leave folders") : L("Unfold / fold folders"), {"→", "←"}); row(L("Parent folder"), {L("Backspace")}); row(L("Switch sides"), {"Tab"}); row(cfgS("spaceKey") == "panel" ? L("Show or hide preview") : L("Quick Look: pictures, video, PDF"), {L("Space")}); row(L("Edit in Quick Look"), {"E"});
    row(L("Select several"), {L("Shift"), "↑", "↓"}); row(L("Add or remove tags"), {L("Ctrl"), "1 … 7"});
    group(L("Go to")); acts({"back", "forward", "path", "search", "sidefocus"});
    column(); group(L("Files")); acts({"mkdir", "rename", "copy", "cut", "paste", "copypath", "selectall", "toother", "moveother", "zip", "unzip", "trash", "delete"});
    column(); group(L("View")); acts({"split", "quicklook", "preview", "sidebar", "hidden", "refresh"});
    group("Git"); acts({"git", "gitfetch", "gitpull", "gitpush"});
    group(L("More")); acts({"terminal", "server", "db", "settings", "help", "quit"}); col->addStretch();
    d.exec();
}
void MainWindow::error(const QString &t, const QString &x) { tell(this, t, x, true); }
void MainWindow::closeEvent(QCloseEvent *e) {
    if (!QuickLook::mayQuit()) { e->ignore(); return; }
    if (!Ops::self()->active().isEmpty()) {
        if (!ask(this, L("Still working"), L("Something is still running. Cancel it and quit Snuffle?"), L("Quit"), true)) { e->ignore(); return; }
        Ops::self()->cancelAndWait();
    }
    QSettings s;
    s.setValue("geometry", saveGeometry()); s.setValue("sideState", m_outer->saveState()); s.setValue("panelState", findChild<QSplitter *>("body")->saveState());
    s.setValue("split", !m_b->isHidden()); s.setValue("panel", m_want); s.setValue("sidebar", !m_sideWrap->isHidden());
    if (!m_a->dir().isEmpty()) s.setValue("first", m_a->dir());
    if (!m_b->dir().isEmpty()) s.setValue("second", m_b->dir());
    s.sync();
    e->accept();
}
