#include "i18n.h"
#include "dialogs.h"
#include "gitpanel.h"
#include "dirmodel.h"
#include "settings.h"
#include "theme.h"
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QStackedWidget>
#include <QTabBar>
#include <QVBoxLayout>
#include <QtConcurrent>
// Liste mit Haken: ein Klick auf den Haken gilt fuer alle markierten Zeilen, Umschalt+Klick fuer alles dazwischen, Leertaste fuer die Auswahl
class TickList : public QListWidget {
public:
    std::function<void(const QList<int> &, bool)> tick;
protected:
    int boxAt(QPoint p) const {
        auto *i = itemAt(p); if (!i || !(i->flags() & Qt::ItemIsUserCheckable)) return -1;
        QStyleOptionViewItem o; initViewItemOption(&o); o.rect = visualItemRect(i); o.features |= QStyleOptionViewItem::HasCheckIndicator | QStyleOptionViewItem::HasDisplay; o.text = i->text(); o.checkState = i->checkState();
        const QRect b = style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &o, this);
        return p.x() <= b.right() + 4 ? row(i) : -1;
    }
    void mousePressEvent(QMouseEvent *e) override {
        const int r = e->button() == Qt::LeftButton ? boxAt(e->position().toPoint()) : -1;
        m_box = r >= 0; if (!m_box) { QListWidget::mousePressEvent(e); return; }
        const bool on = item(r)->checkState() != Qt::Checked; QList<int> rows{r};
        if (e->modifiers() & Qt::ShiftModifier && m_last >= 0 && m_last < count()) { rows.clear(); for (int k = qMin(r, m_last); k <= qMax(r, m_last); ++k) rows << k; }
        else if (item(r)->isSelected()) rows = marked();
        m_last = r; setFocus(Qt::MouseFocusReason); tick(rows, on);
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override { if (boxAt(e->position().toPoint()) >= 0) mousePressEvent(e); else QListWidget::mouseDoubleClickEvent(e); }
    void mouseMoveEvent(QMouseEvent *e) override { if (!m_box) QListWidget::mouseMoveEvent(e); }
    void mouseReleaseEvent(QMouseEvent *e) override { if (!std::exchange(m_box, false)) QListWidget::mouseReleaseEvent(e); }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() != Qt::Key_Space) { QListWidget::keyPressEvent(e); return; }
        auto rows = marked(); if (rows.isEmpty() && currentRow() >= 0) rows << currentRow();
        rows.removeIf([this](int r) { return !(item(r)->flags() & Qt::ItemIsUserCheckable); }); if (rows.isEmpty()) return;
        tick(rows, std::any_of(rows.cbegin(), rows.cend(), [this](int r) { return item(r)->checkState() != Qt::Checked; }));
    }
private:
    QList<int> marked() const { QList<int> r; for (auto *i : selectedItems()) r << row(i); std::sort(r.begin(), r.end()); return r; }
    bool m_box = false; int m_last = -1;
};
static QListWidget *plain(const QString &name, QListWidget *l = new QListWidget) { l->setObjectName("plain"); l->setAccessibleName(name); l->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); l->setTextElideMode(Qt::ElideMiddle); l->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel); return l; }
static bool conflict(const RepoFile &f) { return f.x == 'U' || f.y == 'U' || (f.x == 'A' && f.y == 'A') || (f.x == 'D' && f.y == 'D'); }
GitPanel::GitPanel(QWidget *p) : QWidget(p) {
    setObjectName("gitpanel"); setAttribute(Qt::WA_StyledBackground); setMinimumWidth(270);
    m_name = new QLabel; m_name->setObjectName("previewname"); m_name->setTextFormat(Qt::PlainText); m_name->setWordWrap(true);
    m_sub = new QLabel; m_sub->setObjectName("dim"); m_sub->setTextFormat(Qt::PlainText); m_sub->setWordWrap(true);
    m_status = new QLabel; m_status->setObjectName("dim"); m_status->setTextFormat(Qt::PlainText); m_status->setWordWrap(true);
    auto btn = [](const QString &t, const QString &tip = {}) { auto *b = new QPushButton(t); b->setToolTip(tip); b->setAutoDefault(false); return b; };
    m_fetch = btn("Fetch", L("Check the server without changing anything")); m_pull = btn("Pull", L("Get new commits from the server and apply them")); m_push = btn("Push", L("Upload your commits"));
    m_publish = btn(L("Publish to GitHub …"), L("Creates the repository on GitHub and uploads your commits"));
    m_switch = btn(L("Switch")); m_merge = btn(L("Merge")); m_new = btn(L("New …")); m_commit = btn("Commit"); m_undo = btn(L("Undo last commit …")); m_stash = btn(L("Set aside"), L("Put unfinished changes away and get them back later (stash)"));
    m_amend = new QCheckBox(L("Change the last commit")); m_amend->setToolTip(L("Ticked files and the new message go into the last commit instead of a new one"));
    m_all = new QCheckBox(L("All files")); auto *all = new QWidget; { auto *h = new QHBoxLayout(all); h->setContentsMargins(9, 2, 0, 0); h->addWidget(m_all); }
    m_banner = new QWidget; m_banner->setObjectName("banner"); m_banner->setAttribute(Qt::WA_StyledBackground);
    m_bannerText = new QLabel; m_bannerText->setWordWrap(true); m_bannerText->setTextFormat(Qt::PlainText);
    auto *ab = btn(L("Cancel")), *co = btn(L("Finish"));
    m_continue = co;
    auto *bl = new QVBoxLayout(m_banner); bl->setContentsMargins(10, 8, 10, 8); bl->addWidget(m_bannerText); auto *br = new QHBoxLayout; br->addStretch(); br->addWidget(ab); br->addWidget(co); bl->addLayout(br);
    m_tabs = new QTabBar; m_tabs->addTab("Branches"); m_tabs->addTab(L("Changes")); m_tabs->addTab(L("History")); m_tabs->setExpanding(true); m_tabs->setDrawBase(false); m_tabs->setUsesScrollButtons(false);
    m_stack = new QStackedWidget;
    m_branches = plain("Branches"); m_branches->setContextMenuPolicy(Qt::CustomContextMenu); auto *files = new TickList; m_files = plain(L("Changed files"), files); m_files->setSelectionMode(QAbstractItemView::ExtendedSelection); files->tick = [this](const QList<int> &rows, bool on) { tick(rows, on); }; m_log = plain(L("History")); m_files->setContextMenuPolicy(Qt::CustomContextMenu); m_log->setContextMenuPolicy(Qt::CustomContextMenu);
    m_filter = new QLineEdit; m_filter->setPlaceholderText(L("Filter branches")); m_filter->setClearButtonEnabled(true);
    m_msg = new QPlainTextEdit; m_msg->setObjectName("msg"); m_msg->setPlaceholderText(L("Commit message (Ctrl+Enter to commit)")); m_msg->setFixedHeight(72); m_msg->setTabChangesFocus(true);
    auto page = [&](std::initializer_list<QWidget *> top, std::initializer_list<QWidget *> row) { auto *w = new QWidget; auto *l = new QVBoxLayout(w); l->setContentsMargins(0, 0, 0, 0); for (auto *x : top) l->addWidget(x); if (row.size()) { auto *h = new QHBoxLayout; for (auto *x : row) h->addWidget(x); l->addLayout(h); } m_stack->addWidget(w); };
    page({m_filter, m_branches}, {m_switch, m_merge, m_new}); auto *am = new QWidget; { auto *h = new QHBoxLayout(am); h->setContentsMargins(9, 0, 0, 0); h->addWidget(m_amend); }
    page({all, m_files, m_msg, am}, {m_stash, m_commit}); page({m_log}, {m_undo});
    m_body = new QWidget; auto *b = new QVBoxLayout(m_body); b->setContentsMargins(0, 0, 0, 0); b->setSpacing(10);
    m_remote = new QWidget; auto *r = new QHBoxLayout(m_remote); r->setContentsMargins(0, 0, 0, 0); r->addWidget(m_fetch); r->addWidget(m_pull); r->addWidget(m_push); r->addWidget(m_publish);
    b->addWidget(m_remote); b->addWidget(m_banner); b->addWidget(m_tabs); b->addWidget(m_stack, 1);
    auto *l = new QVBoxLayout(this); l->setContentsMargins(14, 12, 14, 10); l->setSpacing(8);
    l->addWidget(m_name); l->addWidget(m_sub);
#ifdef SNUFFLE_LITE
    m_name->hide(); // steht dort schon im Kopf des Fensters
#endif
    l->addWidget(m_body, 1); l->addWidget(m_status);
    ask = [this](const QString &t, const QString &x, const QStringList &bs) {
        Alert q(Alert::Question, t, x, this); q.add(L("Cancel")); for (auto &n : bs) q.add(n, &n == &bs.last()); return qMax(-1, q.run() - 1);
    };
    fail = [this](const QString &t, const QString &x) { tell(this, t, x.right(1500), true); };
    connect(m_tabs, &QTabBar::currentChanged, m_stack, &QStackedWidget::setCurrentIndex);
    connect(m_fetch, &QPushButton::clicked, this, [this] { fetch(); }); connect(m_pull, &QPushButton::clicked, this, &GitPanel::pull); connect(m_push, &QPushButton::clicked, this, &GitPanel::push); connect(m_publish, &QPushButton::clicked, this, &GitPanel::publishWanted);
    connect(ab, &QPushButton::clicked, this, &GitPanel::abortBusy); connect(co, &QPushButton::clicked, this, &GitPanel::continueBusy);
    connect(m_switch, &QPushButton::clicked, this, [this] { if (auto *x = selected()) checkout(*x); });
    connect(m_branches, &QListWidget::itemActivated, this, [this] { if (auto *x = selected()) checkout(*x); });
    connect(m_merge, &QPushButton::clicked, this, [this] { if (auto *x = selected()) { QString n = x->name; if (ask(L("Merge “%1”?").arg(n), L("The commits from “%1” go into “%2”.").arg(n, m_s.info.branch), {L("Merge")}) == 0) merge(n); } });
    connect(m_new, &QPushButton::clicked, this, [this] { bool ok; QString n = QInputDialog::getText(this, L("New branch"), L("Starts from “%1”. Name:").arg(m_s.info.branch), QLineEdit::Normal, {}, &ok).trimmed(); if (ok && !n.isEmpty()) createBranch(n.replace(' ', '-')); });
    connect(m_branches, &QListWidget::itemSelectionChanged, this, &GitPanel::updateButtons);
    connect(m_branches, &QWidget::customContextMenuRequested, this, &GitPanel::branchMenu);
    connect(m_filter, &QLineEdit::textChanged, this, [this] { show(); });
    connect(m_files, &QListWidget::itemChanged, this, [this](QListWidgetItem *i) { if (!m_filling) tick({m_files->row(i)}, i->checkState() == Qt::Checked); });
    connect(m_all, &QCheckBox::clicked, this, [this] { bool open = false; for (auto &f : m_s.files) open |= !conflict(f) && (f.x == ' ' || f.x == '?' || f.y != ' '); stageAll(open); });
    connect(m_commit, &QPushButton::clicked, this, [this] { commit(m_msg->toPlainText()); });
    connect(m_msg, &QPlainTextEdit::textChanged, this, &GitPanel::updateButtons);
    for (auto k : {Qt::CTRL | Qt::Key_Return, Qt::CTRL | Qt::Key_Enter}) connect(new QShortcut(k, m_msg, nullptr, nullptr, Qt::WidgetShortcut), &QShortcut::activated, m_commit, &QPushButton::click);
    connect(m_files, &QWidget::customContextMenuRequested, this, &GitPanel::fileMenu); connect(m_log, &QWidget::customContextMenuRequested, this, &GitPanel::logMenu);
    connect(m_stash, &QPushButton::clicked, this, &GitPanel::stashMenu); connect(m_amend, &QCheckBox::toggled, this, &GitPanel::setAmend);
    connect(m_undo, &QPushButton::clicked, this, [this] { auto *i = m_log->currentItem(); if (!m_s.log.isEmpty()) undo(i && i->isSelected() ? i->data(Qt::UserRole).toString() : m_s.log.first().hash); });
    // Klick oder Enter oeffnet die Aenderungen gross, danach reicht die Auswahl
    auto file = [this] { if (!m_filling && !picked().isEmpty()) showFiles(picked()); }; auto entry = [this] { if (auto *i = m_log->currentItem(); !m_filling && i && i->isSelected()) showCommit(i->data(Qt::UserRole).toString()); };
    for (auto s : {&QListWidget::itemClicked, &QListWidget::itemActivated}) { connect(m_files, s, this, file); connect(m_log, s, this, entry); }
    connect(m_files, &QListWidget::itemSelectionChanged, this, [this, file] { if (m_viewing) file(); }); connect(m_log, &QListWidget::itemSelectionChanged, this, [this, entry] { updateButtons(); if (m_viewing) entry(); });
    for (auto k : {Qt::Key_Return, Qt::Key_Enter}) for (auto *l : {m_files, m_log}) connect(new QShortcut(k, l, nullptr, nullptr, Qt::WidgetShortcut), &QShortcut::activated, this, [this, l, file, entry] { if (m_viewing) emit diffFocus(); else if (l == m_files) file(); else entry(); });
    m_esc = new QShortcut(Qt::Key_Escape, this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut); m_esc->setEnabled(false); connect(m_esc, &QShortcut::activated, this, &GitPanel::diffClosed);
    m_auto.setInterval(60000);
    connect(&m_auto, &QTimer::timeout, this, [this, n = 0]() mutable { int m = cfgI("gitFetch"); if (!m || ++n < m) return; n = 0; if (!m_s.remotes.isEmpty() && !busy()) fetch(true); });
    m_auto.start();
    applyPrefs();
    show();
}
void GitPanel::applyPrefs() {
    { const bool m = Theme::get().m3; layout()->setContentsMargins(m ? 18 : 14, m ? 18 : 12, m ? 26 : 14, m ? 24 : 10); }
    m_remote->setVisible(cfgB("gitButtons")); int n = 0, first = -1, i = 0;
    for (auto k : {"gitTabBranches", "gitTabChanges", "gitTabLog"}) { bool on = cfgB(k); m_tabs->setTabVisible(i, on); if (on) { ++n; if (first < 0) first = i; } ++i; }
    m_tabs->setVisible(n > 1); m_stack->setVisible(n > 0);
    if (first >= 0 && !m_tabs->isTabVisible(m_tabs->currentIndex())) m_tabs->setCurrentIndex(first);
}
void GitPanel::setDir(const QString &dir) {
    QString r = Git::findRoot(dir);
    if (r == m_root) return;
    m_root = r; m_s = {}; m_todo.clear(); m_picks.clear(); m_msg->clear(); m_old.clear(); { QSignalBlocker b(m_amend); m_amend->setChecked(false); } m_status->clear(); m_log->clear();
    if (r.isEmpty()) { ++m_seq; m_loading = false; show(); } else refresh();
}
void GitPanel::refresh() {
    if (m_root.isEmpty()) return;
    if (m_loading) { m_again = true; return; }
    m_loading = true;
    int seq = ++m_seq;
    QtConcurrent::run([r = m_root, n = cfgI("gitLog")] { return Git::load(r, n); }).then(this, [this, seq](RepoState s) {
        m_loading = false;
        bool again = std::exchange(m_again, false);
        if (seq == m_seq && s.root == m_root) { if (m_staging) return; m_s = std::move(s); show(); emit loaded(); } else again = true;
        if (again) refresh();
    });
}
const Branch *GitPanel::selected() const {
    auto *i = m_branches->currentItem();
    if (!i || !i->isSelected()) return nullptr;
    int n = i->data(Qt::UserRole).toInt();
    return n >= 0 && n < m_s.branches.size() ? &m_s.branches[n] : nullptr;
}
void GitPanel::updateButtons() {
    bool free = !m_busy && m_s.busy.isEmpty(), remote = !m_s.remotes.isEmpty();
    auto *b = selected();
    m_fetch->setEnabled(!m_busy && remote); m_pull->setEnabled(free && !m_s.upstream.isEmpty()); m_push->setEnabled(free && remote && !m_s.log.isEmpty() && m_s.info.branch != L("detached HEAD"));
    m_publish->setEnabled(free && m_s.info.branch != L("detached HEAD"));
    m_switch->setEnabled(free && b && !b->current); m_merge->setEnabled(free && b && !b->current); m_new->setEnabled(free);
    m_continue->setEnabled(!m_busy && !m_conflicts);
    auto *c = m_log->currentItem(); m_undo->setEnabled(free && !m_s.log.isEmpty()); m_undo->setText(c && c->isSelected() && m_log->row(c) > 0 ? L("Undo this commit …") : L("Undo last commit …"));
    m_stash->setEnabled(!m_busy && (!m_s.stashes.isEmpty() || (m_s.busy.isEmpty() && !m_s.files.isEmpty()))); m_stash->setText(m_s.stashes.isEmpty() ? L("Set aside") : L("Set aside (%1)").arg(m_s.stashes.size()));
    m_amend->setEnabled(free && !m_s.log.isEmpty()); const bool amend = m_amend->isChecked();
    // Nichts angehakt: dann gilt der Commit fuer alles. Beim Aendern des letzten Commits dagegen nur fuer die Nachricht
    const bool all = !amend && m_s.info.staged == 0 && !m_s.files.isEmpty();
    m_commit->setText(amend ? L("Change commit") : all ? L("Commit all") : "Commit"); m_commit->setEnabled(free && (amend || all ? !m_conflicts : m_s.info.staged > 0) && !m_msg->toPlainText().trimmed().isEmpty());
    m_all->setEnabled((!m_busy || m_staging) && m_s.files.size() > m_conflicts);
}
void GitPanel::show() {
    const Theme &t = Theme::get();
    bool ok = !m_root.isEmpty() && m_s.ok;
    m_body->setVisible(ok);
    m_name->setText(m_root.isEmpty() ? L("Not a Git repository") : m_root.section('/', -1));
    if (!ok) { m_sub->setText(m_root.isEmpty() ? L("Open a folder that belongs to a repository.") : m_loading ? L("Loading …") : L("Git cannot read this repository.")); return; }
    auto &g = m_s.info;
    m_sub->setText(g.branch + (m_s.remotes.isEmpty() ? L("  ·  local only") : m_s.upstream.isEmpty() ? L("  ·  not uploaded yet") : "  →  " + m_s.upstream));
    m_pull->setText(g.behind ? QString("Pull ↓%1").arg(g.behind) : "Pull"); m_push->setText(g.ahead ? QString("Push ↑%1").arg(g.ahead) : "Push");
    m_fetch->setVisible(!m_s.remotes.isEmpty()); m_pull->setVisible(!m_s.remotes.isEmpty()); m_push->setVisible(!m_s.remotes.isEmpty()); m_publish->setVisible(m_s.remotes.isEmpty());
    int conf = 0; for (auto &f : m_s.files) conf += conflict(f);
    m_conflicts = conf;
    m_banner->setVisible(!m_s.busy.isEmpty());
    m_bannerText->setText(L("%1 in progress.").arg(m_s.busy == "merge" ? "Merge" : m_s.busy == "rebase" ? "Rebase" : m_s.busy == "revert" ? L("Undoing a commit") : "Cherry-pick") + " " + (conf == 0 ? L("All conflicts are solved.") : conf == 1 ? L("1 file has conflicts: click it under “Changes” to solve them.") : L("%1 files have conflicts: click them under “Changes” to solve them.").arg(conf)));
    m_filling = true;
    QString keep = selected() ? selected()->name : QString(), flt = m_filter->text();
    m_branches->clear();
    auto head = [&](const QString &x) { auto *i = new QListWidgetItem(x, m_branches); i->setFlags(Qt::NoItemFlags); i->setData(Qt::UserRole, -1); QFont f = font(); f.setPointSizeF(f.pointSizeF() * 0.88); f.setBold(true); i->setFont(f); i->setForeground(t.dim); };
    for (bool rem : {false, true}) {
        bool any = false;
        for (int k = 0; k < m_s.branches.size(); ++k) {
            auto &b = m_s.branches[k];
            if (b.remote != rem || !b.name.contains(flt, Qt::CaseInsensitive)) continue;
            if (!any) { head(rem ? L("On the server") : L("Local")); any = true; }
            QString tr = b.track; tr.replace("ahead ", "↑").replace("behind ", "↓").replace(", ", " ").replace("gone", L("deleted on the server"));
            auto *i = new QListWidgetItem(Theme::icon("git", b.current ? t.tint : t.dim), b.name + (tr.isEmpty() ? "" : "   " + tr), m_branches);
            i->setData(Qt::UserRole, k); i->setToolTip(b.name + "\n" + L("Last commit: %1").arg(humanDate(b.date)));
            if (b.current) { QFont f = i->font(); f.setBold(true); i->setFont(f); }
            if (b.name == keep) { m_branches->setCurrentItem(i); i->setSelected(true); }
        }
    }
    // Auswahl und Rollstand bleiben beim Neuladen erhalten
    const int row = m_files->currentRow(), pos = m_files->verticalScrollBar()->value(); QSet<QString> sel; for (auto *i : m_files->selectedItems()) sel << i->data(Qt::UserRole).toStringList().value(0);
    int full = 0, part = 0;
    m_files->clear();
    for (auto &f : m_s.files) {
        bool c = conflict(f);
        QString what = c ? L("conflict") : f.x == '?' ? L("new") : f.x == 'D' || f.y == 'D' ? L("deleted") : f.x == 'R' ? L("renamed") : f.x == 'A' ? L("new") : L("changed");
        auto *i = new QListWidgetItem(f.path + "   " + what, m_files);
        i->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        i->setCheckState(c || f.x == ' ' || f.x == '?' ? Qt::Unchecked : f.y != ' ' ? Qt::PartiallyChecked : Qt::Checked);
        i->setData(Qt::UserRole, f.from.isEmpty() ? QStringList{f.path} : QStringList{f.path, f.from}); i->setToolTip(f.path);
        if (c) i->setForeground(QColor(t.dark ? "#ff7b72" : "#c4312a"));
        full += i->checkState() == Qt::Checked; part += i->checkState() == Qt::PartiallyChecked; i->setSelected(sel.contains(f.path));
    }
    if (m_s.files.isEmpty()) { auto *i = new QListWidgetItem(L("Everything is committed"), m_files); i->setFlags(Qt::NoItemFlags); i->setForeground(t.dim); } else m_files->setCurrentRow(qBound(0, row, m_files->count() - 1), QItemSelectionModel::NoUpdate);
    m_files->doItemsLayout(); m_files->verticalScrollBar()->setValue(pos);
    m_all->setCheckState(full && full == m_s.files.size() ? Qt::Checked : full + part ? Qt::PartiallyChecked : Qt::Unchecked);
    m_all->setText(m_s.files.isEmpty() ? L("All files") : L("All files") + "   " + L("%1 of %2").arg(full + part).arg(m_s.files.size()));
    m_tabs->setTabText(1, m_s.files.isEmpty() ? L("Changes") : L("Changes") + QString(" %1").arg(m_s.files.size()));
    const auto *was = m_log->currentItem(); const QString seen = was && was->isSelected() ? was->data(Qt::UserRole).toString() : QString(); const int down = m_log->verticalScrollBar()->value();
    m_log->clear();
    for (auto &c : m_s.log) {
        const bool mine = c.local && !m_s.remotes.isEmpty(); auto *i = new QListWidgetItem(c.subject + "\n" + (mine ? "↑ " : "") + c.hash + " · " + c.author + " · " + humanDate(c.date), m_log); i->setData(Qt::UserRole, c.hash);
        i->setToolTip(c.subject + (c.refs.isEmpty() ? "" : "\n" + c.refs) + (mine ? "\n" + L("not uploaded yet") : "")); if (c.hash == seen) { m_log->setCurrentItem(i); i->setSelected(true); }
    }
    m_log->doItemsLayout(); m_log->verticalScrollBar()->setValue(down);
    m_filling = false;
    updateButtons();
}
void GitPanel::run(const QString &label, const QStringList &args, std::function<void(bool, QString)> then) {
    if (m_busy || m_root.isEmpty()) return;
    m_busy = true; m_status->setText(label + " …"); updateButtons();
    QString root = m_root;
    Git::run(this, root, args, [this, label, then, root](bool ok, QString out) {
        m_busy = m_staging = false;
        if (root == m_root && ok && !m_todo.isEmpty()) { if (then) then(ok, out); auto n = m_todo.takeFirst(); stage(n.first, n.second); return; }
        m_todo.clear();
        m_status->setText((ok ? L("%1: done") : out.contains("CONFLICT") ? L("%1: conflicts found") : L("%1: failed")).arg(label));
        if (root == m_root) refresh();
        emit repoChanged();
        if (then) then(ok, out); else if (!ok) fail(L("%1: failed").arg(label), out);
    });
}
void GitPanel::fetch(bool quiet) {
    QStringList a{"fetch", "--all"}; if (cfgB("gitPrune")) a << "--prune";
    run("Fetch", a, [this, quiet](bool ok, QString o) { if (!ok && !quiet) fail(L("%1: failed").arg("Fetch"), o); });
}
void GitPanel::pull() {
    // Erst abrufen, dann anhand des echten Stands entscheiden
    run("Pull", {"fetch"}, [this](bool ok, QString o) {
        if (!ok) { fail(L("%1: failed").arg("Pull"), o); return; }
        QtConcurrent::run([r = m_root] { bool k; auto x = Git::read(r, {"rev-list", "--left-right", "--count", "HEAD...@{upstream}"}, &k).simplified().split(' '); return k && x.size() == 2 ? std::pair{x[0].toInt(), x[1].toInt()} : std::pair{-1, -1}; }).then(this, [this, root = m_root](std::pair<int, int> n) {
            if (root != m_root) return;
            if (n.second == 0) { m_status->setText(L("Already up to date")); return; }
            QString mode = "ff";
            if (n.first != 0) {
                mode = cfgS("gitPull");
                if (mode == "ask") { int a = ask(L("Both sides have new commits"), QString(L("Here: %1, on the server: %2. How should they be combined?")).arg(n.first).arg(n.second), {"Merge", "Rebase"}); if (a < 0) return; mode = a ? "rebase" : "merge"; }
                if (mode == "ff") { fail(L("Pull changed nothing"), L("Both sides have new commits. Your settings tell Snuffle not to combine them.")); return; }
            }
            run("Pull", mode == "rebase" ? QStringList{"rebase", "@{upstream}"} : mode == "merge" ? QStringList{"merge", "--no-edit", "@{upstream}"} : QStringList{"merge", "--ff-only", "@{upstream}"},
                [this](bool ok, QString o) { if (ok) return; if (o.contains("CONFLICT")) m_tabs->setCurrentIndex(1); else fail(L("%1: failed").arg("Pull"), o); });
        });
    });
}
void GitPanel::push() {
    if (!m_s.info.ahead || !m_s.info.behind) { send({}); return; }
    // Beide Seiten weichen ab. Stand die Fassung vom Server hier schon einmal, wurde sie hier umgeschrieben: dann hilft kein Pull, sondern nur ersetzen
    struct Far { QString sha, remote, ref; QStringList lost; };
    const QString branch = m_s.info.branch;
    QtConcurrent::run([r = m_root, branch] {
        auto one = [&](const QStringList &a) { return QString::fromUtf8(Git::read(r, a)).trimmed(); };
        Far f; const QString sha = one({"rev-parse", "@{upstream}"}); if (sha.isEmpty() || !one({"log", "-g", "--format=%H", "HEAD"}).split('\n').contains(sha)) return f;
        f.remote = one({"config", "branch." + branch + ".remote"}); f.ref = one({"config", "branch." + branch + ".merge"}); f.lost = one({"log", "--format=%s  (%an)", "HEAD..@{upstream}"}).split('\n', Qt::SkipEmptyParts); f.sha = sha; return f;
    }).then(this, [this, root = m_root](Far f) {
        if (root != m_root || m_busy) return;
        if (f.sha.isEmpty() || f.remote.isEmpty() || f.remote == "." || f.ref.isEmpty()) { send({}); return; }
        if (ask(L("Replace the commits on the server?"), L("You changed commits that were already uploaded. These disappear from the server:") + "\n\n" + f.lost.mid(0, 8).join('\n') + (f.lost.size() > 8 ? "\n…" : "") + "\n\n" + L("If others have them already, talk to them first."), {L("Replace")}) != 0) return;
        send({"--force-with-lease=" + f.ref + ":" + f.sha, f.remote, "HEAD:" + f.ref}); // geht nur, wenn dort noch genau dieser Stand liegt
    });
}
void GitPanel::send(const QStringList &extra) {
    QStringList a{"push"}; a += extra;
    if (extra.isEmpty() && m_s.upstream.isEmpty()) a << "-u" << (m_s.remotes.contains("origin") ? QString("origin") : m_s.remotes.value(0)) << m_s.info.branch;
    run("Push", a, [this](bool ok, QString o) { if (!ok) fail(L("%1: failed").arg("Push"), o.contains("[rejected]") ? L("The server has newer commits. Pull first.") + "\n\n" + o : o); });
}
void GitPanel::merge(const QString &b) {
    QStringList a{"merge", "--no-edit"}; if (cfgB("gitNoFf")) a << "--no-ff";
    run("Merge", a << b, [this](bool ok, QString o) { if (ok) return; if (o.contains("CONFLICT")) m_tabs->setCurrentIndex(1); else fail(L("%1: failed").arg("Merge"), o); });
}
void GitPanel::checkout(const Branch &b) {
    if (b.current || !m_s.busy.isEmpty()) return;
    QStringList a{"switch", b.name};
    if (b.remote) {
        QString l = b.name.section('/', 1);
        for (auto &r : m_s.remotes) if (b.name.startsWith(r + '/')) l = b.name.mid(r.size() + 1);
        bool have = std::any_of(m_s.branches.cbegin(), m_s.branches.cend(), [&](auto &x) { return !x.remote && x.name == l; });
        a = have ? QStringList{"switch", l} : QStringList{"switch", "-c", l, "--track", b.name};
    }
    run(L("Switch branch"), a);
}
void GitPanel::createBranch(const QString &n) { if (n.startsWith('-')) { fail(L("Invalid name"), n); return; } run(L("New branch"), {"switch", "-c", n}); }
void GitPanel::deleteBranch(const QString &n) {
    run(L("Delete branch"), {"branch", "-d", "--", n}, [this, n](bool ok, QString o) {
        if (ok) return;
        if (!o.contains("not fully merged")) { fail(L("%1: failed").arg(L("Delete branch")), o); return; }
        if (ask(L("Delete “%1” anyway?").arg(n), L("This branch has commits that are not merged anywhere. They will be lost."), {L("Delete anyway")}) == 0) run(L("Delete branch"), {"branch", "-D", "--", n});
    });
}
void GitPanel::tick(const QList<int> &rows, bool on) {
    if (m_busy && !m_staging) { show(); return; }
    QStringList p; m_filling = true;
    for (int r : rows) if (auto *i = m_files->item(r)) { p += i->data(Qt::UserRole).toStringList(); i->setCheckState(on ? Qt::Checked : Qt::Unchecked); }
    m_filling = false; if (!p.isEmpty()) stage(p, on);
}
void GitPanel::stageAll(bool on) {
    // Dateien mit Konflikt bleiben aussen vor, sie gelten sonst ungesehen als geloest. Ein Ausschluss per Pathspec reicht "git add" dafuer nicht.
    QStringList p; if (!m_conflicts) p << "."; else for (auto &f : m_s.files) if (!conflict(f)) { p << f.path; if (!f.from.isEmpty()) p << f.from; }
    if (p.isEmpty()) return;
    m_filling = true; for (int k = 0; k < m_files->count() && k < m_s.files.size(); ++k) if (!conflict(m_s.files[k])) m_files->item(k)->setCheckState(on ? Qt::Checked : Qt::Unchecked);
    m_filling = false; m_all->setCheckState(on ? Qt::Checked : Qt::Unchecked); stage(p, on);
}
void GitPanel::stage(const QStringList &p, bool on) {
    if (m_staging) { m_todo.append({p, on}); return; } // schnelles Anhaken: eins nach dem anderen, keins geht verloren
    if (m_busy || m_root.isEmpty()) return;
    m_staging = true;
    run(on ? L("Stage") : L("Unstage"), (on ? QStringList{"add", "-A", "--"} : QStringList{"reset", "-q", "--"}) + p);
}
// Laengere Arbeit im Hintergrund, mit derselben Sperre wie ein einzelner git-Befehl
void GitPanel::work(const QString &label, std::function<QString()> job, std::function<void(bool)> then) {
    if (m_busy || m_root.isEmpty()) return;
    m_busy = true; m_status->setText(label + " …"); updateButtons();
    QtConcurrent::run(std::move(job)).then(this, [this, label, then, root = m_root](QString e) {
        m_busy = m_picking = false; m_status->setText((e.isEmpty() ? L("%1: done") : L("%1: failed")).arg(label)); if (root == m_root) refresh(); emit repoChanged();
        if (!e.isEmpty()) fail(L("%1: failed").arg(label), e);
        if (then && root == m_root) then(e.isEmpty());
        nextPick();
    });
}
const Commit *GitPanel::commitOf(const QString &h) const { for (auto &c : m_s.log) if (c.hash == h) return &c; return nullptr; }
QStringList GitPanel::picked() const { QStringList p; for (auto *i : m_files->selectedItems()) p += i->data(Qt::UserRole).toStringList(); return p; }
void GitPanel::setViewing(bool on) { m_viewing = on; m_esc->setEnabled(on); }
void GitPanel::showFiles(const QStringList &p) {
    if (p.isEmpty() || m_root.isEmpty()) return;
    if (p.size() == 1) for (auto &f : m_s.files) if (f.path == p[0] && conflict(f)) {
        // Beim Rebase liegen die eigenen Commits auf der zweiten Seite, beim Zurueckholen gehoeren beide dir
        const QString &b = m_s.busy; const bool re = b == "rebase", now = b.isEmpty() || b == "revert"; DiffWant w{DiffWant::Conflict, m_root, p, {}, p[0], L("Conflict"), {}, {}};
        w.sideA = now ? L("Current") : re ? L("Theirs") : L("Mine"); w.sideB = b == "revert" ? L("Before the commit") : now ? L("Set aside version") : re ? L("Mine") : L("Theirs"); emit diffWanted(w); return;
    }
    int n = 0; for (auto &x : p) { bool old = false; for (auto &f : m_s.files) old |= f.from == x; n += !old; }
    emit diffWanted({DiffWant::Work, m_root, p, {}, n > 1 ? L("%1 files").arg(n) : p.first(), L("Changes since the last commit"), {}, {}});
}
void GitPanel::showCommit(const QString &h) { if (auto *c = commitOf(h)) emit diffWanted({DiffWant::Commit, m_root, {}, h, c->subject, h + " · " + c->author + " · " + humanDate(c->date) + (c->local && !m_s.remotes.isEmpty() ? " · " + L("not uploaded yet") : ""), {}, {}}); }
static QString stashName(const Stash &s) { // "On main: Text" oder "WIP on main: abc123 Betreff"
    return s.text.startsWith("On ") ? s.text.section(": ", 1) : s.text.startsWith("WIP on ") ? s.text.section(": ", 1).section(' ', 1) : s.text; }
void GitPanel::showStash(const QString &h) { for (auto &s : m_s.stashes) if (s.hash == h) emit diffWanted({DiffWant::Stash, m_root, {}, h, stashName(s), L("Set aside %1").arg(humanDate(s.date)), {}, {}}); }
// Schnelles Anhaken: pro Datei zaehlt nur der letzte Stand, abgearbeitet wird eins nach dem anderen
void GitPanel::pickSections(const QString &path, const QList<Section> &seen, const QList<bool> &want, bool foreign) {
    if (foreign && ask(L("Replace what is ticked?"), L("An older version of this file is ticked for the commit. Your choice here replaces it. The file itself does not change."), {L("Replace")}) != 0) { emit loaded(); return; }
    for (auto &p : m_picks) if (p.path == path) { p.seen = seen; p.want = want; return; }
    m_picks << Pick{path, seen, want}; nextPick();
}
void GitPanel::nextPick() {
    if (m_picks.isEmpty() || m_picking) return;
    if (m_busy) { QTimer::singleShot(50, this, &GitPanel::nextPick); return; }
    const Pick p = m_picks.takeFirst(); m_picking = true;
    work(L("Stage"), [r = m_root, p] { return Git::pickSections(r, p.path, p.seen, p.want); }, [this](bool ok) { if (!ok) m_picks.clear(); });
}
void GitPanel::solved(const QString &path) {
    // Weiter mit der naechsten Datei, sonst zurueck zur Liste
    for (auto &f : m_s.files) if (f.path != path && conflict(f)) { showFiles({f.path}); return; }
    emit diffClosed();
}
void GitPanel::solve(const QString &path, const QByteArray &seen, const QList<int> &take) { work(L("Solve conflicts"), [r = m_root, path, seen, take] { return Git::solve(r, path, seen, take); }, [this, path](bool ok) { if (ok) solved(path); }); }
void GitPanel::solveWhole(const QString &path, bool second) { work(L("Solve conflicts"), [r = m_root, path, second] { return Git::solveWhole(r, path, second); }, [this, path](bool ok) { if (ok) solved(path); }); }
void GitPanel::discard(const QStringList &paths) {
    if (paths.isEmpty() || m_busy || m_root.isEmpty()) return;
    if (!m_s.busy.isEmpty()) { fail(L("Not possible right now"), L("Finish or cancel the running step first.")); return; }
    QtConcurrent::run([r = m_root, paths] { return Git::changed(r, paths); }).then(this, [this, root = m_root](QList<RepoFile> l) {
        if (root != m_root || m_busy) return;
        if (l.isEmpty()) { m_status->setText(L("No changes")); refresh(); return; }
        if (std::any_of(l.cbegin(), l.cend(), conflict)) { fail(L("Not possible right now"), L("Solve the conflicts first.")); return; }
        QStringList names; for (auto &f : l.mid(0, 8)) names << f.path; if (l.size() > 8) names << "…";
        if (ask(l.size() == 1 ? L("Discard the changes in “%1”?").arg(l[0].path.section('/', -1)) : L("Discard the changes in %1 files?").arg(l.size()), (l.size() > 1 ? names.join('\n') + "\n\n" : QString()) + L("They go back to the last commit. New files disappear. Your current versions go to the trash."), {L("Discard")}) != 0) return;
        work(L("Discard"), [root, l] { return Git::discard(root, l); });
    });
}
void GitPanel::undo(const QString &h) {
    const Commit *c = commitOf(h); if (!c || m_busy || !m_s.busy.isEmpty()) return;
    const Commit k = *c; const bool last = m_s.log.first().hash == h;
    if (last && k.local) {
        const bool merge = k.parents > 1;
        if (ask(L("Undo the last commit?"), L("“%1” is removed from the history.").arg(k.subject) + " " + (merge ? L("The branch goes back to where it was before the merge.") : L("Its changes stay and show up under “Changes”.")), {L("Undo")}) != 0) return;
        const QString text = m_msg->toPlainText().trimmed().isEmpty() && !merge ? QString::fromUtf8(Git::read(m_root, {"log", "-1", "--no-show-signature", "--format=%B", h})).trimmed() : QString();
        // --keep statt --hard: bricht lieber ab, als offene Aenderungen zu ueberschreiben
        run(L("Undo"), k.parents == 0 ? QStringList{"update-ref", "-d", "HEAD", h} : QStringList{"reset", merge ? "--keep" : "--soft", h + "^"}, [this, text](bool ok, QString o) { if (!ok) fail(L("%1: failed").arg(L("Undo")), o); else if (!text.isEmpty()) m_msg->setPlainText(text); if (ok) m_tabs->setCurrentIndex(m_tabs->isTabVisible(1) ? 1 : m_tabs->currentIndex()); });
        return;
    }
    if (ask(L("Undo “%1”?").arg(k.subject), L("A new commit takes its changes back. The old commit stays in the history."), {L("Undo")}) != 0) return;
    QStringList a{"revert", "--no-edit"}; if (k.parents > 1) a << "-m" << "1";
    run(L("Undo"), a << h, [this](bool ok, QString o) { if (ok) return; if (o.contains("CONFLICT")) m_tabs->setCurrentIndex(1); else fail(L("%1: failed").arg(L("Undo")), o); });
}
void GitPanel::setAmend(bool on) {
    if (m_amend->isChecked() != on) { m_amend->setChecked(on); return; } // ruft sich ueber toggled selbst wieder auf
    if (on && !m_s.log.isEmpty()) { m_old = QString::fromUtf8(Git::read(m_root, {"log", "-1", "--no-show-signature", "--format=%B"})).trimmed(); if (m_msg->toPlainText().trimmed().isEmpty()) m_msg->setPlainText(m_old); }
    else if (!on) { if (m_msg->toPlainText().trimmed() == m_old) m_msg->clear(); m_old.clear(); }
    updateButtons();
}
void GitPanel::stash(const QString &name) {
    QStringList a{"stash", "push", "--include-untracked"}; if (!name.trimmed().isEmpty()) a << "-m" << name.trimmed();
    run(L("Set aside"), a);
}
void GitPanel::unstash(const QString &h) {
    if (m_busy || !m_s.busy.isEmpty()) return;
    auto e = std::make_shared<bool>(false);
    work(L("Get back"), [r = m_root, h, e]() -> QString {
        const QString ref = Git::stashRef(r, h); if (ref.isEmpty()) return L("This entry no longer exists.");
        QString x = Git::exec(r, {"stash", "pop", "--index", ref});
        // Liess sich das Vorgemerkte nicht wiederherstellen, ist nichts passiert: dann ohne
        if (x.contains("without --index")) x = Git::exec(r, {"stash", "pop", ref});
        if (x.contains("CONFLICT")) { *e = true; return {}; }
        return x;
    }, [this, e](bool ok) { m_tabs->setCurrentIndex(1); if (ok && *e) fail(L("Conflicts found"), L("Some files were changed in both places. Click them to solve the conflicts. The entry stays set aside until you delete it.")); });
}
void GitPanel::dropStash(const QString &h) {
    QString n; for (auto &s : m_s.stashes) if (s.hash == h) n = stashName(s);
    if (ask(L("Delete “%1”?").arg(n), L("The changes set aside are deleted permanently."), {L("Delete")}) != 0) return;
    work(L("Delete"), [r = m_root, h] { const QString ref = Git::stashRef(r, h); return ref.isEmpty() ? L("This entry no longer exists.") : Git::exec(r, {"stash", "drop", ref}); });
}
void GitPanel::stashMenu() {
    const bool free = !m_busy && m_s.busy.isEmpty(); auto put = [this] { bool ok; const QString n = QInputDialog::getText(this, L("Set changes aside"), L("All changes disappear from the folder until you get them back. Name:"), QLineEdit::Normal, L("Unfinished work"), &ok); if (ok) stash(n); };
    if (m_s.stashes.isEmpty()) { put(); return; }
    QMenu m; m.addAction(L("Set all changes aside …"), put)->setEnabled(free && !m_s.files.isEmpty() && !m_conflicts && !m_s.log.isEmpty()); m.addSeparator();
    for (auto &s : m_s.stashes) {
        auto *k = m.addMenu(fontMetrics().elidedText(stashName(s), Qt::ElideRight, 260).replace('&', "&&") + "\t" + humanDate(s.date)); const QString h = s.hash;
        k->addAction(L("Get back"), [this, h] { unstash(h); })->setEnabled(free && !m_conflicts); k->addAction(L("Show changes"), [this, h] { showStash(h); }); k->addSeparator(); k->addAction(L("Delete …"), [this, h] { dropStash(h); })->setEnabled(!m_busy);
    }
    m.exec(m_stash->mapToGlobal(QPoint(0, m_stash->height())));
}
void GitPanel::fileMenu(QPoint p) {
    auto *i = m_files->itemAt(p); if (!i || !(i->flags() & Qt::ItemIsSelectable)) return;
    if (!i->isSelected()) { m_files->clearSelection(); m_files->setCurrentItem(i); }
    const QStringList l = picked(); QMenu m; m.addAction(L("Show changes"), [this, l] { showFiles(l); }); m.addSeparator();
    m.addAction(L("Discard changes …"), [this, l] { discard(l); })->setEnabled(!m_busy && m_s.busy.isEmpty()); m.exec(m_files->viewport()->mapToGlobal(p));
}
void GitPanel::logMenu(QPoint p) {
    auto *i = m_log->itemAt(p); if (!i) return;
    m_log->setCurrentItem(i); const QString h = i->data(Qt::UserRole).toString(); QMenu m; m.addAction(L("Show changes"), [this, h] { showCommit(h); });
    m.addAction(L("Copy commit number"), [this, h] { QApplication::clipboard()->setText(QString::fromUtf8(Git::read(m_root, {"rev-parse", h})).trimmed()); }); m.addSeparator();
    m.addAction(L("Undo …"), [this, h] { undo(h); })->setEnabled(!m_busy && m_s.busy.isEmpty()); m.exec(m_log->viewport()->mapToGlobal(p));
}
void GitPanel::commit(const QString &m) { if (m.trimmed().isEmpty()) return;
    if (m_amend->isChecked()) {
        if (m_s.log.isEmpty() || m_busy || !m_s.busy.isEmpty()) return;
        if (!m_s.log.first().local && ask(L("Change an uploaded commit?"), L("This commit is already on the server, and others may have it. After changing it, Push asks whether to replace it there."), {L("Change anyway")}) != 0) return;
        run(L("Change commit"), {"commit", "--amend", "-m", m.trimmed()}, [this](bool ok, QString o) { if (!ok) { fail(L("%1: failed").arg(L("Change commit")), o); return; } m_msg->clear(); m_old.clear(); m_amend->setChecked(false); });
        return;
    }
    if (m_s.info.staged == 0 && !m_s.files.isEmpty() && !m_conflicts) { run(L("Stage"), {"add", "-A"}, [this, m](bool ok, QString o) { if (!ok) { fail(L("%1: failed").arg(L("Stage")), o); return; } finish(m); }); return; }
    finish(m);
}
void GitPanel::finish(const QString &m) { run("Commit", {"commit", "-m", m.trimmed()}, [this](bool ok, QString o) { if (ok) m_msg->clear(); else fail(L("%1: failed").arg("Commit"), o); }); }
void GitPanel::abortBusy() {
    if (m_s.busy.isEmpty() || ask(L("Really abort?"), L("Everything goes back to how it was. Conflicts you already solved are lost."), {L("Abort")}) != 0) return;
    run(L("Aborting"), {m_s.busy, "--abort"});
}
void GitPanel::continueBusy() { run(L("Finishing"), m_s.busy == "merge" ? QStringList{"commit", "--no-edit"} : QStringList{m_s.busy, "--continue"}); }
void GitPanel::branchMenu(QPoint p) {
    auto *i = m_branches->itemAt(p);
    if (!i || i->data(Qt::UserRole).toInt() < 0) return;
    m_branches->setCurrentItem(i);
    Branch b = *selected();
    QMenu m;
    bool free = !m_busy && m_s.busy.isEmpty();
    m.addAction(L("Switch to this branch"), [this, b] { checkout(b); })->setEnabled(free && !b.current);
    m.addAction(L("Merge into “%1”").arg(m_s.info.branch), m_merge, &QPushButton::click)->setEnabled(free && !b.current);
    if (!b.remote) { m.addSeparator(); m.addAction(L("Delete …"), [this, b] { if (ask(L("Delete branch “%1”?").arg(b.name), L("It is only deleted here, not on the server."), {L("Delete")}) == 0) deleteBranch(b.name); })->setEnabled(free && !b.current); }
    m.exec(m_branches->viewport()->mapToGlobal(p));
}
