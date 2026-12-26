#include "i18n.h"
#include "repos.h"
#include "chooser.h"
#include "dialogs.h"
#include "dirmodel.h"
#include "fileops.h"
#include "theme.h"
#include "widgets.h"
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QVBoxLayout>
Repos::Repos(QWidget *w) : QObject(w), here([] { return QString(); }), place([] { return QString(); }), known([] { return QStringList(); }), m_win(w) {}
void Repos::error(const QString &t, const QString &x) { tell(m_win, t, x, true); }
static bool ghName(const QString &n) { static const QRegularExpression re("^([A-Za-z0-9][A-Za-z0-9-]*/)?[A-Za-z0-9._-]{1,100}$"); return re.match(n).hasMatch() && !n.endsWith("/.") && n != "." && n != ".."; }
static QString ghNameFrom(QString n) { static const QRegularExpression no("[^A-Za-z0-9._-]+"); return n.replace(no, "-"); }
static Dropdown *whoSees() { auto *w = new Dropdown; w->setObjectName("who"); w->addItem(L("Private"), false); w->addItem(L("Public"), true); return w; }
void Repos::upload(const QString &root, const Git::GhRepo &r) {
    auto j = Ops::self()->start(L("Publishing “%1” on GitHub").arg(r.name), [root, r](Job &j) { const QString e = Git::ghCreate(root, r, [&j](int p) { j.percent = p; return !j.cancel; }); if (!e.isEmpty()) j.fail(r.name, e); });
    auto *once = new QObject(this); connect(Ops::self(), &Ops::finished, once, [=, this](JobPtr x) { if (x == j) { once->deleteLater(); emit published(); } });
}
void Repos::publish(const RepoState &s) {
    if (!s.ok) return;
    QDialog d(m_win); d.setObjectName("publish"); d.setWindowTitle(L("Publish to GitHub")); d.setMinimumWidth(500);
    auto *f = new QFormLayout(&d); f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *name = new QLineEdit(ghNameFrom(s.root.section('/', -1))), *about = new QLineEdit; name->setObjectName("name"); about->setObjectName("about"); about->setPlaceholderText(L("optional")); auto *who = whoSees();
    auto *info = new QLabel; info->setObjectName("dim"); info->setWordWrap(true); info->setTextFormat(Qt::PlainText); info->setMinimumHeight(QFontMetrics(m_win->font()).height() * 3); info->setAlignment(Qt::AlignTop | Qt::AlignLeft);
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
    if (d.exec() == QDialog::Accepted) upload(s.root, {name->text().trimmed(), about->text().trimmed(), who->currentData().toBool()});
}
void Repos::init(const QString &dir, const QString &link, const Git::GhRepo *hub) {
    if (!QDir().mkpath(dir)) { error(L("Could not create the folder"), dir); return; }
    QStringList a{"init", "-q"}; bool set = false; Git::read(dir, {"config", "--get", "init.defaultBranch"}, &set); if (!set) a << "--initial-branch=main";
    const bool up = hub; const Git::GhRepo h = hub ? *hub : Git::GhRepo{};
    Git::run(this, dir, a, [this, dir, link, up, h](bool ok, QString o) {
        if (!ok) { error(L("Git reported an error"), o); return; }
        if (link.isEmpty()) { emit added(dir, true); if (up) upload(dir, h); return; }
        Git::run(this, dir, {"remote", "add", "--", "origin", link}, [this, dir](bool ok, QString o) { if (!ok) error(L("Git reported an error"), o); emit added(dir, true); });
    });
}
void Repos::add() {
    QDialog d(m_win); d.setObjectName("addRepo"); d.setWindowTitle(L("Add repository")); d.setMinimumWidth(500);
    auto *f = new QFormLayout(&d); f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *kind = new Dropdown; kind->addItem(L("Clone from a link"), "clone"); kind->addItem(L("From my GitHub account"), "mine"); kind->addItem(L("Create a new one"), "new"); kind->addItem(L("Folder on this computer"), "have");
    auto *link = new QLineEdit, *dir = new QLineEdit, *name = new QLineEdit; link->setObjectName("link"); dir->setObjectName("dir"); name->setObjectName("name"); link->setClearButtonEnabled(true);
    auto *fw = new QWidget; auto *fl = new QHBoxLayout(fw); fl->setContentsMargins(0, 0, 0, 0); auto *pick = new QPushButton(L("Choose …")); pick->setAutoDefault(false); fl->addWidget(dir, 1); fl->addWidget(pick);
    auto *info = new QLabel; info->setObjectName("dim"); info->setWordWrap(true); info->setTextFormat(Qt::PlainText); info->setMinimumHeight(QFontMetrics(m_win->font()).height() * 2); info->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    auto *hub = new QCheckBox(L("Also create it on GitHub")); hub->setObjectName("hub"); auto *who = whoSees(); QString why; bool ready = false;
    auto *mine = new QWidget; auto *find = new QLineEdit; auto *box = new QListWidget; { auto *v = new QVBoxLayout(mine); v->setContentsMargins(0, 0, 0, 0); v->addWidget(find); v->addWidget(box); }
    find->setObjectName("find"); find->setPlaceholderText(L("Search")); find->setClearButtonEnabled(true); box->setObjectName("plain"); box->setFixedHeight(210); box->setFrameShape(QFrame::NoFrame); box->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); box->setTextElideMode(Qt::ElideRight); QString note; bool asked = false;
    auto *linkText = new QLabel, *dirText = new QLabel; f->addRow(L("Kind"), kind); f->addRow(mine); f->addRow(linkText, link); f->addRow(dirText, fw); f->addRow(L("Name"), name); f->addRow({}, hub); f->addRow(L("Visible to"), who); f->addRow(info);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Cancel); auto *ok = bb->addButton(L("Clone"), QDialogButtonBox::AcceptRole); f->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept); connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    const QString now = here(), local = now.isEmpty() || isRemotePath(now) ? QDir::homePath() : now; QString base = QSettings().value("repoDir").toString();
    if (!QFileInfo(base).isDir()) base = known().isEmpty() ? QDir::homePath() : known().first().section('/', 0, -2);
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
    if (m == "have") { const QString p = path(dir->text()), root = Git::findRoot(p); if (root.isEmpty()) init(p, {}); else emit added(root, true); return; }
    const QString to = target(); QSettings().setValue("repoDir", path(dir->text()));
    if (m == "new") { if (QFileInfo::exists(to + "/.git")) emit added(to, true); else if (hub->isChecked()) { const Git::GhRepo r{name->text().trimmed(), {}, who->currentData().toBool()}; init(to, {}, &r); } else init(to, l); return; }
    if (!QDir().mkpath(path(dir->text()))) { error(L("Could not create the folder"), path(dir->text())); return; }
    const QString was = place();
    auto j = Ops::self()->start(L("Cloning “%1”").arg(name->text().trimmed()), [l, to](Job &j) { const QString e = Git::clone(l, to, [&j](int p) { j.percent = p; return !j.cancel; }); if (!e.isEmpty()) j.fail(to.section('/', -1), e); });
    auto *once = new QObject(this);
    connect(Ops::self(), &Ops::finished, once, [=, this](JobPtr x) { if (x != j) return; once->deleteLater(); if (x->errors.isEmpty() && !x->cancel) emit added(to, place() == was); }); // wer inzwischen woanders ist, bleibt dort
}
