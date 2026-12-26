#include "i18n.h"
#include "dialogs.h"
#include "gitpanel.h"
#include "dirmodel.h"
#include "settings.h"
#include "theme.h"
#include <QCheckBox>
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
    m_switch = btn(L("Switch")); m_merge = btn(L("Merge")); m_new = btn(L("New …")); m_commit = btn("Commit");
    m_all = new QCheckBox(L("All files")); auto *all = new QWidget; { auto *h = new QHBoxLayout(all); h->setContentsMargins(9, 2, 0, 0); h->addWidget(m_all); }
    m_banner = new QWidget; m_banner->setObjectName("banner"); m_banner->setAttribute(Qt::WA_StyledBackground);
    m_bannerText = new QLabel; m_bannerText->setWordWrap(true); m_bannerText->setTextFormat(Qt::PlainText);
    auto *ab = btn(L("Cancel")), *co = btn(L("Finish"));
    m_continue = co;
    auto *bl = new QVBoxLayout(m_banner); bl->setContentsMargins(10, 8, 10, 8); bl->addWidget(m_bannerText); auto *br = new QHBoxLayout; br->addStretch(); br->addWidget(ab); br->addWidget(co); bl->addLayout(br);
    m_tabs = new QTabBar; m_tabs->addTab("Branches"); m_tabs->addTab(L("Changes")); m_tabs->addTab(L("History")); m_tabs->setExpanding(true); m_tabs->setDrawBase(false);
    m_stack = new QStackedWidget;
    m_branches = plain("Branches"); m_branches->setContextMenuPolicy(Qt::CustomContextMenu); auto *files = new TickList; m_files = plain(L("Changed files"), files); m_files->setSelectionMode(QAbstractItemView::ExtendedSelection); files->tick = [this](const QList<int> &rows, bool on) { tick(rows, on); }; m_log = plain(L("History"));
    m_filter = new QLineEdit; m_filter->setPlaceholderText(L("Filter branches")); m_filter->setClearButtonEnabled(true);
    m_msg = new QPlainTextEdit; m_msg->setObjectName("msg"); m_msg->setPlaceholderText(L("Commit message (Ctrl+Enter to commit)")); m_msg->setFixedHeight(72); m_msg->setTabChangesFocus(true);
    auto page = [&](std::initializer_list<QWidget *> top, std::initializer_list<QWidget *> row) { auto *w = new QWidget; auto *l = new QVBoxLayout(w); l->setContentsMargins(0, 0, 0, 0); for (auto *x : top) l->addWidget(x); if (row.size()) { auto *h = new QHBoxLayout; for (auto *x : row) h->addWidget(x); l->addLayout(h); } m_stack->addWidget(w); };
    page({m_filter, m_branches}, {m_switch, m_merge, m_new}); page({all, m_files, m_msg}, {m_commit}); page({m_log}, {});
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
    m_root = r; m_s = {}; m_todo.clear(); m_msg->clear(); m_status->clear();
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
        if (seq == m_seq && s.root == m_root) { if (m_staging) return; m_s = std::move(s); show(); } else again = true;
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
    // Nichts angehakt: dann gilt der Commit fuer alles
    const bool all = m_s.info.staged == 0 && !m_s.files.isEmpty();
    m_commit->setText(all ? L("Commit all") : "Commit"); m_commit->setEnabled(free && (all ? !m_conflicts : m_s.info.staged > 0) && !m_msg->toPlainText().trimmed().isEmpty());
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
    m_bannerText->setText(L("%1 in progress.").arg(m_s.busy == "merge" ? "Merge" : m_s.busy == "rebase" ? "Rebase" : "Cherry-pick") + " " + (conf == 0 ? L("All conflicts are solved.") : conf == 1 ? L("1 file has conflicts: edit it, then tick it under “Changes”.") : L("%1 files have conflicts: edit them, then tick them under “Changes”.").arg(conf)));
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
    m_log->clear();
    for (auto &c : m_s.log) { auto *i = new QListWidgetItem(c.subject + "\n" + c.hash + " · " + c.author + " · " + humanDate(c.date), m_log); i->setToolTip(c.refs.isEmpty() ? c.subject : c.subject + "\n" + c.refs); }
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
    QStringList a{"push"};
    if (m_s.upstream.isEmpty()) a << "-u" << (m_s.remotes.contains("origin") ? QString("origin") : m_s.remotes.value(0)) << m_s.info.branch;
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
void GitPanel::commit(const QString &m) { if (m.trimmed().isEmpty()) return;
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
