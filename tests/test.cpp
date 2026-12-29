#include "s3.h"
#include "agent.h"
#include "../src/chooser.h"
#include "../src/defaults.h"
#include "../src/portal.h"
#include "../src/quicklook.h"
#include "../src/player.h"
#include <QCheckBox>
#include <QElapsedTimer>
#include <QClipboard>
#include <QImageReader>
#include <QPdfWriter>
#include <QPainter>
#include "../src/widgets.h"
#include <QComboBox>
#include <QFontComboBox>
#include <QAbstractItemView>
#include "../src/dialogs.h"
#include <QLabel>
#include "db.h"
#include <QHeaderView>
#include <QPushButton>
#include <QLocalSocket>
#include <QJsonArray>
#include <QJsonObject>
#include <QScrollBar>
// Laeuft komplett in einem Wegwerf-Ordner; HOME und XDG_* werden umgebogen.
#include "../src/fileops.h"
#include "../src/git.h"
#include "../src/mainwindow.h"
#include "../src/pane.h"
#include "../src/dbview.h"
#include "../src/preview.h"
#include "../src/remote.h"
#include "../src/diffview.h"
#include "../src/gitpanel.h"
#include "../src/i18n.h"
#include "../src/settings.h"
#include "../src/settingsdialog.h"
#include "../src/tags.h"
#include "../src/theme.h"
#include "../src/updater.h"
#include "../src/branding.h"
#include <QFormLayout>
#include <QProxyStyle>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTextBrowser>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QLibrary>
#include <QtTest>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QTabBar>
#include <QAction>
#include <QInputDialog>
#include <QTranslator>
#include <QLibraryInfo>
#include <sys/stat.h>
#include <unistd.h>
static void put(const QString &p, const QByteArray &d) { QDir().mkpath(QFileInfo(p).path()); QFile f(p); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(d); }
static QByteArray get(const QString &p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<fehlt>"); }
class T : public QObject {
    Q_OBJECT
    QString r;
    QStringList errs;
    void waitOps() { QTRY_VERIFY_WITH_TIMEOUT(Ops::self()->active().isEmpty(), 20000); }
    static QStringList ls(const QString &d) { return QDir(d).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name); }
    // Spaltenliste fuer KI-Agenten: lesbare Namen und Fremdschluessel
    void columnsOf(DbConfig c, const QString &pw = {}) {
        c.name = "Refs"; c.db = "refs"; c.agent = true; const auto old = Db::load(); Db::save({c}); if (!pw.isEmpty()) Db::remember(c, pw); auto *S = Settings::self(); S->set("agent", true); S->set("agentDb", true); QString a, b;
        Agent::self()->call("describe_table", {{"database", "Refs"}, {"table", "a"}}, [&](QString t, bool) { a = t; }, nullptr); Agent::self()->call("describe_table", {{"database", "Refs"}, {"table", "b"}}, [&](QString t, bool) { b = t; }, nullptr);
        QTRY_VERIFY(!a.isEmpty() && !b.isEmpty()); QVERIFY2(a.contains(R"("columns":["name","type","primary_key","default","required","references"])"), qPrintable(a)); QVERIFY2(b.contains("\"a.id\"") && !a.contains("a.id"), qPrintable(b)); S->set("agent", false); Db::save(old);
    }
private slots:
    void initTestCase() { connect(Ops::self(), &Ops::finished, this, [this](JobPtr j) { errs = j->errors; }); }
    void init() { static int n = 0; r = QDir::homePath() + "/t" + QString::number(++n); QDir().mkpath(r); errs.clear(); Ops::self()->onConflict = nullptr; Ops::self()->onPassword = nullptr; }

    void sortAndLoad() {
        for (auto n : {"b10.txt", "b2.txt", "A.txt", ".geheim"}) put(r + '/' + n, "x");
        QDir().mkpath(r + "/zz"); QFile::link("/nirgends", r + "/tot");
        auto c = std::make_shared<std::atomic<bool>>(false);
        QStringList n; for (auto &e : loadDir(r, false, ColName, Qt::AscendingOrder, c).entries) n << e.name;
        QCOMPARE(n, QStringList({"zz", "A.txt", "b2.txt", "b10.txt", "tot"}));
        QCOMPARE(loadDir(r, true, ColName, Qt::AscendingOrder, c).entries.size(), 6);
        QVERIFY(!loadDir(r + "/nix", false, 0, Qt::AscendingOrder, c).error.isEmpty());
    }
    void copyKeepsEverything() {
        QByteArray big(3'000'000, 'q');
        put(r + "/a/x/big", big); put(r + "/a/s.sh", "#!"); chmod((r + "/a/s.sh").toUtf8(), 0755); QFile::link("s.sh", r + "/a/l");
        Tags::write(r + "/a/s.sh", {"Red"}); QDir().mkpath(r + "/b");
        Ops::self()->transfer({r + "/a"}, r + "/b", false); waitOps();
        QVERIFY2(errs.isEmpty(), qPrintable(errs.join(';')));
        QCOMPARE(get(r + "/b/a/x/big"), big); QVERIFY(QFileInfo(r + "/b/a/s.sh").isExecutable()); QVERIFY(QFileInfo(r + "/b/a/l").isSymLink());
        QCOMPARE(Tags::read((r + "/b/a/s.sh").toUtf8()), QStringList{"Red"}); QCOMPARE(get(r + "/a/x/big"), big);
    }
    void conflicts() {
        put(r + "/a.txt", "neu"); put(r + "/z/a.txt", "alt");
        auto with = [&](Conflict c, bool mv = false) { Ops::self()->onConflict = [c](auto, bool *) { return c; }; Ops::self()->transfer({r + "/a.txt"}, r + "/z", mv); waitOps(); };
        with(Conflict::Skip); QCOMPARE(get(r + "/z/a.txt"), "alt");
        with(Conflict::Abort); QCOMPARE(get(r + "/z/a.txt"), "alt");
        with(Conflict::KeepBoth); QCOMPARE(get(r + "/z/a.txt"), "alt"); QCOMPARE(get(r + "/z/a Kopie.txt"), "neu");
        with(Conflict::Replace, true); QCOMPARE(get(r + "/z/a.txt"), "neu"); QVERIFY(!QFile::exists(r + "/a.txt"));
        QCOMPARE(ls(r + "/z"), QStringList({"a Kopie.txt", "a.txt"}));
        QCOMPARE(get(QDir::homePath() + "/.local/share/Trash/files/a.txt"), "alt");
    }
    // Ohne Papierkorb wird die alte Version nur nach einer zweiten Rueckfrage geloescht
    void replaceWithoutTrash() {
        const QString dir = r + "/z"; const QByteArray info = (QDir::homePath() + "/.local/share/Trash").toUtf8(); // unlesbarer Papierkorb
        put(r + "/a.txt", "neu"); put(r + "/b.txt", "neu"); put(dir + "/probe", "x"); QVERIFY(QFile::moveToTrash(dir + "/probe"));
        struct Lock { QByteArray d; Lock(QByteArray x) : d(x) { chmod(d, 0); } ~Lock() { chmod(d, 0700); } } lock(info);
        put(dir + "/probe", "x"); QVERIFY(!QFile::moveToTrash(dir + "/probe")); QFile::remove(dir + "/probe");
        int asked = 0; bool forAll = false; auto *o = Ops::self(); o->onConflict = [](auto, bool *all) { *all = true; return Conflict::Replace; };
        auto with = [&](Conflict c) { asked = 0; put(dir + "/a.txt", "alt"); put(dir + "/b.txt", "alt"); o->onNoTrash = [&, c](auto, bool *all) { ++asked; *all = forAll; return c; }; o->transfer({r + "/a.txt", r + "/b.txt"}, dir, false); waitOps(); };
        with(Conflict::Skip); QCOMPARE(asked, 2); QCOMPARE(get(dir + "/a.txt"), "alt"); QCOMPARE(get(dir + "/b.txt"), "alt");
        with(Conflict::Abort); QCOMPARE(asked, 1); QCOMPARE(get(dir + "/a.txt"), "alt"); QCOMPARE(get(dir + "/b.txt"), "alt");
        with(Conflict::KeepBoth); QCOMPARE(get(dir + "/a.txt"), "alt"); QCOMPARE(get(dir + "/a Kopie.txt"), "neu");
        forAll = true; with(Conflict::Replace); QCOMPARE(asked, 1); QCOMPARE(get(dir + "/a.txt"), "neu"); QCOMPARE(get(dir + "/b.txt"), "neu"); QVERIFY(errs.isEmpty());
        QCOMPARE(ls(dir), QStringList({"a Kopie.txt", "a.txt", "b Kopie.txt", "b.txt"})); o->onNoTrash = nullptr;
    }
    void noSelfNesting() {
        put(r + "/a/f", "1"); QDir().mkpath(r + "/a/b"); QFile::link(r + "/a/b", r + "/link");
        for (bool mv : {false, true}) for (auto d : {"/a", "/a/b", "/link"}) { Ops::self()->transfer({r + "/a"}, r + d, mv); waitOps(); QCOMPARE(errs.size(), 1); QCOMPARE(get(r + "/a/f"), "1"); }
        // Quelle liegt im Ordner, der ersetzt wuerde
        put(r + "/p/p/f", "2"); Ops::self()->onConflict = [](auto, bool *) { return Conflict::Replace; };
        Ops::self()->transfer({r + "/p/p"}, r, true); waitOps(); QCOMPARE(get(r + "/p/p/f"), "2");
    }
    void moveAcrossDisks() {
        QString shm = "/dev/shm/snuffle-test-" + QString::number(getpid());
        put(r + "/m/f", "inhalt"); QDir().mkpath(shm);
        Ops::self()->transfer({r + "/m"}, shm, true); waitOps();
        QByteArray g = get(shm + "/m/f"); bool gone = !QFile::exists(r + "/m");
        QDir(shm).removeRecursively();
        QCOMPARE(g, "inhalt"); QVERIFY(gone);
    }
    void renameNeverOverwrites() {
        put(r + "/a", "1"); put(r + "/b", "2");
        Ops::self()->rename(r + "/a", "b"); waitOps(); QCOMPARE(errs.size(), 1); QCOMPARE(get(r + "/b"), "2"); QCOMPARE(get(r + "/a"), "1");
        Ops::self()->rename(r + "/a", "../c"); waitOps(); QCOMPARE(errs.size(), 1);
        Ops::self()->rename(r + "/a", "ä ö"); waitOps(); QCOMPARE(get(r + "/ä ö"), "1");
    }
    void removeKeepsLinkTargets() {
        put(r + "/echt/f", "1"); QDir().mkpath(r + "/weg"); QFile::link(r + "/echt", r + "/weg/link");
        Ops::self()->remove({r + "/weg"}); waitOps(); QVERIFY(!QFile::exists(r + "/weg")); QCOMPARE(get(r + "/echt/f"), "1");
    }
    void zipRoundtrip() {
        put(r + "/Größe/ü.txt", "hallo"); put(r + "/Größe/leer", ""); QDir().mkpath(r + "/Größe/d");
        Ops::self()->zip({r + "/Größe"}, r); waitOps(); QVERIFY2(errs.isEmpty(), qPrintable(errs.join(';')));
        QCOMPARE(QProcess::execute("unzip", {"-tq", r + "/Größe.zip"}), 0);
        QString e; QCOMPARE(listArchive(r + "/Größe.zip", 100, &e).size(), 4);
        Ops::self()->unzip({r + "/Größe.zip"}, r); waitOps(); QVERIFY2(errs.isEmpty(), qPrintable(errs.join(';')));
        QCOMPARE(get(r + "/Größe Kopie/ü.txt"), "hallo"); QVERIFY(QFileInfo(r + "/Größe Kopie/d").isDir());
        QCOMPARE(ls(r), QStringList({"Größe", "Größe Kopie", "Größe.zip"}));
    }
    void zipPassword() {
        put(r + "/s/geheim.txt", "psst"); QProcess p; p.setWorkingDirectory(r + "/s"); p.start("7z", {"a", "-pabc", "-tzip", r + "/s.zip", "geheim.txt"}); p.waitForFinished();
        Ops::self()->onPassword = [](auto) { return "abc"; }; Ops::self()->unzip({r + "/s.zip"}, r); waitOps();
        QVERIFY2(errs.isEmpty(), qPrintable(errs.join(';'))); QCOMPARE(get(r + "/geheim.txt"), "psst");
        Ops::self()->onPassword = [](auto) { return QString(); }; QDir().mkpath(r + "/o"); Ops::self()->unzip({r + "/s.zip"}, r + "/o"); waitOps();
        QCOMPARE(errs.size(), 1); QCOMPARE(ls(r + "/o"), QStringList());
    }
    void evilZip() {
        QDir().mkpath(r + "/in");
        put(r + "/mk.py", "import zipfile,sys\nz=zipfile.ZipFile(sys.argv[1],'w');z.writestr('../boese.txt','x');z.close()\n"
            "z=zipfile.ZipFile(sys.argv[2],'w');i=zipfile.ZipInfo('l');i.create_system=3;i.external_attr=0o120777<<16;z.writestr(i,sys.argv[3]);z.writestr('l/boese.txt','x');z.close()\n");
        QCOMPARE(QProcess::execute("python3", {"-I", r + "/mk.py", r + "/1.zip", r + "/2.zip", r}), 0);
        for (auto z : {"/1.zip", "/2.zip"}) { Ops::self()->unzip({r + z}, r + "/in"); waitOps(); QCOMPARE(errs.size(), 1); }
        QVERIFY(!QFile::exists(r + "/boese.txt")); QCOMPARE(ls(r + "/in"), QStringList());
    }
    void cancelLeavesNothing() {
        QDir().mkpath(r + "/z"); for (int i = 0; i < 3000; ++i) put(r + "/v/" + QString::number(i), "x");
        auto j = Ops::self()->start("x", [](Job &) {}); waitOps();
        Ops::self()->transfer({r + "/v"}, r + "/z", false); Ops::self()->active().first()->cancel = true; waitOps();
        QCOMPARE(ls(r + "/z"), QStringList()); QCOMPARE(ls(r + "/v").size(), 3000);
    }
    void gitStatus() {
        auto g = [&](QStringList a) { QCOMPARE(QProcess::execute("git", QStringList{"-C", r, "-c", "user.name=t", "-c", "user.email=t@t"} + a), 0); };
        g({"init", "-q", "-b", "main"}); put(r + "/sub/a", "1"); put(r + "/b", "1"); g({"add", "."}); g({"commit", "-qm", "x"});
        put(r + "/sub/a", "2"); put(r + "/neu", "1"); put(r + "/c", "1"); g({"add", "c"});
        GitInfo i; bool done = false; Git::status(this, r, [&](GitInfo x) { i = x; done = true; }); QTRY_VERIFY(done);
        QCOMPARE(i.branch, "main"); QCOMPARE(i.staged, 1); QCOMPARE(i.status, (QHash<QString, char>{{"sub", 'M'}, {"sub/a", 'M'}, {"neu", '?'}, {"c", 'A'}}));
        done = false; Git::status(this, r + "/sub", [&](GitInfo x) { i = x; done = true; }); QTRY_VERIFY(done); QCOMPARE(i.status.value("a"), 'M');
        QCOMPARE(Git::scan(r, 1), QStringList{r});
    }
    void expandFolders() {
        put(r + "/x/a/tief/z.txt", "1"); put(r + "/x/a/y.txt", "1"); put(r + "/x/b.txt", "1");
        MainWindow w(r + "/x"); w.resize(1200, 700); w.show(); auto *p = w.left(); auto *m = p->model(); auto *v = p->view(); QTRY_COMPARE(m->rowCount(), 2); p->focusView();
        QTest::keyClick(v, Qt::Key_Right); QTRY_COMPARE(m->rowCount(), 4); QCOMPARE(m->at(1).name, "tief"); QCOMPARE(m->at(1).depth, 1); QVERIFY(m->at(0).open);
        QTest::keyClick(v, Qt::Key_Down); QTest::keyClick(v, Qt::Key_Right); QTRY_COMPARE(m->rowCount(), 5); QCOMPARE(m->at(2).depth, 2);
        put(r + "/x/a/neu.txt", "1"); QTRY_COMPARE(m->rowCount(), 6); QCOMPARE(p->current()->name, "tief"); // Neuladen behaelt alles offen
        p->select(r + "/x/a/y.txt"); QCOMPARE(p->selectedPaths(), QStringList{r + "/x/a/y.txt"});
        QTest::keyClick(v, Qt::Key_Left); QCOMPARE(p->current()->name, "a"); QTest::keyClick(v, Qt::Key_Left); QTRY_COMPARE(m->rowCount(), 2);
        QRect c = v->visualRect(m->index(0, 0)); QTest::mouseClick(v->viewport(), Qt::LeftButton, {}, QPoint(c.x() + 17, c.center().y())); QTRY_COMPARE(m->rowCount(), 5);
        // Umbenennen in einem aufgeklappten Ordner
        p->select(r + "/x/a/y.txt"); QTest::keyClick(v, Qt::Key_F2); QTRY_VERIFY(v->findChild<QLineEdit *>()); auto *e = v->findChild<QLineEdit *>(); QTRY_COMPARE(e->selectedText(), "y"); QTest::keyClicks(e, "q"); QTest::keyClick(e, Qt::Key_Return);
        QTRY_VERIFY(QFile::exists(r + "/x/a/q.txt")); QTRY_COMPARE(p->selectedPaths(), QStringList{r + "/x/a/q.txt"});
    }
    void settings() {
        auto *S = Settings::self(); QSet<QString> k; for (auto &p : Settings::prefs()) { QVERIFY2(!k.contains(p.key), qPrintable(p.key)); k << p.key; }
        for (auto n : {"b.txt", "A.txt", ".h", "z/i"}) put(r + '/' + n, "12345678901");
        MainWindow w(r); w.resize(1400, 700); w.show(); auto *p = w.left(); auto *m = p->model(); QTRY_COMPARE(m->rowCount(), 3);
        S->set("hidden", true); QTRY_COMPARE(m->rowCount(), 4); S->set("hidden", false); QTRY_COMPARE(m->rowCount(), 3);
        S->set("foldersFirst", false); QTRY_COMPARE(m->at(0).name, "A.txt"); S->set("foldersFirst", true); QTRY_COMPARE(m->at(0).name, "z");
        S->set("rowHeight", 40); QTRY_COMPARE(p->view()->visualRect(m->index(1, 0)).height(), 40); S->set("rowHeight", 24);
        S->set("sizeUnit", "bytes"); QCOMPARE(humanSize(1234567), "1.234.567 B"); S->set("sizeUnit", "bin"); QCOMPARE(humanSize(1048576), "1,0 MiB"); S->set("sizeUnit", "dec"); QCOMPARE(humanSize(1500000), "1,5 MB");
        S->set("extensions", false); QCOMPARE(shownName(m->at(1)), "A"); S->set("extensions", true);
        p->focusView(); S->set("typing", "jump"); QTest::keyClicks(p->view(), "b"); QCOMPARE(p->current()->name, "b.txt"); QCOMPARE(m->rowCount(), 3); S->set("typing", "filter");
        S->set("arrowKeys", "navigate"); p->select("z"); QTest::keyClick(p->view(), Qt::Key_Right); QTRY_COMPARE(p->loc(), r + "/z"); QTest::keyClick(p->view(), Qt::Key_Left); QTRY_COMPARE(p->loc(), r); S->set("arrowKeys", "expand");
        // Standard: eine Haelfte; Stil wechselt Pfadleiste und Farben im laufenden Fenster
        QVERIFY(w.right()->isHidden()); S->set("startSplit", "on"); { MainWindow x(r); QVERIFY(!x.right()->isHidden()); } S->set("startSplit", "off");
        auto above = [&] { return p->pathBar()->mapTo(p, QPoint()).y() < p->view()->mapTo(p, QPoint()).y(); };
        QVERIFY(!above()); QColor blue = Theme::get().accent; S->set("look", "flat"); QTRY_VERIFY(above()); QVERIFY(Theme::get().flat && Theme::get().accent != blue); S->set("accent", "#0a7aff"); QCOMPARE(Theme::get().accent, blue); S->set("accent", "auto"); S->set("look", "mac"); QTRY_VERIFY(!above()); QCOMPARE(Theme::get().accent, blue);
        // Jeden Regler einmal bewegen: nichts darf abstuerzen
        for (auto &q : Settings::prefs()) { if (q.type == Pref::Bool) S->set(q.key, !q.def.toBool()); else if (q.type == Pref::Int || q.type == Pref::Real) { S->set(q.key, q.min); S->set(q.key, q.max); } else if (q.type == Pref::Choice) for (auto &c : q.choices) S->set(q.key, c.first); QCoreApplication::processEvents(); }
        QCOMPARE(QSettings().value("altRows").toBool(), false);
        auto *d = w.showSettings("Keyboard"); QTest::qWait(50);
        for (auto x : {"General", "Default app", "Appearance", "List", "Sidebar", "Keyboard", "Preview", "Search", "Git", "Databases", "AI agents", "Context menu", "Updates"}) { d->showPage(x); S->resetPage(x); }
        for (auto &q : Settings::prefs()) if (q.key != "language" && !q.page.isEmpty()) QCOMPARE(S->value(q.key), q.def);
        // Kuerzel aendern wirkt
        QSettings().setValue("keys/mkdir", "Ctrl+J"); SettingsDialog::loadShortcuts({{"mkdir", w.action("mkdir")}}); QCOMPARE(w.action("mkdir")->shortcut(), QKeySequence("Ctrl+J"));
        QSettings().remove("keys"); SettingsDialog::loadShortcuts({{"mkdir", w.action("mkdir")}}); QCOMPARE(w.action("mkdir")->shortcut(), QKeySequence("F7"));
        S->set("theme", "dark");
    }
    // Repository klonen, anlegen und aufnehmen ueber das Fenster
    void gitAdd() {
        for (auto [in, out] : {std::pair{"https://github.com/a/b", "https://github.com/a/b"}, {"git clone https://github.com/a/b.git", "https://github.com/a/b.git"}, {"github.com/a/b/", "https://github.com/a/b"}, {"https://github.com/a/b/tree/main/src?x=1#y", "https://github.com/a/b"}, {"https://gitlab.com/g/u/p/-/issues", "https://gitlab.com/g/u/p"}, {" git@github.com:a/b.git ", "git@github.com:a/b.git"}, {"ssh://git@h:22/x.git", "ssh://git@h:22/x.git"},
            {"", ""}, {"hallo", ""}, {"--upload-pack=x", ""}, {"-x@h:y", ""}, {"ext::sh -c x", ""}, {"https://github.com/a", ""}, {"/gibt/es/nicht", ""}, {"https://a.de/x y", ""}}) QCOMPARE(Git::link(in), out);
        QCOMPARE(Git::nameOf("https://github.com/a/b.git"), "b"); QCOMPARE(Git::nameOf("git@h:c.git"), "c"); QCOMPARE(Git::nameOf("/x/d/.git"), "d");
        put(QDir::homePath() + "/.gitconfig", "[user]\nname=T\nemail=t@t\n"); qputenv("GIT_CONFIG_GLOBAL", (QDir::homePath() + "/.gitconfig").toUtf8()); if (!qEnvironmentVariableIsSet("SNUFFLE_UI")) QApplication::clipboard()->clear();
        auto g = [&](const QString &d, QStringList a) { QProcess p; p.start("git", QStringList{"-C", r + '/' + d} + a); p.waitForFinished(); return QString::fromUtf8(p.readAllStandardOutput()).trimmed(); };
        g("", {"init", "-q", "-b", "main", "quelle"}); put(r + "/quelle/f.txt", "1"); g("quelle", {"add", "."}); g("quelle", {"commit", "-qm", "eins"}); QDir().mkpath(r + "/ziel"); put(r + "/ziel/voll/x", "x"); g("", {"init", "-q", "--bare", "-b", "main", "leer.git"});
        Settings::self()->set("gitScanRoot", r + "/leer"); QDir().mkpath(r + "/leer"); MainWindow w(r); w.resize(1200, 760); w.show(); auto *sb = w.sidebar(); QTRY_COMPARE(sb->findItems("Hinzufügen …", Qt::MatchExactly).size(), 2); QTest::qWait(600);
        auto repo = [&](const QString &n) { for (auto *i : sb->findItems(n, Qt::MatchExactly)) if (i->data(Qt::UserRole + 1) == "git") return true; return false; };
        QString text; bool okOn = false; auto form = [&](int kind, const QString &link, const QString &dir, const QString &name, bool go, const char *pic = nullptr) {
            QTimer::singleShot(50, &w, [&, kind, link, dir, name, go, pic] { auto *d = qobject_cast<QDialog *>(qApp->activeModalWidget()); if (!d || d->objectName() != "addRepo") { text = "kein Fenster"; return; }
                d->findChild<QComboBox *>()->setCurrentIndex(kind); auto set = [&](const char *n, const QString &t) { if (auto *e = d->findChild<QLineEdit *>(n); !t.isNull()) e->setText(t); }; set("link", link); set("dir", dir); set("name", name);
                text = d->findChild<QLabel *>("dim")->text(); auto *ok = d->findChild<QDialogButtonBox *>()->buttons().value(0); for (auto *b : d->findChild<QDialogButtonBox *>()->buttons()) if (d->findChild<QDialogButtonBox *>()->buttonRole(b) == QDialogButtonBox::AcceptRole) ok = b; okOn = ok->isEnabled();
                if (pic && !qEnvironmentVariableIsEmpty("SNUFFLE_SHOTS")) { QTest::qWait(150); d->grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + '/' + pic); } if (go && okOn) ok->click(); else d->reject(); });
            w.action("addrepo")->trigger(); };
        form(0, "", r + "/ziel", {}, false, "repo-klonen.png"); QVERIFY(!okOn); form(0, "quatsch", r + "/ziel", {}, false); QVERIFY(!okOn);
        form(0, r + "/quelle", r + "/ziel", "voll", false, "repo-voll.png"); QVERIFY(!okOn); QVERIFY(text.contains("nicht leer")); form(0, r + "/quelle", r + "/ziel", "../x", false); QVERIFY(!okOn);
        form(0, r + "/quelle", r + "/ziel", {}, true); QVERIFY(okOn); waitOps(); QTRY_COMPARE(w.left()->loc(), r + "/ziel/quelle"); QCOMPARE(get(r + "/ziel/quelle/f.txt"), "1"); QVERIFY(repo("quelle")); QTRY_COMPARE(w.gitPanel()->state().info.branch, "main");
        // Neu, mit leerem Repository als Ziel: der erste Push geht
        form(2, r + "/leer.git", r + "/ziel", "neu", true, "repo-neu.png"); QTRY_COMPARE(w.left()->loc(), r + "/ziel/neu"); QVERIFY(repo("neu")); QCOMPARE(g("ziel/neu", {"remote", "get-url", "origin"}), r + "/leer.git"); QCOMPARE(g("ziel/neu", {"symbolic-ref", "--short", "HEAD"}), "main");
        put(r + "/ziel/neu/a", "1"); g("ziel/neu", {"add", "."}); g("ziel/neu", {"commit", "-qm", "erster"}); w.gitPanel()->refresh(); QTRY_COMPARE(w.gitPanel()->state().log.size(), 1); QTRY_VERIFY(!w.gitPanel()->busy()); w.gitPanel()->push(); QTRY_COMPARE(g("leer.git", {"rev-parse", "main"}), g("ziel/neu", {"rev-parse", "main"}));
        // Vorhandener Ordner: ein Unterordner findet das Repository, ein normaler Ordner wird eins und behaelt seine Dateien
        QDir().mkpath(r + "/quelle/unter"); form(3, {}, r + "/quelle/unter", {}, true); QTRY_COMPARE(w.left()->loc(), r + "/quelle"); form(3, {}, r + "/ziel/voll", {}, true, "repo-ordner.png"); QTRY_COMPARE(w.left()->loc(), r + "/ziel/voll"); QCOMPARE(get(r + "/ziel/voll/x"), "x"); QVERIFY(QFile::exists(r + "/ziel/voll/.git")); QVERIFY(repo("voll"));
        form(3, {}, r + "/nix", {}, false); QVERIFY(!okOn);
        // Fehler werden gezeigt und lassen nichts liegen
        QString said; QTimer t; connect(&t, &QTimer::timeout, &w, [&] { if (auto *a = qobject_cast<Alert *>(qApp->activeModalWidget())) { for (auto *l : a->findChildren<QLabel *>()) said += l->text(); a->reject(); } }); t.start(50);
        QDir().mkpath(r + "/keins"); form(0, r + "/keins", r + "/ziel", "kaputt", true); QTRY_VERIFY(!said.isEmpty()); QVERIFY2(said.contains("fatal: "), qPrintable(said)); QVERIFY(!QFile::exists(r + "/ziel/kaputt")); QVERIFY(!repo("kaputt")); QCOMPARE(w.left()->loc(), r + "/ziel/voll");
        // Abbrechen raeumt auf
        QVERIFY(Git::clone(r + "/quelle", r + "/ziel/ab", [](int) { return false; }).isEmpty()); QVERIFY(!QFile::exists(r + "/ziel/ab") || QFile::exists(r + "/ziel/ab/f.txt"));
        // Bleibt nach einem Neustart in der Liste, auch ausserhalb der Suche
        { MainWindow w2(r); w2.show(); QTRY_VERIFY(!w2.sidebar()->findItems("voll", Qt::MatchExactly).isEmpty()); } if (!qEnvironmentVariableIsEmpty("SNUFFLE_SHOTS")) w.grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + "/repo-liste.png");
    }
    // Auf GitHub anlegen, mit einem nachgemachten gh: das echte wird nie aufgerufen
    void gitPublish() {
        put(QDir::homePath() + "/.gitconfig", "[user]\nname=T\nemail=t@t\n"); qputenv("GIT_CONFIG_GLOBAL", (QDir::homePath() + "/.gitconfig").toUtf8()); if (!qEnvironmentVariableIsSet("SNUFFLE_UI")) QApplication::clipboard()->clear();
        put(r + "/bin/gh", ("#!/bin/sh\ncd '" + r + "'\necho \"$*\" >> gh.log\n[ \"$1\" = auth ] && { [ -e angemeldet ]; exit; }\n[ \"$1\" = config ] && { echo https; exit; }\n[ \"$1\" = api ] && { cat liste; exit; }\n[ -e belegt ] && { echo 'GraphQL: Name already exists on this account (createRepository)' >&2; exit 1; }\ngit init -q --bare -b main \"hub/$3.git\" && git -C \"$6\" remote add origin \"$PWD/hub/$3.git\"\n").toUtf8()); chmod((r + "/bin/gh").toUtf8(), 0755);
        const QByteArray path = qgetenv("PATH"); qputenv("PATH", (r + "/bin:").toUtf8() + path); auto back = qScopeGuard([&] { qputenv("PATH", path); }); QCOMPARE(QStandardPaths::findExecutable("gh"), r + "/bin/gh");
        auto g = [&](const QString &d, QStringList a) { QProcess p; p.start("git", QStringList{"-C", r + '/' + d} + a); p.waitForFinished(); return QString::fromUtf8(p.readAllStandardOutput()).trimmed(); };
        g("", {"init", "-q", "-b", "main", "Mein Projekt"}); put(r + "/Mein Projekt/a", "1"); g("Mein Projekt", {"add", "."}); g("Mein Projekt", {"commit", "-qm", "eins"}); put(r + "/Mein Projekt/b", "2");
        QDir().mkpath(r + "/leer"); Settings::self()->set("gitScanRoot", r + "/leer"); MainWindow w(r + "/Mein Projekt"); w.resize(1200, 760); w.show(); w.showPanel(1); auto *p = w.gitPanel(); QTRY_COMPARE(p->state().log.size(), 1);
        QPushButton *b = nullptr; for (auto *x : p->findChildren<QPushButton *>()) if (x->text() == L("Publish to GitHub …")) b = x; QVERIFY(b && b->isVisibleTo(p) && b->isEnabled());
        QString text; bool okOn = false; auto form = [&](const char *which, std::function<void(QDialog *)> fill, bool go, const char *pic) {
            QTimer::singleShot(0, &w, [&, which, fill, go, pic] { QDialog *d = nullptr; for (int i = 0; i < 100 && !d; ++i) { d = qobject_cast<QDialog *>(qApp->activeModalWidget()); QTest::qWait(10); } if (!d || d->objectName() != which) { text = "kein Fenster"; if (d) d->reject(); return; }
                if (fill) fill(d); QTest::qWait(300); text = d->findChild<QLabel *>("dim")->text(); QAbstractButton *ok = nullptr; auto *bb = d->findChild<QDialogButtonBox *>(); for (auto *x : bb->buttons()) if (bb->buttonRole(x) == QDialogButtonBox::AcceptRole) ok = x; okOn = ok->isEnabled();
                if (!qEnvironmentVariableIsEmpty("SNUFFLE_SHOTS")) d->grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + '/' + pic); if (go && okOn) ok->click(); else d->reject(); }); };
        form("publish", {}, true, "hub-anmelden.png"); b->click(); QVERIFY(!okOn); QVERIFY(text.contains("gh auth login")); QVERIFY(!QFile::exists(r + "/hub"));
        put(r + "/angemeldet", ""); form("publish", [](QDialog *d) { d->findChild<QLineEdit *>("name")->setText("schön"); }, true, "hub-name.png"); b->click(); QVERIFY(!okOn); QVERIFY(!QFile::exists(r + "/hub"));
        // Fehler von GitHub wird gezeigt
        QString said; QTimer t; connect(&t, &QTimer::timeout, &w, [&] { if (auto *a = qobject_cast<Alert *>(qApp->activeModalWidget())) { for (auto *l : a->findChildren<QLabel *>()) said += l->text(); a->reject(); } }); t.start(50);
        put(r + "/belegt", ""); form("publish", {}, true, "hub-privat.png"); b->click(); QVERIFY(okOn); QTRY_VERIFY(said.contains("already")); QCOMPARE(g("Mein Projekt", {"remote"}), ""); QFile::remove(r + "/belegt"); said.clear();
        // Privat ist voreingestellt; nur Commits gehen hoch
        QFile::remove(r + "/gh.log"); form("publish", [](QDialog *d) { d->findChild<QLineEdit *>("about")->setText("--public"); }, true, "hub-privat.png"); b->click(); waitOps(); QTRY_COMPARE(p->state().upstream, "origin/main"); QVERIFY(said.isEmpty());
        QVERIFY2(get(r + "/gh.log").contains("repo create Mein-Projekt --private --source " + (r + "/Mein Projekt").toUtf8() + " --remote origin --description=--public"), get(r + "/gh.log")); QCOMPARE(g("hub/Mein-Projekt.git", {"rev-parse", "main"}), g("Mein Projekt", {"rev-parse", "main"})); QCOMPARE(g("hub/Mein-Projekt.git", {"ls-tree", "--name-only", "main"}), "a"); QVERIFY(!b->isVisibleTo(p));
        // Beim Neuanlegen gleich mit, oeffentlich
        auto neu = [&](QDialog *d) { d->findChild<QComboBox *>()->setCurrentIndex(2); d->findChild<QLineEdit *>("dir")->setText(r); d->findChild<QLineEdit *>("name")->setText("frisch"); d->findChild<QCheckBox *>("hub")->setChecked(true); d->findChild<QLineEdit *>("dir")->setText(r); d->findChild<QComboBox *>("who")->setCurrentIndex(1); };
        form("addRepo", neu, true, "hub-neu.png"); w.action("addrepo")->trigger(); QVERIFY(okOn); QTRY_COMPARE(w.left()->loc(), r + "/frisch"); waitOps(); QVERIFY(get(r + "/gh.log").contains("repo create frisch --public")); QTRY_COMPARE(p->state().remotes, QStringList{"origin"}); QVERIFY(said.isEmpty());
        // Ohne Haken geht nichts zu GitHub
        QFile::remove(r + "/gh.log"); form("addRepo", [&](QDialog *d) { neu(d); d->findChild<QCheckBox *>("hub")->setChecked(false); d->findChild<QLineEdit *>("name")->setText("lokal"); }, true, "hub-ohne.png"); w.action("addrepo")->trigger(); QTRY_COMPARE(w.left()->loc(), r + "/lokal"); QTest::qWait(200); QVERIFY(!get(r + "/gh.log").contains("create"));
        // Aus der Liste des Kontos klonen, mit Suche in Name und Beschreibung
        put(r + "/liste", ("{\"n\":\"ich/anderes\",\"d\":null,\"p\":false,\"s\":\"x\",\"h\":\"/nix/anderes.git\"}\n{\"n\":\"ich/Mein-Projekt\",\"d\":\"Ein Testprojekt\",\"p\":true,\"s\":\"x\",\"h\":\"" + r + "/hub/Mein-Projekt.git\"}\n").toUtf8()); QDir().mkpath(r + "/geholt");
        form("addRepo", [&](QDialog *d) { d->findChild<QComboBox *>()->setCurrentIndex(1); d->findChild<QLineEdit *>("dir")->setText(r + "/geholt"); auto *l = d->findChild<QListWidget *>("plain"); QTRY_COMPARE(l->count(), 2); QCOMPARE(d->findChild<QLineEdit *>("name")->text(), "anderes"); if (!qEnvironmentVariableIsEmpty("SNUFFLE_SHOTS")) d->grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + "/hub-liste.png"); d->findChild<QLineEdit *>("find")->setText("testproj"); QVERIFY(l->item(0)->isHidden()); }, true, "hub-suche.png");
        w.action("addrepo")->trigger(); QVERIFY(okOn); waitOps(); QTRY_COMPARE(w.left()->loc(), r + "/geholt/Mein-Projekt"); QCOMPARE(get(r + "/geholt/Mein-Projekt/a"), "1"); QVERIFY(said.isEmpty());
        w.left()->go(r + "/lokal"); QTRY_COMPARE(p->state().info.root, r + "/lokal");
        QTRY_VERIFY(b->isVisibleTo(p)); if (!qEnvironmentVariableIsEmpty("SNUFFLE_SHOTS")) w.grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + "/hub-leiste.png");
    }
    void gitRemote() {
        put(QDir::homePath() + "/.gitconfig", "[user]\nname=T\nemail=t@t\n[init]\ndefaultBranch=main\n"); qputenv("GIT_CONFIG_GLOBAL", (QDir::homePath() + "/.gitconfig").toUtf8());
        auto g = [&](const QString &d, QStringList a) { QProcess p; p.start("git", QStringList{"-C", r + '/' + d} + a); p.waitForFinished(); if (p.exitCode()) qWarning() << a << p.readAllStandardError(); return QString::fromUtf8(p.readAllStandardOutput()).trimmed(); };
        QDir().mkpath(r + "/srv"); g("srv", {"init", "-q", "--bare"}); g("", {"clone", "-q", r + "/srv", "a"}); put(r + "/a/f", "1\n"); g("a", {"add", "."}); g("a", {"commit", "-qm", "eins"}); g("a", {"push", "-q"}); g("", {"clone", "-q", r + "/srv", "b"});
        g("a", {"switch", "-qc", "feature/x"}); put(r + "/a/x", "x"); g("a", {"add", "."}); g("a", {"commit", "-qm", "x"}); g("a", {"push", "-qu", "origin", "feature/x"}); g("a", {"switch", "-q", "main"});
        GitPanel p; QString asked, failed; int answer = 0; p.ask = [&](auto t, auto, auto) { asked = t; return answer; }; p.fail = [&](auto t, auto x) { failed = t + x; };
        auto idle = [&] { QTest::qWait(30); QTRY_VERIFY(!p.busy()); QTest::qWait(30); QTRY_VERIFY(!p.busy()); };
        auto br = [&](const QString &n) { for (auto &b : p.state().branches) if (b.name == n) return b; return Branch{}; };
        p.setDir(r + "/b"); idle(); QCOMPARE(p.state().info.branch, "main"); QCOMPARE(p.state().upstream, "origin/main"); QCOMPARE(p.state().log.size(), 1);
        p.fetch(); idle(); QVERIFY(br("origin/feature/x").remote);
        p.checkout(br("origin/feature/x")); idle(); QCOMPARE(p.state().info.branch, "feature/x"); QCOMPARE(p.state().upstream, "origin/feature/x");
        p.checkout(br("main")); idle(); p.merge("feature/x"); idle(); QVERIFY(QFile::exists(r + "/b/x")); QCOMPARE(p.state().info.ahead, 1);
        p.push(); idle(); QCOMPARE(p.state().info.ahead, 0); QCOMPARE(g("srv", {"rev-parse", "main"}), g("b", {"rev-parse", "main"}));
        // Vormerken und Commit
        put(r + "/b/n ä.txt", "1"); p.refresh(); idle(); QCOMPARE(p.state().files.size(), 1); p.stage({"n ä.txt"}, true); idle(); QCOMPARE(p.state().info.staged, 1); p.stage({"n ä.txt"}, false); idle(); QCOMPARE(p.state().info.staged, 0);
        p.stage({"n ä.txt"}, true); idle(); p.commit("zwei"); idle(); QCOMPARE(p.state().log.first().subject, "zwei"); p.push(); idle();
        // Anhaken: schnell hintereinander, Bereich, Auswahl, Leertaste, alles, und Commit ohne Haken
        {
            for (int k = 0; k < 40; ++k) put(r + QString("/b/v%1").arg(k, 2, 10, QChar('0')), "1"); g("b", {"config", "status.showUntrackedFiles", "all"});
            p.resize(300, 600); p.setVisible(true); p.refresh(); idle(); p.findChild<QTabBar *>()->setCurrentIndex(1); QListWidget *l = nullptr; for (auto *x : p.findChildren<QListWidget *>()) if (x->selectionMode() == QAbstractItemView::ExtendedSelection) l = x; QVERIFY(l); QCOMPARE(l->count(), 40);
            auto *all = p.findChild<QCheckBox *>(); auto staged = [&] { idle(); return g("b", {"diff", "--cached", "--name-only"}).split('\n', Qt::SkipEmptyParts).size(); };
            auto box = [&](int row, Qt::KeyboardModifiers m = {}) { QTest::mouseClick(l->viewport(), Qt::LeftButton, m, QPoint(l->visualItemRect(l->item(row)).left() + 14, l->visualItemRect(l->item(row)).center().y())); };
            auto shot = [&](const char *n) { if (!qEnvironmentVariableIsEmpty("SNUFFLE_SHOTS")) p.grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + '/' + n); };
            for (int k = 0; k < 6; ++k) box(k); QCOMPARE(staged(), 6); QCOMPARE(all->checkState(), Qt::PartiallyChecked); shot("haken.png"); box(2); QCOMPARE(staged(), 5); box(2); box(2); box(2); QCOMPARE(staged(), 6);
            box(10, Qt::ShiftModifier); QCOMPARE(staged(), 11); all->click(); QCOMPARE(staged(), 40); QCOMPARE(all->checkState(), Qt::Checked); all->click(); QCOMPARE(staged(), 0); QCOMPARE(all->checkState(), Qt::Unchecked);
            auto line = [&](int row, Qt::KeyboardModifiers m) { QTest::mouseClick(l->viewport(), Qt::LeftButton, m, l->visualItemRect(l->item(row)).center()); };
            line(1, {}); line(4, Qt::ShiftModifier); QCOMPARE(l->selectedItems().size(), 4); QCOMPARE(staged(), 0); box(3); QCOMPARE(staged(), 4); QCOMPARE(l->selectedItems().size(), 4); QTest::keyClick(l, Qt::Key_Space); QCOMPARE(staged(), 0);
            l->verticalScrollBar()->setValue(l->verticalScrollBar()->maximum()); const int pos = l->verticalScrollBar()->value(); if (!qEnvironmentVariableIsSet("SNUFFLE_UI")) QVERIFY(pos > 0); box(39); QCOMPARE(staged(), 1); QCOMPARE(l->verticalScrollBar()->value(), pos); box(39); QCOMPARE(staged(), 0);
            auto *msg = p.findChild<QPlainTextEdit *>(); msg->setPlainText("alles"); QPushButton *c = nullptr; for (auto *x : p.findChildren<QPushButton *>()) if (x->text() == L("Commit all")) c = x; QVERIFY(c && c->isEnabled()); shot("commit.png"); c->click(); idle(); QCOMPARE(p.state().log.first().subject, "alles"); QCOMPARE(p.state().files.size(), 0); QCOMPARE(msg->toPlainText(), ""); QVERIFY(!all->isEnabled()); p.push(); idle(); p.hide();
        }
        // Server ist weiter: Push wird abgelehnt, Pull fragt nach und fuehrt zusammen
        put(r + "/a/g", "1"); g("a", {"add", "."}); g("a", {"commit", "-qm", "a"}); g("a", {"pull", "-q", "--no-rebase", "--no-edit"}); g("a", {"push", "-q"});
        put(r + "/b/h", "1"); g("b", {"add", "."}); g("b", {"commit", "-qm", "b"}); p.refresh(); idle(); p.push(); idle(); QVERIFY2(failed.contains("Pull"), qPrintable(failed));
        answer = -1; QString before = g("b", {"rev-parse", "HEAD"}); p.pull(); idle(); QTRY_VERIFY(asked.contains("Beide")); QCOMPARE(g("b", {"rev-parse", "HEAD"}), before);
        answer = 0; p.pull(); idle(); QTRY_VERIFY(QFile::exists(r + "/b/g")); idle(); QVERIFY(QFile::exists(r + "/b/h")); p.push(); idle(); QCOMPARE(p.state().info.ahead, 0);
        // Konflikt: abbrechen, dann loesen
        g("b", {"switch", "-qc", "k"}); put(r + "/b/f", "k\n"); g("b", {"commit", "-qam", "k"}); g("b", {"switch", "-q", "main"}); put(r + "/b/f", "m\n"); g("b", {"commit", "-qam", "m"}); p.refresh(); idle();
        p.merge("k"); idle(); QCOMPARE(p.state().busy, "merge"); QCOMPARE(p.state().info.status.value("f"), 'U');
        if (!qEnvironmentVariableIsEmpty("SNUFFLE_SHOTS")) { p.resize(320, 700); p.grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + "/konflikt.png"); }
        p.abortBusy(); idle(); QCOMPARE(p.state().busy, ""); QCOMPARE(get(r + "/b/f"), "m\n");
        p.merge("k"); idle(); put(r + "/b/zusatz", "1"); p.refresh(); idle(); p.stageAll(true); idle(); QCOMPARE(p.state().info.status.value("f"), 'U'); QVERIFY(g("b", {"diff", "--cached", "--name-only"}).contains("zusatz"));
        p.stageAll(false); idle(); QCOMPARE(p.state().busy, "merge"); QCOMPARE(p.state().info.status.value("f"), 'U'); QCOMPARE(p.state().info.status.value("zusatz"), '?'); QFile::remove(r + "/b/zusatz"); put(r + "/b/f", "beide\n"); p.stage({"f"}, true); idle(); p.continueBusy(); idle(); QCOMPARE(p.state().busy, ""); QCOMPARE(get(r + "/b/f"), "beide\n"); QVERIFY(p.state().log.first().subject.startsWith("Merge"));
        // Loeschen: ungemergter Branch nur nach Rueckfrage
        g("b", {"switch", "-qc", "u"}); put(r + "/b/u", "1"); g("b", {"add", "."}); g("b", {"commit", "-qm", "u"}); g("b", {"switch", "-q", "main"}); p.refresh(); idle();
        answer = -1; p.deleteBranch("u"); idle(); QCOMPARE(br("u").name, "u"); p.deleteBranch("k"); idle(); QCOMPARE(br("k").name, "");
        // Neuer Branch: erster Push legt ihn auf dem Server an. Unbekannter Server haengt nicht.
        p.createBranch("neu"); idle(); QCOMPARE(p.state().upstream, ""); p.push(); idle(); QCOMPARE(p.state().upstream, "origin/neu");
        failed.clear(); g("b", {"remote", "set-url", "origin", r + "/weg"}); p.fetch(); idle(); QVERIFY(failed.startsWith("Fetch"));
        qputenv("GIT_CONFIG_GLOBAL", "/dev/null");
    }
    // Aenderungen ansehen, verwerfen, rueckgaengig machen, letzten Commit aendern, beiseitelegen
    void gitChanges() {
        put(QDir::homePath() + "/.gitconfig", "[user]\nname=T\nemail=t@t\n[init]\ndefaultBranch=main\n[diff]\nnoprefix=true\nexternal=/bin/false\n[color]\nui=always\n[log]\nshowSignature=true\n"); qputenv("GIT_CONFIG_GLOBAL", (QDir::homePath() + "/.gitconfig").toUtf8());
        auto g = [&](const QString &d, QStringList a) { QProcess p; p.start("git", QStringList{"-c", "color.ui=false", "-C", r + '/' + d} + a); p.waitForFinished(); if (p.exitCode()) qWarning() << a << p.readAllStandardError(); return QString::fromUtf8(p.readAllStandardOutput()).trimmed(); };
        const QString q = r + "/q"; auto all = [&](const QString &x) { g("q", {"add", "-A"}); g("q", {"commit", "-qm", x}); };
        auto file = [](const Diff &d, const QString &n) { for (auto &f : d.files) if (f.path == n) return f; return DiffFile{}; };
        auto lines = [](const DiffFile &f, char k) { QStringList l; for (auto &x : f.lines) if (x.kind == k) l << x.text; return l; };
        g("", {"init", "-q", "q"}); const QString odd = "ä \"b\"\t\\c -- x.txt";
        // Noch gar kein Commit
        put(q + "/a.txt", "eins\nzwei\ndrei\n"); g("q", {"add", "a.txt"}); put(q + "/neu.txt", "1\n"); Diff d = Git::diffWork(q, {"."}); QCOMPARE(d.files.size(), 2); QCOMPARE(file(d, "a.txt").add, 3); QCOMPARE(file(d, "neu.txt").what, 'A');
        put(q + '/' + odd, "alt\n"); put(q + "/weg.txt", "x\n"); put(q + "/um.txt", QByteArray("lang genug\n").repeated(9)); put(q + "/bild.bin", QByteArray("\0\1\2", 3)); put(q + "/sql", "-- a\n-- b\n"); put(q + "/crlf", "a\r\nb\r\n"); all("eins");
        // Alle Arten von Aenderungen, auch Zeilen, die wie Kopfzeilen aussehen
        put(q + "/a.txt", "eins\nzwo\ndrei\nvier"); put(q + '/' + odd, "neu\n"); QFile::remove(q + "/weg.txt"); g("q", {"mv", "um.txt", "umbenannt.txt"}); put(q + "/bild.bin", QByteArray("\0\2", 2)); put(q + "/sql", "-- b\n++ c\n"); put(q + "/crlf", "a\r\nc\r\n"); put(q + "/unter/-x", "minus\n"); put(q + "/unter/leer", "");
        d = Git::diffWork(q, {"."}); QVERIFY(d.ok && !d.cut); QCOMPARE(d.files.size(), 9);
        auto f = file(d, "a.txt"); QCOMPARE(lines(f, '-'), QStringList{"zwei"}); QCOMPARE(lines(f, '+'), (QStringList{"zwo", "vier"})); QCOMPARE(lines(f, '!').size(), 1);
        for (auto &x : f.lines) if (x.text == "vier") { QCOMPARE(x.b, 4); QCOMPARE(x.a, 0); }
        f = file(d, odd); QCOMPARE(lines(f, '-'), QStringList{"alt"}); QCOMPARE(lines(f, '+'), QStringList{"neu"}); QCOMPARE(file(d, "weg.txt").what, 'D'); QCOMPARE(file(d, "umbenannt.txt").from, "um.txt"); QVERIFY(file(d, "bild.bin").binary);
        f = file(d, "sql"); QCOMPARE(lines(f, '-'), QStringList{"-- a"}); QCOMPARE(lines(f, '+'), QStringList{"++ c"}); QCOMPARE(lines(file(d, "crlf"), '+'), QStringList{"c"}); QCOMPARE(lines(file(d, "unter/-x"), '+'), QStringList{"minus"}); QCOMPARE(file(d, "unter/leer").what, 'A');
        put(q + "/crlf", "a\nb\r\n"); QCOMPARE(lines(file(Git::diffWork(q, {"crlf"}), "crlf"), '-').value(0), "a" + QString(QChar(0x240d)));
        // Nur der geaenderte Teil einer Zeile ist markiert
        { auto l = Git::parseDiff("diff --git a/x b/x\n--- a/x\n+++ b/x\n@@ -1 +1 @@\n-let farbe = rot;\n+let farbe = blau;\n", 100).value(0).lines; QCOMPARE(l.size(), 3); QCOMPARE(l[1].text.mid(l[1].mark, l[1].end - l[1].mark), "rot"); QCOMPARE(l[2].text.mid(l[2].mark, l[2].end - l[2].mark), "blau"); }
        // Sehr viel auf einmal wird abgeschnitten, nicht verschluckt
        put(q + "/gross", QByteArray("zeile\n").repeated(30000)); d = Git::diffWork(q, {"gross"}); QVERIFY(d.cut); QCOMPARE(d.files.value(0).lines.size(), 20001); QFile::remove(q + "/gross");
        // Verwerfen: Abbrechen tut nichts, sonst letzter Commit und die alte Fassung im Papierkorb
        GitPanel p; QString asked, text, failed; int answer = -1; p.ask = [&](auto t, auto x, auto) { asked = t; text = x; return answer; }; p.fail = [&](auto t, auto x) { failed = t + x; };
        auto idle = [&] { QTest::qWait(60); QTRY_VERIFY(!p.busy()); QTest::qWait(60); QTRY_VERIFY(!p.busy()); };
        p.setDir(q); idle(); p.discard({"a.txt"}); QTRY_VERIFY(asked.contains("a.txt")); idle(); QVERIFY(get(q + "/a.txt").contains("zwo"));
        auto trashed = [&](const QByteArray &x) { for (const QString &base : {QDir::homePath() + "/.local/share/Trash", qEnvironmentVariable("XDG_DATA_HOME") + "/Trash", q + "/../.Trash-" + QString::number(getuid()), QString("/tmp/.Trash-%1").arg(getuid())}) for (auto &i : QDir(base + "/files").entryInfoList(QDir::Files)) if (get(i.filePath()) == x) return true; return false; };
        answer = 0; g("q", {"add", "a.txt"}); p.discard({"a.txt", odd, "umbenannt.txt", "um.txt", "unter/", "weg.txt"}); idle(); QTRY_COMPARE(get(q + "/a.txt"), "eins\nzwei\ndrei\n"); idle(); QCOMPARE(get(q + '/' + odd), "alt\n"); QVERIFY(QFile::exists(q + "/um.txt") && !QFile::exists(q + "/umbenannt.txt") && !QFile::exists(q + "/unter") && QFile::exists(q + "/weg.txt")); QVERIFY(trashed("eins\nzwo\ndrei\nvier")); QVERIFY2(failed.isEmpty(), qPrintable(failed));
        QStringList rest; for (auto &x : p.state().files) rest << x.path; QCOMPARE(rest, (QStringList{"bild.bin", "crlf", "sql"}));
        // Letzten Commit aendern: nur Nachricht, dann mit Datei
        p.setAmend(true); auto *msg = p.findChild<QPlainTextEdit *>(); QCOMPARE(msg->toPlainText(), "eins"); p.commit("Eins"); idle(); QCOMPARE(p.state().log.size(), 1); QCOMPARE(p.state().log[0].subject, "Eins"); QCOMPARE(p.state().files.size(), 3); QCOMPARE(msg->toPlainText(), "");
        p.stage({"sql"}, true); idle(); p.setAmend(true); p.commit("Eins\n\nMehr Text"); idle(); QCOMPARE(p.state().log.size(), 1); QCOMPARE(p.state().files.size(), 2); d = Git::diffCommit(q, p.state().log[0].hash); QCOMPARE(d.message, "Eins\n\nMehr Text"); QCOMPARE(d.files.size(), 8);
        p.commit("zwei"); idle(); QCOMPARE(p.state().log.size(), 2); QCOMPARE(Git::diffCommit(q, p.state().log[0].hash).files.size(), 2);
        // Rueckgaengig: der letzte verschwindet, seine Aenderungen bleiben; beim allerersten auch
        p.undo(p.state().log[0].hash); idle(); QCOMPARE(p.state().log.size(), 1); QCOMPARE(p.state().files.size(), 2); QCOMPARE(msg->toPlainText(), "zwei"); p.undo(p.state().log[0].hash); idle(); QCOMPARE(p.state().log.size(), 0); QCOMPARE(p.state().files.size(), 8); QVERIFY(QFile::exists(q + "/a.txt")); msg->clear(); p.commit("alles"); idle();
        // Ein aelterer Commit bekommt einen Gegen-Commit
        put(q + "/a.txt", "A\nzwei\ndrei\n"); all("oben"); put(q + "/b.txt", "b\n"); all("b"); p.refresh(); idle(); p.undo(p.state().log[1].hash); idle(); QCOMPARE(p.state().log.size(), 4); QCOMPARE(get(q + "/a.txt"), "eins\nzwei\ndrei\n"); QVERIFY(QFile::exists(q + "/b.txt"));
        // Mit Konflikt: anzeigen, abbrechen, loesen
        put(q + "/a.txt", "B\nzwei\ndrei\n"); all("B"); put(q + "/a.txt", "C\nzwei\ndrei\n"); all("C"); p.refresh(); idle(); p.undo(p.state().log[1].hash); idle(); QCOMPARE(p.state().busy, "revert"); QCOMPARE(p.state().info.status.value("a.txt"), 'U'); QVERIFY(Git::diffWork(q, {"a.txt"}).files.size() == 1);
        failed.clear(); p.discard({"a.txt"}); QVERIFY(!failed.isEmpty()); p.abortBusy(); idle(); QCOMPARE(p.state().busy, ""); QCOMPARE(get(q + "/a.txt"), "C\nzwei\ndrei\n");
        p.undo(p.state().log[1].hash); idle(); put(q + "/a.txt", "D\nzwei\ndrei\n"); p.stage({"a.txt"}, true); idle(); p.continueBusy(); idle(); QCOMPARE(p.state().busy, ""); QVERIFY(p.state().log[0].subject.startsWith("Revert"));
        // Merge zuruecknehmen; offene Aenderungen bleiben
        g("q", {"switch", "-qc", "seite"}); put(q + "/s", "s\n"); all("s"); g("q", {"switch", "-q", "main"}); put(q + "/m", "m\n"); all("m"); g("q", {"merge", "-q", "--no-edit", "seite"}); put(q + "/b.txt", "offen\n"); p.refresh(); idle(); QCOMPARE(p.state().log[0].parents, 2); QCOMPARE(Git::diffCommit(q, p.state().log[0].hash).files.value(0).path, "s");
        p.undo(p.state().log[0].hash); idle(); QCOMPARE(p.state().log[0].subject, "m"); QVERIFY(!QFile::exists(q + "/s")); QCOMPARE(get(q + "/b.txt"), "offen\n");
        // Beiseitelegen: auch neue Dateien, Vorgemerktes bleibt vorgemerkt
        put(q + "/m", "vorgemerkt\n"); g("q", {"add", "m"}); put(q + "/frisch/x", "x\n"); p.refresh(); idle(); failed.clear(); p.stash("Idee: eins"); idle(); QVERIFY2(failed.isEmpty(), qPrintable(failed)); QCOMPARE(p.state().files.size(), 0); QVERIFY(!QFile::exists(q + "/frisch")); QCOMPARE(p.state().stashes.size(), 1);
        const QString one = p.state().stashes[0].hash; d = Git::diffCommit(q, one, true); QCOMPARE(d.files.size(), 3);
        put(q + "/b.txt", "zwei\n"); p.refresh(); idle(); p.stash(""); idle(); QCOMPARE(p.state().stashes.size(), 2); QCOMPARE(p.state().stashes[1].hash, one); p.unstash(one); idle(); QCOMPARE(p.state().stashes.size(), 1); QCOMPARE(get(q + "/b.txt"), "offen\n"); QCOMPARE(get(q + "/frisch/x"), "x\n"); QCOMPARE(p.state().info.staged, 1);
        // Beide Seiten geaendert: Konflikt, der Eintrag bleibt
        all("offen"); p.refresh(); idle(); const QString two = p.state().stashes[0].hash; failed.clear(); p.unstash(two); idle(); QVERIFY(!failed.isEmpty()); QCOMPARE(p.state().stashes.size(), 1); QCOMPARE(p.state().info.status.value("b.txt"), 'U'); g("q", {"checkout", "-q", "-f", "HEAD"}); g("q", {"reset", "-q", "--hard"});
        p.refresh(); idle(); answer = -1; p.dropStash(two); idle(); QCOMPARE(p.state().stashes.size(), 1); answer = 0; p.dropStash(two); idle(); QCOMPARE(p.state().stashes.size(), 0);
        // Schon hochgeladen: Aendern warnt, Push ersetzt nur nach Rueckfrage und nur, wenn dort nichts Neues liegt
        g("", {"init", "-q", "--bare", "srv.git"}); g("q", {"remote", "add", "origin", r + "/srv.git"}); p.refresh(); idle(); QVERIFY(p.state().log[0].local); p.push(); idle(); QVERIFY(!p.state().log[0].local);
        asked.clear(); answer = -1; p.setAmend(true); p.commit("umbenannt"); idle(); QVERIFY(!asked.isEmpty()); QCOMPARE(p.state().log[0].subject, "offen"); answer = 0; p.commit("umbenannt"); idle(); QCOMPARE(p.state().log[0].subject, "umbenannt"); QCOMPARE(p.state().info.behind, 1);
        answer = -1; text.clear(); p.push(); QTRY_VERIFY(text.contains("offen")); idle(); QCOMPARE(g("srv.git", {"log", "-1", "--format=%s", "main"}), "offen"); answer = 0; p.push(); QTRY_COMPARE(g("srv.git", {"log", "-1", "--format=%s", "main"}), "umbenannt"); idle(); QCOMPARE(p.state().info.behind, 0);
        g("", {"clone", "-q", r + "/srv.git", "andere"}); p.setAmend(true); p.commit("nochmal"); idle(); put(r + "/andere/fremd", "1"); g("andere", {"add", "."}); g("andere", {"commit", "-qm", "fremd"}); g("andere", {"push", "-q"}); failed.clear(); p.push(); QTRY_VERIFY(!failed.isEmpty()); idle(); QCOMPARE(g("srv.git", {"log", "-1", "--format=%s", "main"}), "fremd");
        // Hochgeladener letzter Commit: Gegen-Commit statt Verschwinden
        g("q", {"fetch", "-q"}); g("q", {"reset", "-q", "--hard", "origin/main"}); p.refresh(); idle(); const auto n = p.state().log.size(); p.undo(p.state().log[0].hash); idle(); QCOMPARE(p.state().log.size(), n + 1); QVERIFY(!QFile::exists(q + "/fremd"));
        qputenv("GIT_CONFIG_GLOBAL", "/dev/null");
    }
    // Die grosse Ansicht im Fenster: oeffnen, wechseln, Esc, und die verdeckte Dateiliste bleibt unberuehrt
    void gitDiffView() {
        auto shot = [&](QWidget &w, const char *n) { if (!qEnvironmentVariableIsEmpty("SNUFFLE_SHOTS")) { QTest::qWait(350); w.grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + '/' + n); } };
        const QString q = r + "/shop"; auto g = [&](QStringList a) { QProcess::execute("git", QStringList{"-C", q, "-c", "user.name=Lian", "-c", "user.email=t@t"} + a); };
        QByteArray code; for (int i = 1; i < 60; ++i) code += i % 9 ? "  const value" + QByteArray::number(i) + " = compute(" + QByteArray::number(i) + ", options)\n" : "\n";
        put(q + "/src/cart.ts", code); put(q + "/src/price.ts", "export const tax = 0.19\nexport function price(net) {\n  return net * (1 + tax)\n}\n"); put(q + "/README.md", "# Shop\n"); g({"init", "-q", "-b", "main"}); g({"add", "."}); g({"commit", "-qm", "Warenkorb"});
        put(q + "/src/price.ts", "export const tax = 0.07\nexport function price(net) {\n  return round(net * (1 + tax))\n}\n"); put(q + "/src/cart.ts", QByteArray(code).replace("compute(20, options)", "compute(20, settings)").replace("  const value40 = compute(40, options)\n", "")); g({"commit", "-qam", "Preise runden\n\nBuecher haben jetzt den kleineren Steuersatz."});
        put(q + "/src/price.ts", "export const tax = 0.07\nexport function price(net, count = 1) {\n  return round(net * count * (1 + tax))\n}\n"); put(q + "/src/cart.ts", QByteArray(code).replace("compute(3, options)", "compute(3, 'neu')")); put(q + "/notizen.txt", "Versand\n");
        Settings::self()->set("gitScanRoot", r + "/shop"); MainWindow w(q); w.resize(1240, 720); w.show(); w.showPanel(1); auto *p = w.gitPanel(); auto *v = w.diffView(); QTRY_COMPARE(p->state().files.size(), 3); QTRY_VERIFY(p->isVisible());
        auto *tabs = p->findChild<QTabBar *>(); tabs->setCurrentIndex(1); QListWidget *files = nullptr, *log = nullptr; for (auto *x : p->findChildren<QListWidget *>()) { if (x->accessibleName() == L("Changed files")) files = x; if (x->accessibleName() == L("History")) log = x; } QVERIFY(files && log);
        auto click = [&](QListWidget *l, int row, Qt::KeyboardModifiers m = {}) { QTest::mouseClick(l->viewport(), Qt::LeftButton, m, l->visualItemRect(l->item(row)).center()); };
        auto ready = [&] { QTest::qWait(20); QTRY_VERIFY(!v->loading()); };
        QVERIFY(!w.diffOpen()); click(files, 1); QVERIFY(w.diffOpen()); ready(); QCOMPARE(v->diff().files.size(), 1); QVERIFY(v->text()->toPlainText().contains("'neu'")); QVERIFY(!v->text()->toPlainText().contains("@@")); shot(w, "diff-datei.png");
        QTest::keyClick(files, Qt::Key_Down); ready(); QCOMPARE(v->diff().files.value(0).path, "src/price.ts"); click(files, 0, Qt::ControlModifier); ready(); QCOMPARE(v->diff().files.size(), 2); QVERIFY(v->list()->isVisible());
        // Verdeckte Dateiliste: Entf loescht dort nichts
        Settings::self()->set("confirmTrash", false); w.left()->select("README.md"); w.action("trash")->trigger(); w.action("delete")->trigger(); QTest::qWait(150); QVERIFY(QFile::exists(q + "/README.md")); QVERIFY(w.diffOpen());
        // Nach einer Aenderung von aussen laedt die Ansicht neu, nach dem Verwerfen schliesst sie
        click(files, 0); ready(); put(q + "/notizen.txt", "Versand\nPorto\n"); p->refresh(); QTRY_VERIFY(v->text()->toPlainText().contains("Porto"));
        p->ask = [](auto, auto, auto) { return 0; }; emit v->discardWanted(v->want().paths); QTRY_VERIFY(!w.diffOpen()); QTRY_VERIFY(!QFile::exists(q + "/notizen.txt"));
        // Commit ansehen, Esc schliesst
        QTRY_VERIFY(!p->busy()); tabs->setCurrentIndex(2); click(log, 0); ready(); QVERIFY(w.diffOpen()); QCOMPARE(v->diff().files.size(), 2); shot(w, "diff-commit.png"); Settings::self()->set("gitContext", 40); ready(); v->list()->setCurrentRow(1); QVERIFY(v->text()->topRow() > 0); Settings::self()->set("gitContext", 3); ready(); QTest::keyClick(log, Qt::Key_Escape); QVERIFY(!w.diffOpen());
        click(log, 1); ready(); QVERIFY(w.diffOpen()); w.left()->go(q + "/src"); QTRY_VERIFY(!w.diffOpen()); click(log, 1); ready(); w.action("back")->trigger(); QVERIFY(!w.diffOpen()); QCOMPARE(w.left()->loc(), q + "/src");
        click(log, 1); w.showPanel(-1); QVERIFY(!w.diffOpen()); w.showPanel(1); QTRY_VERIFY(!p->busy());
        // Rechtsklick in der Dateiliste
        w.showPanel(-1); auto menu = [&](const QString &name, const QString &what) {
            w.left()->select(name); bool hit = false; QTimer::singleShot(150, this, [&] { for (auto *m : w.findChildren<QMenu *>()) for (auto *a : m->actions()) if (a->text() == what && a->isEnabled()) hit = true, a->trigger(); for (auto *x : QApplication::topLevelWidgets()) { auto *t = qobject_cast<QMenu *>(x); if (!t) continue; for (auto *m : t->findChildren<QMenu *>()) for (auto *a : m->actions()) if (!hit && a->text() == what && a->isEnabled()) hit = true, a->trigger(); t->close(); } });
            emit w.left()->menu(QPoint(10, 10)); return hit; };
        w.left()->reload(); QTRY_VERIFY(w.left()->git().status.contains("price.ts")); QVERIFY(menu("price.ts", L("Show changes"))); QTRY_VERIFY(w.diffOpen()); ready(); QCOMPARE(v->diff().files.size(), 1); QCOMPARE(v->diff().files[0].path, "src/price.ts");
        QTest::keyClick(v->text(), Qt::Key_Escape); QVERIFY(!w.diffOpen()); QVERIFY(get(q + "/src/price.ts").contains("count")); QVERIFY(menu("price.ts", L("Discard changes …"))); QTRY_VERIFY(!get(q + "/src/price.ts").contains("count")); QTRY_VERIFY(!p->busy()); QVERIFY(get(q + "/src/cart.ts").contains("'neu'"));
        // Andere Stile und lange Zeilen
        if (!qEnvironmentVariableIsEmpty("SNUFFLE_SHOTS")) { tabs->setCurrentIndex(1); p->stash("Preise pro Stück"); QTRY_COMPARE(p->state().stashes.size(), 1); QTRY_VERIFY(!p->busy()); p->showStash(p->state().stashes[0].hash); ready(); shot(w, "stash.png"); for (auto [look, th] : {std::pair{"flat", "dark"}, {"expressive", "light"}, {"expressive", "dark"}, {"mac", "dark"}}) { Settings::self()->set("look", look); Settings::self()->set("theme", th); Theme::apply(*qApp); ready(); shot(w, qPrintable(QString("diff-%1-%2.png").arg(look, th))); } }
        Settings::self()->set("gitWrap", true); p->showCommit(p->state().log[0].hash); ready(); QCOMPARE(v->text()->lineWrapMode(), QPlainTextEdit::WidgetWidth);
    }
    // Einzelne Stellen vormerken: es landet genau das Angehakte im Commit, die Datei bleibt unberuehrt
    void gitSections() {
        put(QDir::homePath() + "/.gitconfig", "[user]\nname=T\nemail=t@t\n"); qputenv("GIT_CONFIG_GLOBAL", (QDir::homePath() + "/.gitconfig").toUtf8());
        const QString q = r + "/q"; QDir().mkpath(q); auto g = [&](QStringList a) { QProcess p; p.start("git", QStringList{"-C", q} + a); p.waitForFinished(); if (p.exitCode()) qWarning() << a << p.readAllStandardError(); return p.readAllStandardOutput(); };
        const QString odd = "ä, \"b\" x.txt"; g({"init", "-q", "-b", "main"}); put(q + '/' + odd, "a\nb\nc\nd\ne\nf\ng\nh\nohne Ende"); put(q + "/lauf.sh", "1\n2\n3\n"); QFile::setPermissions(q + "/lauf.sh", QFile::permissions(q + "/lauf.sh") | QFile::ExeOwner); g({"add", "."}); g({"commit", "-qm", "1"});
        const QByteArray now = "neu\r\na\nb\nC \xff\nd\nf\ng\nh\nohne Ende\nmehr"; put(q + '/' + odd, now); auto d = Git::diffWork(q, {odd}); QCOMPARE(d.files.size(), 1); auto s = d.files[0].sections; QCOMPARE(s.size(), 4); QVERIFY(!d.files[0].foreign);
        auto idx = [&](const QString &n) { return g({"cat-file", "blob", ":" + n}); };
        QCOMPARE(Git::pickSections(q, odd, s, {false, true, false, false}), ""); QCOMPARE(idx(odd), "a\nb\nC \xff\nd\ne\nf\ng\nh\nohne Ende"); QCOMPARE(get(q + '/' + odd), now); s = Git::diffWork(q, {odd}).files[0].sections; QVERIFY(!s[0].on && s[1].on && !s[2].on && !s[3].on);
        QCOMPARE(Git::pickSections(q, odd, s, {true, false, true, true}), ""); QCOMPARE(idx(odd), "neu\r\na\nb\nc\nd\nf\ng\nh\nohne Ende\nmehr"); QCOMPARE(Git::pickSections(q, odd, s, {true, true, true, true}), ""); QCOMPARE(idx(odd), now); QCOMPARE(Git::pickSections(q, odd, s, {false, false, false, false}), ""); QCOMPARE(g({"diff", "--cached"}), "");
        // Datei inzwischen anders: nichts tun. Rechte bleiben. Altes Vorgemerktes wird erkannt
        put(q + '/' + odd, now + "!"); QVERIFY(!Git::pickSections(q, odd, s, {true, false, false, false}).isEmpty()); QCOMPARE(g({"diff", "--cached"}), "");
        put(q + "/lauf.sh", "eins\n2\ndrei\n"); s = Git::diffWork(q, {"lauf.sh"}).files[0].sections; QCOMPARE(Git::pickSections(q, "lauf.sh", s, {true, false}), ""); QVERIFY(g({"ls-files", "-s", "lauf.sh"}).startsWith("100755")); put(q + "/lauf.sh", "EINS\n2\ndrei\n"); QVERIFY(Git::diffWork(q, {"lauf.sh"}).files[0].foreign);
        // Zufaellige Dateien mit vielen gleichen Zeilen
        QRandomGenerator z(7); int unsure = 0, tries = 0; g({"reset", "-q", "--hard"});
        for (int n = 0; n < 60; ++n) {
            QList<QByteArray> a, b; for (int i = 0; i < 30; ++i) a << QByteArray(1, char('a' + z.bounded(n % 2 ? 4 : 20))); b = a;
            for (int k = 0; k < 6; ++k) { const int at = int(z.bounded(int(b.size()))); const int w = int(z.bounded(3)); if (w == 0) b.removeAt(at); else if (w == 1) b.insert(at, "N" + QByteArray::number(z.bounded(3))); else b[at] = "M"; }
            const QByteArray old = a.join('\n') + (z.bounded(2) ? "\n" : ""), neu = b.join('\n') + (z.bounded(2) ? "\n" : ""); if (old == neu) continue;
            put(q + "/z", old); g({"add", "z"}); g({"commit", "-qm", "z", "--allow-empty"}); put(q + "/z", neu); auto f = Git::diffWork(q, {"z"}).files.value(0); if (f.what != 'M' || f.sections.isEmpty()) continue;
            DiffText text; Diff one; one.files << f; text.setFiles(one, false); QCOMPARE(text.units().size(), f.sections.size()); // jede Stelle hat genau ein Kaestchen
            QList<bool> want; for (int i = 0; i < f.sections.size(); ++i) want << bool(z.bounded(2)); QByteArray soll; { auto l = old.split('\n'); if (old.endsWith('\n')) l.removeLast(); int shift = 0; QList<QByteArray> x; for (int i = 0; i < l.size(); ++i) x << l[i] + (i + 1 < l.size() || old.endsWith('\n') ? "\n" : ""); for (int i = 0; i < want.size(); ++i) if (want[i]) { auto &c = f.sections[i]; const int from = (c.del ? c.a - 1 : c.a) + shift; for (int k = 0; k < c.del; ++k) x.removeAt(from); x.insert(from, c.text); shift += 1 - c.del; } soll = x.join(); }
            QCOMPARE(Git::pickSections(q, "z", f.sections, want), ""); QCOMPARE(idx("z"), soll); QCOMPARE(get(q + "/z"), neu); auto again = Git::diffWork(q, {"z"}).files.value(0); ++tries; for (int i = 0; i < want.size(); ++i) if (again.sections[i].on != want[i]) { ++unsure; break; }
            QCOMPARE(Git::pickSections(q, "z", f.sections, QList<bool>(want.size(), true)), ""); QCOMPARE(idx("z"), neu); QCOMPARE(Git::pickSections(q, "z", f.sections, QList<bool>(want.size(), false)), ""); QCOMPARE(idx("z"), old);
        }
        qInfo() << "Haken anders erkannt:" << unsure << "von" << tries; QCOMPARE(unsure, 0);
        qputenv("GIT_CONFIG_GLOBAL", "/dev/null");
    }
    // Konflikte: zerlegen, loesen, ganze Dateien
    void gitConflicts() {
        put(QDir::homePath() + "/.gitconfig", "[user]\nname=T\nemail=t@t\n"); qputenv("GIT_CONFIG_GLOBAL", (QDir::homePath() + "/.gitconfig").toUtf8());
        const QString q = r + "/q"; QDir().mkpath(q); auto g = [&](QStringList a) { QProcess p; p.start("git", QStringList{"-C", q} + a); p.waitForFinished(); return p.readAllStandardOutput(); };
        QByteArray mid; for (int i = 0; i < 90; ++i) mid += "zeile " + QByteArray::number(i) + "\n"; auto file = [&](const QByteArray &x, const QByteArray &y) { return "kopf\n" + x + "\n" + mid + y; };
        g({"init", "-q", "-b", "main"}); put(q + "/t.txt", file("alt", "ende")); put(q + "/crlf", "a\r\nb\r\n"); put(q + "/bild", QByteArray("\0\1", 2)); put(q + "/weg", "w\n"); put(q + "/weg2", "w\n"); put(q + "/md", "Titel\n=======\nx\n"); g({"add", "."}); g({"commit", "-qm", "1"});
        g({"switch", "-qc", "seite"}); put(q + "/t.txt", file("deren", "ende deren")); put(q + "/crlf", "a\r\nD\r\n"); put(q + "/bild", QByteArray("\0\2", 2)); QFile::remove(q + "/weg"); put(q + "/weg2", "d\n"); put(q + "/md", "Deren\n=======\ny\n"); g({"commit", "-qam", "deren"});
        g({"switch", "-q", "main"}); put(q + "/t.txt", file("meine\nzwei", "ende meine")); put(q + "/crlf", "a\r\nM\r\n"); put(q + "/bild", QByteArray("\0\3", 2)); put(q + "/weg", "m\n"); QFile::remove(q + "/weg2"); put(q + "/md", "Meine\n=======\nz\n"); g({"commit", "-qam", "meine"});
        for (const char *style : {"merge", "diff3"}) {
            g({"reset", "-q", "--hard"}); g({"-c", QString("merge.conflictStyle=") + style, "merge", "-q", "seite"}); auto c = Git::loadConflict(q, "t.txt"); QVERIFY(c.ok && !c.whole); QCOMPARE(c.count(), 2); QCOMPARE(c.nameB, "seite");
            QVERIFY(!Git::solve(q, "t.txt", c.raw, {1, 0}).isEmpty()); QVERIFY(!Git::solve(q, "t.txt", c.raw + "x", {1, 2}).isEmpty()); QCOMPARE(get(q + "/t.txt"), c.raw);
            QCOMPARE(Git::solve(q, "t.txt", c.raw, {3, 2}), ""); QCOMPARE(get(q + "/t.txt"), file("meine\nzwei\nderen", "ende deren\n").replace("\n\n", "\n")); QVERIFY(g({"ls-files", "-u", "t.txt"}).isEmpty());
            c = Git::loadConflict(q, "crlf"); QCOMPARE(c.count(), 1); QCOMPARE(Git::solve(q, "crlf", c.raw, {1}), ""); QCOMPARE(get(q + "/crlf"), "a\r\nM\r\n"); QVERIFY(!Git::loadConflict(q, "crlf").ok);
            c = Git::loadConflict(q, "bild"); QVERIFY(c.whole); QCOMPARE(Git::solveWhole(q, "bild", true), ""); QCOMPARE(get(q + "/bild"), QByteArray("\0\2", 2));
            c = Git::loadConflict(q, "weg"); QVERIFY(c.whole && c.hasA && !c.hasB); QCOMPARE(Git::solveWhole(q, "weg", true), ""); QVERIFY(!QFile::exists(q + "/weg")); c = Git::loadConflict(q, "weg2"); QVERIFY(!c.hasA); QCOMPARE(Git::solveWhole(q, "weg2", true), ""); QCOMPARE(get(q + "/weg2"), "d\n");
            c = Git::loadConflict(q, "md"); QVERIFY(c.ok); if (!c.whole) { QCOMPARE(Git::solve(q, "md", c.raw, QList<int>(c.count(), 2)), ""); } else QCOMPARE(Git::solveWhole(q, "md", true), ""); QCOMPARE(get(q + "/md"), "Deren\n=======\ny\n"); QVERIFY(g({"ls-files", "-u"}).isEmpty()); g({"merge", "--abort"});
        }
        qputenv("GIT_CONFIG_GLOBAL", "/dev/null");
    }
    // Beides im Fenster, mit Maus und Tastatur
    void gitPickView() {
        put(QDir::homePath() + "/.gitconfig", "[user]\nname=T\nemail=t@t\n"); qputenv("GIT_CONFIG_GLOBAL", (QDir::homePath() + "/.gitconfig").toUtf8());
        auto shot = [&](QWidget &w, const QString &n) { if (!qEnvironmentVariableIsEmpty("SNUFFLE_SHOTS")) { QTest::qWait(300); w.grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + '/' + n); } };
        const QString q = r + "/shop"; auto g = [&](QStringList a) { QProcess p; p.start("git", QStringList{"-C", q} + a); p.waitForFinished(); return QString::fromUtf8(p.readAllStandardOutput()); };
        QByteArray code = "import { round } from './math'\n\nexport const tax = 0.19\nexport const shipping = 4.9\n\nexport function price(net) {\n  return net * (1 + tax)\n}\n\nexport function total(items) {\n  let sum = 0\n  for (const i of items) sum += price(i.net)\n  return sum + shipping\n}\n";
        put(q + "/price.ts", code); put(q + "/logo.png", QByteArray("\0\1", 2)); g({"init", "-q", "-b", "main"}); g({"add", "."}); g({"commit", "-qm", "Preise"});
        g({"switch", "-qc", "rabatt"}); put(q + "/price.ts", QByteArray(code).replace("tax = 0.19", "tax = 0.16").replace("return sum + shipping", "return sum * 0.9 + shipping")); put(q + "/logo.png", QByteArray("\0\2", 2)); g({"commit", "-qam", "Rabatt"}); g({"switch", "-q", "main"});
        const QByteArray mine = QByteArray(code).replace("tax = 0.19", "tax = 0.07").replace("net * (1 + tax)", "round(net * (1 + tax))").replace("return sum + shipping", "return sum > 50 ? sum : sum + shipping"); put(q + "/price.ts", mine);
        Settings::self()->set("gitScanRoot", q); MainWindow w(q); w.resize(1180, 620); w.show(); w.showPanel(1); auto *p = w.gitPanel(); auto *v = w.diffView(); auto *t = v->text(); QTRY_COMPARE(p->state().files.size(), 1); p->findChild<QTabBar *>()->setCurrentIndex(1);
        QString failed; int asked = 0; p->fail = [&](auto a, auto b) { failed = a + b; }; p->ask = [&](auto, auto, auto) { ++asked; return 0; };
        auto idle = [&] { QTest::qWait(60); QTRY_VERIFY(!p->busy() && !p->picking() && !v->loading()); QTest::qWait(60); QTRY_VERIFY(!p->busy() && !v->loading()); }; auto staged = [&] { idle(); return g({"diff", "--cached", "-U0"}); };
        p->showFiles({"price.ts"}); idle(); QCOMPARE(t->units().size(), 3); QWidget *gut = nullptr; for (auto *x : t->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) if (x != t->viewport() && x->isVisible() && x->x() == t->contentsRect().left() && x->width() < 200 && !x->inherits("QScrollBar") && !x->objectName().startsWith("qt_")) gut = x; QVERIFY(gut);
        auto box = [&](int n) { QTest::mouseClick(gut, Qt::LeftButton, {}, t->boxRect(n).center()); };
        box(1); QVERIFY(staged().contains("round(net")); QVERIFY(!staged().contains("0.07")); QCOMPARE(t->units()[1].state, 1); shot(w, "abschnitte.png");
        // Schnell hintereinander: der letzte Stand zaehlt
        box(0); box(2); box(1); box(0); box(0); QString x = staged(); QVERIFY(x.contains("0.07") && x.contains("sum > 50") && !x.contains("round(net")); QCOMPARE(p->state().info.staged, 1); QCOMPARE(get(q + "/price.ts"), mine);
        t->setFocus(); t->setUnit(0); QTest::keyClick(t, Qt::Key_Space); QVERIFY(!staged().contains("0.07")); QTest::keyClick(t, Qt::Key_N); QCOMPARE(t->unit(), 1); QTest::keyClick(t, Qt::Key_Space); QVERIFY(staged().contains("round(net"));
        p->commit("Teil"); idle(); x = g({"show", "HEAD"}); QVERIFY(x.contains("round(net") && !x.contains("0.07")); QCOMPARE(t->units().size(), 1); QVERIFY(failed.isEmpty()); QCOMPARE(asked, 0); put(q + "/logo.png", QByteArray("\0\3", 2)); p->refresh(); idle(); p->commit("Rest"); idle(); QTRY_VERIFY(!w.diffOpen());
        // Konflikt
        p->merge("rabatt"); idle(); QCOMPARE(p->state().busy, "merge"); p->showFiles({"price.ts"}); idle(); QVERIFY(w.diffOpen()); QCOMPARE(v->want().kind, DiffWant::Conflict); QCOMPARE(t->units().size(), 2); QVERIFY(!v->applyButton()->isEnabled()); shot(w, "konflikt-offen.png");
        QList<QPushButton *> sides; for (auto *b : t->viewport()->findChildren<QPushButton *>("side")) sides << b; QCOMPARE(sides.size(), 6); QTest::mouseClick(sides[1], Qt::LeftButton); QTRY_COMPARE(t->units()[0].state, 2); t->setUnit(1); QTest::keyClick(t, Qt::Key_3); QCOMPARE(t->units()[1].state, 3); QTest::keyClick(t, Qt::Key_1); QCOMPARE(t->units()[1].state, 1); shot(w, "konflikt-fertig.png");
        for (auto [look, th] : {std::pair{"expressive", "light"}, {"flat", "dark"}, {"mac", "light"}}) if (!qEnvironmentVariableIsEmpty("SNUFFLE_SHOTS")) { Settings::self()->set("look", look); Settings::self()->set("theme", th); Theme::apply(*qApp); idle(); shot(w, QString("konflikt-%1-%2.png").arg(look, th)); }
        QCOMPARE(t->units()[0].state, 2); QVERIFY(v->applyButton()->isEnabled()); v->applyButton()->click(); idle(); QCOMPARE(get(q + "/price.ts"), QByteArray(mine).replace("0.07", "0.16")); // danach kommt gleich die naechste Datei
        QTRY_COMPARE(v->want().paths, QStringList{"logo.png"}); idle(); QVERIFY(v->conflict().whole); shot(w, "konflikt-bild.png"); emit v->solveWholeWanted("logo.png", false); idle(); QTRY_VERIFY(!w.diffOpen()); QCOMPARE(get(q + "/logo.png"), QByteArray("\0\3", 2)); p->continueBusy(); idle(); QCOMPARE(p->state().busy, ""); QVERIFY2(failed.isEmpty(), qPrintable(failed));
        // Beim Rebase tauscht git die Seiten: "Meine" muss trotzdem der eigene Commit sein
        g({"switch", "-qc", "eigen"}); put(q + "/price.ts", QByteArray("eigen\n")); g({"commit", "-qam", "eigen"}); g({"switch", "-q", "main"}); put(q + "/price.ts", QByteArray("server\n")); g({"commit", "-qam", "server"}); g({"switch", "-q", "eigen"}); g({"rebase", "main"}); p->refresh(); idle(); QCOMPARE(p->state().busy, "rebase");
        p->showFiles({"price.ts"}); idle(); QCOMPARE(v->want().sideB, L("Mine")); QCOMPARE(v->conflict().parts.value(0).b, "eigen\n"); t->setFocus(); QTest::keyClick(t, Qt::Key_2); v->applyButton()->click(); idle(); QCOMPARE(get(q + "/price.ts"), "eigen\n"); p->continueBusy(); idle(); QCOMPARE(p->state().busy, ""); QCOMPARE(p->state().log[0].subject, "eigen");
        qputenv("GIT_CONFIG_GLOBAL", "/dev/null");
    }
    void updater() {
        QHash<QString, QByteArray> files; QTcpServer srv; QVERIFY(srv.listen(QHostAddress::LocalHost)); QString base = QString("http://127.0.0.1:%1").arg(srv.serverPort());
        connect(&srv, &QTcpServer::newConnection, &srv, [&] { auto *s = srv.nextPendingConnection(); connect(s, &QTcpSocket::readyRead, s, [&files, s] { QString p = QString::fromUtf8(s->readAll()).section(' ', 1, 1); bool ok = files.contains(p); QByteArray b = files.value(p); s->write("HTTP/1.1 " + QByteArray(ok ? "200 OK" : "404 No") + "\r\nConnection: close\r\nContent-Length: " + QByteArray::number(b.size()) + "\r\n\r\n" + b); s->disconnectFromHost(); }); });
        auto release = [&](const QString &v, const QByteArray &bin, QByteArray sha = {}) { if (sha.isEmpty()) sha = QCryptographicHash::hash(bin, QCryptographicHash::Sha256).toHex(); files["/bin"] = bin; files["/latest"] = QJsonDocument(QJsonObject{{"tag_name", "v" + v}, {"body", "- neu"}, {"assets", QJsonArray{QJsonObject{{"name", Updater::assetName()}, {"browser_download_url", base + "/bin"}, {"digest", "sha256:" + QString::fromLatin1(sha)}}}}}).toJson(); };
        put(r + "/bin/snuffle", "alt"); QString t = r + "/bin/snuffle"; auto good = [](const QByteArray &v) { return "#!/bin/sh\necho snuffle " + v + "\n"; };
        auto go = [&](Updater &u) { u.setTestTarget(QUrl(base + "/latest"), t); u.check(true); QTRY_VERIFY(u.state() != Updater::Checking); if (u.state() == Updater::Available) { u.install(); QTRY_VERIFY_WITH_TIMEOUT(u.state() != Updater::Downloading, 12000); } };
        { Updater u; release("0.0.1", good("0.0.1")); go(u); QCOMPARE(u.state(), Updater::UpToDate); }
        { Updater u; release("9.10.0", good("9.10.0"), QByteArray(64, 'a')); go(u); QCOMPARE(u.state(), Updater::Failed); QVERIFY(u.error() == L("The downloaded file does not match its checksum. Nothing was changed.")); QCOMPARE(get(t), "alt"); } // manipuliert
        { Updater u; release("9.10.0", "#!/bin/sh\nexit 1\n"); go(u); QCOMPARE(u.state(), Updater::Failed); QCOMPARE(get(t), "alt"); }              // startet nicht
        { Updater u; release("9.10.0", good("9.9.0")); go(u); QCOMPARE(u.state(), Updater::Failed); QCOMPARE(get(t), "alt"); }                     // falsche Version
        { Updater u; files.clear(); go(u); QCOMPARE(u.state(), Updater::Failed); QVERIFY(!u.error().isEmpty()); }
        QCOMPARE(ls(r + "/bin"), QStringList{"snuffle"});
        { Updater u; release("9.10.0", good("9.10.0")); go(u); QCOMPARE(u.state(), Updater::Ready); QCOMPARE(get(t), good("9.10.0")); QVERIFY(QFileInfo(t).isExecutable()); }
        QCOMPARE(ls(r + "/bin"), QStringList{"snuffle"});
        { Updater u; u.setTestTarget(QUrl(base + "/latest"), "/usr/bin/snuffle"); QVERIFY(!u.selfManaged()); }
        // Leiste im Fenster und "Was ist neu" nach einem Versionswechsel
        QSettings().setValue("version", "0.0.9"); MainWindow w(r); w.resize(1300, 700); w.show(); QTRY_VERIFY(w.findChild<QTextBrowser *>("news")); QVERIFY(w.findChild<QTextBrowser *>("news")->toPlainText().contains(Brand::version)); QCOMPARE(QSettings().value("version").toString(), QString(Brand::version));
        Updater::self()->setTestTarget(QUrl(base + "/latest"), t); Updater::self()->check(true); QTRY_COMPARE(Updater::self()->state(), Updater::Available); QTest::qWait(50);
        if (QString o = qEnvironmentVariable("SNUFFLE_SHOTS"); !o.isEmpty()) { w.grab().save(o + "/update.png"); w.showSettings("Updates")->grab().save(o + "/news.png"); }
        for (auto *n : w.findChildren<QTextBrowser *>("news")) { QCOMPARE(n->verticalScrollBar()->value(), 0); QVERIFY(n->toPlainText().startsWith("9.10.0")); }
    }
    void keyboardOnly() {
        for (auto n : {"links/alpha.txt", "links/beta.txt", "links/unter/tief.txt", "rechts/x"}) put(r + '/' + n, "Inhalt");
        MainWindow w(r + "/links"); w.resize(1300, 760); w.setSplit(true); w.left()->focusView(); w.show(); QVERIFY(QTest::qWaitForWindowActive(&w));
        w.right()->go(r + "/rechts");
        auto *a = w.left(); QTRY_COMPARE(a->model()->rowCount(), 3); QTRY_COMPARE(w.right()->model()->rowCount(), 1);
        a->focusView(); auto *v = a->view(); QTRY_VERIFY(v->hasFocus());
        QTest::keyClicks(v, "beta"); QCOMPARE(a->model()->rowCount(), 1); QCOMPARE(a->selectedPaths(), QStringList{r + "/links/beta.txt"});
        QTRY_COMPARE(w.preview()->text(), "Inhalt");
        QTest::keyClick(v, Qt::Key_F5); waitOps(); QTRY_COMPARE(w.right()->model()->rowCount(), 2); QCOMPARE(get(r + "/rechts/beta.txt"), "Inhalt");
        QTest::keyClick(v, Qt::Key_1, Qt::ControlModifier); QTRY_COMPARE(Tags::read((r + "/links/beta.txt").toUtf8()), QStringList{"Red"});
        QTest::keyClick(v, Qt::Key_Escape); QCOMPARE(a->model()->rowCount(), 3);
        QTest::keyClick(v, Qt::Key_Tab); QCOMPARE(w.active(), w.right()); QTRY_VERIFY(w.right()->view()->hasFocus());
        QTest::keyClick(w.right()->view(), Qt::Key_Tab); QCOMPARE(w.active(), a);
        a->select("unter"); QTest::keyClick(v, Qt::Key_Return); QTRY_COMPARE(a->loc(), r + "/links/unter"); QTRY_COMPARE(a->model()->rowCount(), 1);
        QTest::keyClick(v, Qt::Key_Backspace); QTRY_COMPARE(a->model()->rowCount(), 3); QTRY_COMPARE(a->selectedPaths(), QStringList{r + "/links/unter"});
        QTest::keyClick(v, Qt::Key_Left, Qt::AltModifier); QTRY_COMPARE(a->loc(), r + "/links/unter"); QTest::keyClick(v, Qt::Key_Right, Qt::AltModifier); QTRY_COMPARE(a->model()->rowCount(), 3);
        // Umbenennen
        QTest::qWait(150);
        a->select("alpha.txt"); QTest::keyClick(v, Qt::Key_F2); QTRY_VERIFY(v->findChild<QLineEdit *>()); auto *e = v->findChild<QLineEdit *>();
        QTRY_COMPARE(e->selectedText(), "alpha"); QTest::keyClicks(e, "omega"); QTest::keyClick(e, Qt::Key_Return); QTRY_VERIFY(QFile::exists(r + "/links/omega.txt")); QTRY_COMPARE(a->selectedPaths(), QStringList{r + "/links/omega.txt"});
        // Papierkorb
        QTest::keyClick(v, Qt::Key_Delete); waitOps(); QTRY_COMPARE(a->model()->rowCount(), 2); QVERIFY(QFile::exists(QDir::homePath() + "/.local/share/Trash/files/omega.txt"));
        // Zwischenablage
        a->select("beta.txt"); QTest::keyClick(v, Qt::Key_X, Qt::ControlModifier); a->select("unter"); QTest::keyClick(v, Qt::Key_Return); QTRY_COMPARE(a->model()->rowCount(), 1);
        QTest::keyClick(v, Qt::Key_V, Qt::ControlModifier); waitOps(); QTRY_COMPARE(a->model()->rowCount(), 2); QVERIFY(!QFile::exists(r + "/links/beta.txt"));
        w.grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + "/ui.png");
        // Tag-Ansicht und Suche
        w.openLocation("tag:Red"); QTRY_VERIFY(a->model()->rowCount() >= 1); w.openLocation(r); QTRY_COMPARE(a->model()->rowCount(), 2);
        QTest::keyClick(v, Qt::Key_F, Qt::ControlModifier); QTRY_VERIFY(w.searchBox()->hasFocus()); QTest::keyClicks(w.searchBox(), "tief"); QTRY_COMPARE(a->model()->rowCount(), 1);
        QTRY_COMPARE(a->model()->at(0).name, "tief.txt"); QTest::keyClick(w.searchBox(), Qt::Key_Down); QTRY_VERIFY(v->hasFocus()); QCOMPARE(a->selectedPaths().size(), 1);
        QTest::keyClick(v, Qt::Key_Escape); QTRY_COMPARE(a->model()->rowCount(), 2); QCOMPARE(w.searchBox()->text(), "");
        // Externe Aenderung erscheint von selbst
        put(r + "/extern", "1"); QTRY_COMPARE(a->model()->rowCount(), 3);
        // Seitenleiste per Tastatur
        QTest::keyClick(v, Qt::Key_E, Qt::ControlModifier); QTRY_VERIFY(w.sidebar()->hasFocus()); w.sidebar()->setCurrentRow(1); QTest::keyClick(w.sidebar(), Qt::Key_Return); QTRY_COMPARE(a->loc(), QDir::homePath());
        // Haelfte schliessen: aktiver Ordner bleibt
        QTest::keyClick(v, Qt::Key_Tab); QTest::keyClick(w.right()->view(), Qt::Key_T, Qt::ControlModifier); QCOMPARE(w.active(), a); QTRY_COMPARE(a->loc(), r + "/rechts");
    }
    void dragAndDrop() {
        put(r + "/q/f", "1"); QDir().mkpath(r + "/q/ziel");
        MainWindow w(r + "/q"); w.resize(1200, 700); w.show(); QTRY_COMPARE(w.left()->model()->rowCount(), 2);
        auto *v = w.left()->view(); auto *m = new QMimeData; m->setUrls({QUrl::fromLocalFile(r + "/q/f")});
        QPoint pt = v->visualRect(w.left()->model()->index(0, 0)).center();
        QDragEnterEvent en(pt, Qt::CopyAction, m, Qt::LeftButton, Qt::NoModifier); QCoreApplication::sendEvent(v->viewport(), &en);
        QDropEvent d(pt, Qt::CopyAction, m, Qt::LeftButton, Qt::NoModifier); QCoreApplication::sendEvent(v->viewport(), &d); waitOps();
        QCOMPARE(get(r + "/q/ziel/f"), "1"); QCOMPARE(get(r + "/q/f"), "1"); delete m; // von aussen: kopieren
    }
    void tempo() {
        QString d = qEnvironmentVariable("SNUFFLE_MANY"); if (d.isEmpty()) QSKIP("nur Messung");
        auto c = std::make_shared<std::atomic<bool>>(false); QElapsedTimer t;
        for (int i = 0; i < 3; ++i) { t.start(); auto n = loadDir(d, false, ColName, Qt::AscendingOrder, c).entries.size(); auto ms = t.elapsed(); t.start(); int hits = 0; searchTree("/usr", "libqt6core", false, c, [&](Entries e) { hits += e.size(); }); qInfo() << n << "Dateien laden+sortieren" << ms << "ms; /usr durchsuchen" << t.elapsed() << "ms," << hits << "Treffer"; }
    }
    void bilder() {
        QString out = qEnvironmentVariable("SNUFFLE_SHOTS"); if (out.isEmpty()) QSKIP("nur Bildschirmfotos");
        QString h = QDir::homePath() + "/Projects/webshop"; auto g = [&](QStringList a) { QProcess::execute("git", QStringList{"-C", h, "-c", "user.name=t", "-c", "user.email=t@t"} + a); };
        for (auto n : {"src/index.ts", "docs/plan.md", "package.json", "server.ts", "README.md"}) put(h + '/' + n, "import { createServer } from 'node:http'\n\nconst port = 8080\n\ncreateServer((req, res) => {\n  res.end('Hello')\n}).listen(port)\n");
        QDir().mkpath(QDir::homePath() + "/srv.git"); QProcess::execute("git", {"-C", QDir::homePath() + "/srv.git", "init", "-q", "--bare", "-b", "main"});
        g({"init", "-q", "-b", "main"}); g({"add", "."}); g({"commit", "-qm", "Home page and cart"}); g({"remote", "add", "origin", QDir::homePath() + "/srv.git"}); g({"push", "-qu", "origin", "main"}); g({"push", "-q", "origin", "main:release/1.4"}); g({"branch", "search"}); g({"commit", "-q", "--allow-empty", "-m", "Shipping costs"}); put(h + "/package.json", "{}"); put(h + "/sketch.pdf", "x"); put(h + "/src/index.ts", "x"); Tags::write(h + "/server.ts", {"Red", "Blue"});
        QString p = QDir::homePath() + "/Pictures"; for (auto n : {"mountains.jpg", "Holiday/x.png", "backup.zip", "song.flac", "video.mp4", "Notes.txt"}) put(p + '/' + n, QByteArray(1234567, 'x')); Tags::write(p + "/Holiday", {"Green"});
        Settings::self()->set("sideDrives", false); // echte Laufwerksnamen gehoeren nicht auf Screenshots
        Settings::self()->set("look", "flat"); Settings::self()->set("windowStyle", "right");
        for (bool dark : {true, false}) {
            Settings::self()->set("theme", dark ? "dark" : "light"); Theme::apply(*qApp); MainWindow w(h); w.resize(1300, 760); w.show(); QTRY_COMPARE(w.left()->model()->rowCount(), 6);
            w.left()->focusView(); w.left()->select("src"); QTest::keyClick(w.left()->view(), Qt::Key_Right); QTRY_COMPARE(w.left()->model()->rowCount(), 7); w.left()->select("server.ts"); QTest::qWait(500); w.grab().save(out + (dark ? "/flach-dunkel.png" : "/flach-hell.png"));
            if (dark) { w.setSplit(true); w.right()->go(p); QTRY_COMPARE(w.right()->model()->rowCount(), 6); w.right()->focusView(); w.right()->select("song.flac"); w.showPanel(1); QTest::qWait(500); w.grab().save(out + "/flach-split.png"); w.showSettings("Appearance"); QTest::qWait(200); w.showSettings()->grab().save(out + "/flach-einst.png"); }
        }
        Settings::self()->set("look", "mac"); Settings::self()->set("windowStyle", "auto"); Settings::self()->set("startSplit", "on");
        for (bool dark : {true, false}) {
            Settings::self()->set("theme", dark ? "dark" : "light"); Theme::apply(*qApp); MainWindow w(h); w.resize(1500, 760); w.show(); w.right()->go(p); QTRY_COMPARE(w.left()->model()->rowCount(), 6); QTRY_COMPARE(w.right()->model()->rowCount(), 6);
            w.left()->focusView(); w.left()->select("src"); QTest::keyClick(w.left()->view(), Qt::Key_Right); QTRY_COMPARE(w.left()->model()->rowCount(), 7); w.left()->select("server.ts"); QTest::qWait(700); w.grab().save(out + (dark ? "/dunkel.png" : "/hell.png"));
            if (dark) { w.right()->select("song.flac"); w.right()->focusView(); QTest::qWait(500); w.grab().save(out + "/musik.png"); w.left()->focusView(); w.showPanel(1); QTest::qWait(600); w.grab().save(out + "/git.png"); }
            auto *d = w.showSettings(dark ? "Appearance" : "About"); QTest::qWait(200); d->grab().save(out + (dark ? "/einst.png" : "/ueber.png")); if (!dark) { d->showPage("Keyboard"); QTest::qWait(100); d->grab().save(out + "/tasten.png"); }
        }
        Settings::self()->set("theme", "dark");
    }
    void chooser() {
        QString out = qEnvironmentVariable("SNUFFLE_SHOTS"); Settings::self()->set("accent", "#f74f9e"); Theme::apply(*qApp);
        for (auto n : {"Urlaub/x.png", "berge.JPG", "see.png", "notiz.txt", "ganz lang.pdf"}) put(r + '/' + n, "alt");
        QImage im(300, 200, QImage::Format_RGB32); im.fill(QColor("#3fae6a")); im.save(r + "/see.png");
        ChooserRequest q; q.dir = r; q.app = "Browser"; q.title = "Bild hochladen"; q.multiple = true; q.filters = {{"Bilder", {{1, "image/*"}}}, {"PNG", {{0, "*.[pP][nN][gG]"}}}, {"Alle", {{0, "*"}}}}; q.choices = {{"enc", "Kodierung", {{"a", "UTF-8"}, {"b", "Latin-1"}}, "b"}, {"ro", "Nur lesen", {}, "false"}};
        { Chooser c(q); c.show(); auto *m = c.pane()->model(); QTRY_COMPARE(m->rowCount(), 3); QVERIFY(!c.okButton()->isEnabled()); // Ordner bleiben sichtbar, notiz und pdf nicht
          c.pane()->select("see.png"); QTRY_VERIFY(c.okButton()->isEnabled()); QTest::qWait(300); if (!out.isEmpty()) c.grab().save(out + "/wahl.png");
          c.findChild<QComboBox *>()->setCurrentIndex(1); QCOMPARE(m->rowCount(), 2); c.findChild<QComboBox *>()->setCurrentIndex(2); QCOMPARE(m->rowCount(), 5);
          c.pane()->view()->selectAll(); c.okButton()->click(); QCOMPARE(c.result(), int(QDialog::Accepted)); QCOMPARE(c.paths().size(), 4); QCOMPARE(c.filter(), 2); QCOMPARE(c.choices()[0].value, "b"); }
        { Chooser c(q); c.show(); QTRY_COMPARE(c.pane()->model()->rowCount(), 3); QTest::keyClick(c.pane()->view(), Qt::Key_Return); QTRY_COMPARE(c.pane()->dir(), r + "/Urlaub"); QCOMPARE(c.result(), 0); // Enter auf einem Ordner geht hinein
          QTRY_COMPARE(c.pane()->model()->rowCount(), 1); QTest::keyClick(c.pane()->view(), Qt::Key_Down); c.pane()->select("x.png"); QTest::keyClick(c.pane()->view(), Qt::Key_Return); QCOMPARE(c.paths(), QStringList{r + "/Urlaub/x.png"}); }
        { Chooser c(q); c.show(); QTRY_COMPARE(c.pane()->model()->rowCount(), 3); QTest::keyClick(c.pane()->view(), Qt::Key_Escape); QVERIFY(c.isHidden()); QVERIFY(c.paths().isEmpty()); }
        q = {}; q.mode = ChooserRequest::Folder; q.dir = r;
        { Chooser c(q); c.show(); QTRY_COMPARE(c.pane()->model()->rowCount(), 5); c.pane()->select("notiz.txt"); c.okButton()->click(); QCOMPARE(c.paths(), QStringList{r}); }
        { Chooser c(q); c.show(); QTRY_COMPARE(c.pane()->model()->rowCount(), 5); c.pane()->select("Urlaub"); c.okButton()->click(); QCOMPARE(c.paths(), QStringList{r + "/Urlaub"}); }
        q.mode = ChooserRequest::Save; q.name = "notiz.txt";
        { Chooser c(q); c.show(); QTRY_COMPARE(c.pane()->model()->rowCount(), 5); QCOMPARE(c.nameEdit()->selectedText(), "notiz"); if (!out.isEmpty()) c.grab().save(out + "/sichern.png");
          auto answer = [&](bool yes) { QTimer::singleShot(150, &c, [yes] { auto *b = qobject_cast<Alert *>(QApplication::activeModalWidget()); QVERIFY(b); b->buttons()[yes]->click(); }); };
          answer(false); c.okButton()->click(); QVERIFY(c.paths().isEmpty()); QVERIFY(c.isVisible()); answer(true); c.okButton()->click(); QCOMPARE(c.paths(), QStringList{r + "/notiz.txt"}); QCOMPARE(get(r + "/notiz.txt"), QByteArray("alt")); } // Schreiben ist Sache der App
        { Chooser c(q); c.show(); QTRY_COMPARE(c.pane()->model()->rowCount(), 5); c.nameEdit()->setText("gibtsnicht/a.txt"); c.okButton()->click(); QVERIFY(c.paths().isEmpty()); c.nameEdit()->setText("Urlaub"); c.okButton()->click(); QTRY_COMPARE(c.pane()->dir(), r + "/Urlaub"); c.nameEdit()->setText("neu.txt"); QTest::keyClick(c.nameEdit(), Qt::Key_Return); QCOMPARE(c.paths(), QStringList{r + "/Urlaub/neu.txt"}); }
        q.mode = ChooserRequest::SaveMany; q.files = {"notiz.txt", "neu.txt", "../../boese", "neu.txt"};
        { Chooser c(q); c.show(); QTRY_COMPARE(c.pane()->model()->rowCount(), 5); c.okButton()->click(); QCOMPARE(c.paths(), QStringList({r + "/notiz (1).txt", r + "/neu.txt", r + "/boese", r + "/neu (1).txt"})); }
        QVERIFY(QSettings().value("chooserDir").toString() == r);
    }
    void schnellvorschau() {
        QString out = qEnvironmentVariable("SNUFFLE_QL"); auto *S = Settings::self(); S->set("accent", "#f74f9e"); S->set("sideDrives", false); S->set("qlMute", true); if (qEnvironmentVariableIsSet("SNUFFLE_LOOK")) S->set("look", qEnvironmentVariable("SNUFFLE_LOOK")); S->set("windowStyle", S->value("look") == "mac" ? "mac" : "right"); Theme::apply(*qApp);
        auto ff = [&](QStringList a) { return QProcess::execute("ffmpeg", QStringList{"-v", "error", "-nostdin", "-y"} + a) == 0; };
        QImage im(1600, 900, QImage::Format_RGB32); { QPainter p(&im); QLinearGradient g(0, 0, 1600, 900); g.setColorAt(0, "#ffb37c"); g.setColorAt(.5, "#e0479e"); g.setColorAt(1, "#2f2147"); p.fillRect(im.rect(), g); p.setPen(Qt::NoPen); p.setBrush(QColor("#ffe9b0")); p.setRenderHint(QPainter::Antialiasing); p.drawEllipse(QPointF(1130, 330), 110, 110); p.setBrush(QColor("#241a35")); p.drawPolygon(QPolygonF({{0, 900}, {0, 640}, {420, 420}, {820, 720}, {1180, 520}, {1600, 760}, {1600, 900}})); }
        im.save(r + "/1 abend.png"); put(r + "/3 text.md", "# Hallo\n\nEin kurzer Text.\n"); put(r + "/5 kaputt.mp4", "kein video"); QDir().mkpath(r + "/6 ordner");
        { QPdfWriter w(r + "/2 heft.pdf"); w.setPageSize(QPageSize(QPageSize::A5)); QPainter p(&w); for (int i = 0; i < 12; ++i) { if (i) w.newPage(); p.setFont(QFont("Inter", 30)); p.drawText(600, 1500, QString("Seite %1").arg(i + 1)); p.fillRect(600, 2000, 5000, 60, QColor("#e0479e")); } }
        const bool movie = ff({"-f", "lavfi", "-i", "testsrc2=s=640x360:r=25:d=6", "-f", "lavfi", "-i", "sine=d=6", "-c:v", "mpeg4", "-q:v", "4", "-c:a", "aac", r + "/4 film.mp4"});
        MainWindow w(r); w.resize(1100, 700); w.show(); auto *p = w.left(); QTRY_COMPARE(p->model()->rowCount(), movie ? 6 : 5); p->focusView(); p->select("1 abend.png");
        auto ql = [&] { QuickLook *q = nullptr; for (auto *x : qApp->topLevelWidgets()) if (auto *y = qobject_cast<QuickLook *>(x); y && y->isVisible()) q = y; return q; };
        auto shot = [&](const char *n) { QTest::qWait(350); if (!out.isEmpty()) ql()->grab().save(out + '/' + n + ".png"); };
        QTest::keyClick(p->view(), Qt::Key_Space); QVERIFY(ql()); QPointer<QuickLook> q = ql(); QCOMPARE(q->shown(), r + "/1 abend.png"); QTRY_COMPARE(q->width() * 10 / q->image()->height(), 17); shot("bild");
        QTest::keyClick(q, Qt::Key_Plus); QVERIFY(q->image()->factor() > 1.2); QTest::keyClick(q, Qt::Key_Minus); QCOMPARE(q->image()->factor(), 1.0);
        QTest::keyClick(q, Qt::Key_Down); QTRY_COMPARE(q->shown(), r + "/2 heft.pdf"); QCOMPARE(p->current()->name, "2 heft.pdf"); // die Liste geht mit
        if (!QStandardPaths::findExecutable("pdfinfo").isEmpty()) { QTRY_COMPARE(q->pdf()->pages(), 12); QTRY_VERIFY(q->pdf()->rendered(0)); shot("pdf"); QTest::keyClick(q, Qt::Key_End); QTRY_VERIFY(q->pdf()->rendered(11)); QCOMPARE(q->pdf()->page(), 11); }
        p->select("3 text.md"); QTRY_COMPARE(q->page(), int(QuickLook::Text)); QVERIFY(q->text().contains("kurzer Text")); shot("text");
        if (movie && Player::available()) {
            QTest::keyClick(q, Qt::Key_Right); QTRY_COMPARE(q->shown(), r + "/4 film.mp4"); auto *m = q->player(); QTRY_VERIFY_WITH_TIMEOUT(m->hasFrame() && m->position() > 0.3, 8000); QVERIFY(qAbs(m->duration() - 6) < 0.3); QVERIFY(m->muted());
            QCOMPARE(m->volume(), 100); { auto *b = q->volumeBar(); QTest::mouseClick(b, Qt::LeftButton, {}, QPoint(8 + (b->width() - 16) * 3 / 10, b->height() / 2)); } QVERIFY(qAbs(m->volume() - 30) < 3); QTRY_VERIFY(!m->muted()); const int v0 = m->volume(); QTest::keyClick(q, Qt::Key_Up, Qt::ControlModifier); QCOMPARE(m->volume(), v0 + 5); QTest::keyClick(q, Qt::Key_Down, Qt::ControlModifier); QCOMPARE(m->volume(), v0); QCOMPARE(q->shown(), r + "/4 film.mp4"); QTest::keyClick(q, Qt::Key_M); QTRY_VERIFY(m->muted());
            QTest::keyClick(q, Qt::Key_K); QTRY_VERIFY(m->paused()); QTest::qWait(150); const double at = m->position(); QTest::qWait(300); QCOMPARE(m->position(), at); QTest::keyClick(q, Qt::Key_Right); QTRY_VERIFY(m->position() > at + 3); shot("film");
            QTest::keyClick(q, Qt::Key_Down); QTRY_COMPARE(q->shown(), r + "/5 kaputt.mp4"); QTest::qWait(500); QVERIFY(q); p->select("6 ordner"); QTRY_COMPARE(q->shown(), r + "/6 ordner"); shot("ordner");
        }
        const int loud = q->player()->volume(); QTest::keyClick(q, Qt::Key_Space); QTRY_VERIFY(!q); QVERIFY(!ql()); QCOMPARE(S->value("qlVolume").toInt(), loud);
        p->view()->selectAll(); QTest::keyClick(p->view(), Qt::Key_Space); q = ql(); QVERIFY(q); QCOMPARE(q->shown(), r + "/6 ordner"); QTest::keyClick(q, Qt::Key_Down); QCOMPARE(q->shown(), r + "/1 abend.png"); QCOMPARE(p->selected().size(), p->model()->rowCount()); QTest::keyClick(q, Qt::Key_Escape); QTRY_VERIFY(!q);
        S->set("spaceKey", "panel"); const bool was = w.action("preview")->isChecked(); QTest::keyClick(p->view(), Qt::Key_Space); QVERIFY(!ql()); QCOMPARE(w.action("preview")->isChecked(), !was); S->set("spaceKey", "quick");
    }
    // Hochkant gefilmt (Drehvermerk) und HDR; SNUFFLE_VIDEO=datei prueft zusaetzlich eine eigene Datei
    void videoLage() {
        if (!Player::available() || QStandardPaths::findExecutable("ffmpeg").isEmpty()) QSKIP("mpv oder ffmpeg fehlt");
        { QProcess h; h.start("ffmpeg", {"-hide_banner", "-h", "long"}); h.waitForFinished(); if (!h.readAllStandardOutput().contains("display_rotation")) QSKIP("ffmpeg ist zu alt"); }
        auto ff = [&](QStringList a) { return QProcess::execute("ffmpeg", QStringList{"-v", "error", "-nostdin", "-y"} + a) == 0; };
        QVERIFY(ff({"-f", "lavfi", "-i", "color=red:s=320x180:r=25:d=2,drawbox=x=0:y=0:w=160:h=180:color=blue:t=fill", "-c:v", "mpeg4", "-q:v", "3", r + "/q.mp4"}));
        for (auto [deg, blau] : {std::pair{90, QPointF(.5, .9)}, {270, QPointF(.5, .1)}, {180, QPointF(.9, .5)}}) { // Anzeigen gegen den Uhrzeigersinn
            const QString f = r + QString("/%1.mp4").arg(deg); QVERIFY(ff({"-display_rotation", QString::number(deg), "-i", r + "/q.mp4", "-c", "copy", f}));
            Player p; p.resize(300, 300); p.show(); QSize seen; connect(&p, &Player::sized, &p, [&](QSize s) { seen = s; }); QVERIFY(p.play(f, false, true)); QTRY_VERIFY(p.hasFrame() && p.position() > 0.3);
            QCOMPARE(seen, deg == 180 ? QSize(320, 180) : QSize(180, 320)); const QImage i = p.frame(); QCOMPARE(i.width() > i.height(), deg == 180); auto at = [&](QPointF q) { return i.pixelColor(int(q.x() * i.width()), int(q.y() * i.height())); };
            QVERIFY2(at(blau).blue() > 180 && at(blau).red() < 90, qPrintable(QString::number(deg))); QVERIFY(at({1 - blau.x(), 1 - blau.y()}).red() > 180);
            const QImage g = p.grab().toImage(); const double w = i.width() > i.height() ? 1 : .5625, h = i.width() > i.height() ? .5625 : 1; auto on = g.pixelColor(int(g.width() * (.5 + (blau.x() - .5) * w)), int(g.height() * (.5 + (blau.y() - .5) * h))); QVERIFY(on.blue() > 180 && on.red() < 90);
        }
        for (auto c : {"arib-std-b67", "smpte2084"}) { // ein heller Verlauf darf nicht in reinem Weiss verschwinden
            const QString f = r + '/' + c + ".mp4"; if (!ff({"-f", "lavfi", "-i", "color=black:s=320x180:r=25:d=2,format=yuv420p10le,geq=lum='64+876*X/319':cb=512:cr=512", "-c:v", "libx265", "-x265-params", QString("log-level=error:colorprim=bt2020:colormatrix=bt2020nc:transfer=") + c, "-color_trc", c, "-color_primaries", "bt2020", "-colorspace", "bt2020nc", f})) { qWarning("kein x265"); break; }
            Player p; p.resize(320, 180); p.show(); QVERIFY(p.play(f, false, true)); QTRY_VERIFY(p.hasFrame() && p.position() > 0.8); const QImage i = p.frame(); int white = 0; for (int x = 0; x < i.width(); ++x) white += i.pixelColor(x, i.height() / 2).green() > 250; QVERIFY2(white < i.width() / (c == QString("smpte2084") ? 4 : 8), qPrintable(QString("%1: %2 von %3 weiss").arg(c).arg(white).arg(i.width()))); QVERIFY(i.pixelColor(i.width() / 2, 90).green() > 60 && i.pixelColor(2, 90).green() < 30);
        }
        if (const QString own = qEnvironmentVariable("SNUFFLE_VIDEO"); !own.isEmpty()) { Player p; p.resize(600, 900); p.show(); QVERIFY(p.play(own, false, true)); QElapsedTimer t; t.start(); QTRY_VERIFY(p.hasFrame() && p.position() > 1); const double a = p.position(); t.restart(); QTest::qWait(4000); qWarning("Tempo %.2f", (p.position() - a) * 1000 / t.elapsed()); p.grab().save(qEnvironmentVariable("SNUFFLE_QL") + "/video.png"); }
    }
    // Bearbeiten in der Schnellvorschau: malen, zuschneiden, Seiten, Formular, Suche, sichern
    void vorschauBearbeiten() {
        QString out = qEnvironmentVariable("SNUFFLE_QL"); auto *S = Settings::self(); S->set("accent", "#f74f9e"); S->set("sideDrives", false); if (qEnvironmentVariableIsSet("SNUFFLE_LOOK")) S->set("look", qEnvironmentVariable("SNUFFLE_LOOK")); Theme::apply(*qApp);
        qputenv("SNUFFLE_BIN", QFINDTESTDATA("../snuffle").toUtf8());
        QImage im(8000, 4000, QImage::Format_RGB32); im.fill(QColor("#dfe9f5")); { QPainter p(&im); p.fillRect(0, 0, 4000, 4000, QColor("#ffd9a0")); } im.save(r + "/1 bild.png"); im.scaled(400, 200).save(r + "/3 foto.jpg", "JPG", 95);
        QCOMPARE(QProcess::execute("python3", {"-I", QFINDTESTDATA("form.py"), r + "/2 antrag.pdf"}), 0); QVERIFY(QFile::copy(r + "/2 antrag.pdf", r + "/4 mehr.pdf"));
        MainWindow w(r); w.resize(1100, 700); w.show(); auto *p = w.left(); QTRY_COMPARE(p->model()->rowCount(), 4); p->focusView(); p->select("1 bild.png");
        QTest::keyClick(p->view(), Qt::Key_Space); QPointer<QuickLook> q; for (auto *x : qApp->topLevelWidgets()) if (auto *y = qobject_cast<QuickLook *>(x)) q = y; QVERIFY(q);
        auto shot = [&](const char *n) { QTest::qWait(350); if (!out.isEmpty()) q->grab().save(out + '/' + n + ".png"); };
        auto pull = [&](QWidget *v, QRectF on, QList<QPointF> l) { auto at = [&](QPointF f) { return QPointF(on.x() + f.x() * on.width(), on.y() + f.y() * on.height()).toPoint(); }; QTest::mousePress(v, Qt::LeftButton, {}, at(l[0])); for (int i = 1; i < l.size(); ++i) QTest::mouseMove(v, at(l[i])); QTest::mouseRelease(v, Qt::LeftButton, {}, at(l.last())); };
        QTimer stuck; stuck.start(2000); QPointer<QWidget> last; connect(&stuck, &QTimer::timeout, q, [&last] { if (auto *b = qobject_cast<Alert *>(qApp->activeModalWidget()); !b || b != last) last = b; else { qWarning("unerwartet: %s", qPrintable(b->windowTitle())); b->reject(); } }); // haengt nie an einer Rueckfrage fest
        // Bild
        QTRY_VERIFY(!q->current().isNull()); QTest::keyClick(q, Qt::Key_E); QVERIFY(q->editing()); auto *v = q->image(); QTest::qWait(150);
        q->pick(QuickLook::Rect); pull(v, v->target(), {{.1, .2}, {.2, .3}, {.4, .6}}); QVERIFY(q->dirty()); q->pick(QuickLook::Arrow); pull(v, v->target(), {{.9, .9}, {.7, .7}, {.45, .55}}); q->pick(QuickLook::Pen); { QList<QPointF> l; for (int i = 0; i < 40; ++i) l << QPointF(.55 + i * .01, .3 + .08 * std::sin(i * .5)); pull(v, v->target(), l); } q->pick(QuickLook::Marker); pull(v, v->target(), {{.1, .8}, {.2, .8}, {.4, .8}});
        q->pick(QuickLook::Words); QTest::mouseClick(v, Qt::LeftButton, {}, (v->target().topLeft() + QPointF(.12 * v->target().width(), .08 * v->target().height())).toPoint()); QVERIFY(q->entry()); q->entry()->insert("Grüße!"); shot("bild1"); QTest::keyClick(q->entry(), Qt::Key_Return); QVERIFY(!q->entry()); shot("bild2");
        auto red = [](const QImage &i, double x, double y) { const QColor c = i.pixelColor(int(x * i.width()), int(y * i.height())); return c.red() > 200 && c.green() < 90; }; QVERIFY(red(q->current(), .1, .4)); QVERIFY(!red(q->current(), .25, .4));
        const qreal width = q->current().width(); q->pick(QuickLook::Crop); pull(v, v->target(), {{0, 0}, {.3, .5}, {.5, 1}}); QVERIFY(qAbs(q->current().width() - width / 2) <= width * .01); q->undo(); QCOMPARE(q->current().width(), int(width)); QVERIFY(red(q->current(), .1, .4));
        q->rotate(1); QCOMPARE(q->current().height(), int(width)); const QByteArray before = get(r + "/1 bild.png"); QCOMPARE(q->save(), QString()); QCOMPARE(QImageReader(r + "/1 bild.png").size(), QSize(4000, 8000)); QVERIFY(get(r + "/1 bild.png") != before); QVERIFY(!q->dirty());
        QVERIFY(red(QImage(r + "/1 bild.png"), .6, .1)); { bool kept = false; QDirIterator it(QDir::homePath() + "/.local/share/Trash/files", QDir::Files); while (it.hasNext()) kept |= get(it.next()) == before; QVERIFY(kept); } // die alte Version liegt im Papierkorb
        for (auto n : {"k.webp", "k.pdf", "k.jpg"}) { QTRY_VERIFY(!q->current().isNull()); QCOMPARE(q->save(r + '/' + n), QString()); QVERIFY(QFileInfo(r + '/' + n).size() > 500); QVERIFY(QFile::remove(r + '/' + n)); } QTimer::singleShot(200, q, [] { if (auto *b = qobject_cast<Alert *>(qApp->activeModalWidget())) b->accept(); }); QVERIFY(!q->save(r + "/k.xyz").isEmpty() && !QFile::exists(r + "/k.xyz"));
        // Rueckfrage bei ungesicherten Aenderungen
        auto answer = [&](QString text, bool *seen) { auto *t = new QTimer(q); t->start(50); connect(t, &QTimer::timeout, q, [=] { if (auto *b = qobject_cast<Alert *>(qApp->activeModalWidget())) { *seen = true; for (auto *x : b->buttons()) if (x->text().remove('&') == text) { t->deleteLater(); x->click(); return; } } }); };
        p->focusView(); p->select("3 foto.jpg"); QTRY_COMPARE(q->shown(), r + "/3 foto.jpg"); QTRY_COMPARE(q->current().width(), 400); q->flip(); bool seen = false; answer(L("Cancel"), &seen); QTest::keyClick(q, Qt::Key_Escape); QVERIFY(seen && q && q->isVisible() && q->dirty());
        seen = false; answer(L("Cancel"), &seen); w.close(); QVERIFY(seen && w.isVisible() && q);
        p->select("1 bild.png"); QTest::qWait(250); QCOMPARE(q->shown(), r + "/3 foto.jpg"); // die Auswahl in der Liste wirft nichts weg
        q->resizeImage({200, 100}); QCOMPARE(q->save(), QString()); { QImage i(r + "/3 foto.jpg"); QCOMPARE(i.size(), QSize(200, 100)); QVERIFY(i.pixelColor(150, 50).blue() < 190 && i.pixelColor(50, 50).blue() > 220); }
        // PDF
        if (QStandardPaths::findExecutable("pdfunite").isEmpty()) QSKIP("poppler fehlt");
        if (QLibrary l("poppler-glib", 8); !l.resolve("poppler_annot_ink_new")) QSKIP("poppler ist aelter als 25.06");
        const QString f = r + "/2 antrag.pdf"; p->select("2 antrag.pdf"); QTRY_COMPARE(q->shown(), f); auto *d = q->pdf(); QTRY_COMPARE(d->pages(), 2); QTRY_COMPARE_WITH_TIMEOUT(q->fields().size(), 5, 8000); QTRY_VERIFY(d->rendered(0));
        QTest::keyClick(q, Qt::Key_F, Qt::ControlModifier); q->find("Seite"); QTest::qWait(50); for (auto *e : q->findChildren<QLineEdit *>()) if (e->placeholderText() == L("Search")) e->setText("Sieben"); QTRY_COMPARE(q->hits(), 1);
        for (auto *x : q->fields()) { if (auto *e = qobject_cast<QLineEdit *>(x)) e->insert("Jörg Müßig"); if (auto *c = qobject_cast<QCheckBox *>(x)) { c->click(); QVERIFY(c->isChecked()); } if (auto *c = qobject_cast<QComboBox *>(x)) { c->setCurrentIndex(2); emit c->activated(2); } } for (auto *x : q->fields()) if (auto *c = qobject_cast<QCheckBox *>(x); c && c->isChecked()) { QTest::qWait(30); const QImage g = c->grab().toImage(); int blue = 0; for (int y = 0; y < g.height(); ++y) for (int z = 0; z < g.width(); ++z) { const QColor f = g.pixelColor(z, y); blue += f.blue() > 200 && f.red() < 60; } QVERIFY(blue > 20); } // Haekchen muss man in jedem Stil sehen
        shot("formular"); QVERIFY(q->dirty());
        QCOMPARE(q->save(), QString()); QTRY_COMPARE(q->fields().size(), 5); QTRY_VERIFY(d->rendered(0)); { QList<bool> on; for (auto *x : q->fields()) if (x->property("group").isValid()) on << static_cast<QCheckBox *>(x)->isChecked(); QCOMPARE(on, QList<bool>({false, true})); QCOMPARE(q->findChild<QComboBox *>()->currentIndex(), 2); } // nur der zuletzt angeklickte runde Knopf
        QTest::keyClick(q, Qt::Key_F, Qt::ControlModifier); auto on = [&] { return QRectF(d->rect(0)); };
        pull(d->viewport(), on(), {{.14, .13}, {.3, .13}, {.9, .15}}); QTRY_VERIFY(q->selection().contains("Nummer")); QTest::keyClick(q, Qt::Key_C, Qt::ControlModifier); QVERIFY(QApplication::clipboard()->text().contains("Nummer"));
        q->edit(true); QTest::qWait(200); q->pick(QuickLook::Marker); pull(d->viewport(), on(), {{.14, .13}, {.3, .13}, {.9, .15}}); QTest::qWait(600); q->pick(QuickLook::Ellipse); pull(d->viewport(), on(), {{.12, .55}, {.3, .6}, {.6, .7}}); q->pick(QuickLook::Words); QTest::mouseClick(d->viewport(), Qt::LeftButton, {}, QPoint(int(on().x() + .15 * on().width()), int(on().y() + .3 * on().height()))); QVERIFY(q->entry()); q->entry()->insert("Äpfel"); QTest::keyClick(q->entry(), Qt::Key_Return);
        q->movePage(1); QCOMPARE(d->refs()[1].n, 0); q->appendPdf(r + "/4 mehr.pdf"); QTRY_COMPARE(d->pages(), 4); d->toPage(3); q->removePage(); QCOMPARE(d->pages(), 3); d->toPage(1); shot("pdf1");
        QCOMPARE(q->save(), QString()); QTRY_COMPARE(d->pages(), 3); QVERIFY(!q->dirty()); QTest::qWait(300); shot("pdf2");
        QProcess t; t.start("pdftotext", {"-layout", f, "-"}); t.waitForFinished(); const auto pages = QString::fromUtf8(t.readAllStandardOutput()).split('\f'); QCOMPARE(pages.size(), 4); QVERIFY(pages[0].contains("Zweite Seite")); QVERIFY(pages[1].contains("Sieben") && pages[2].contains("Sieben")); QVERIFY2(pages[1].contains("Jörg Müßig") && pages[1].contains("Äpfel"), qPrintable(pages[1])); QVERIFY(!pages[2].contains("Jörg"));
        QVERIFY(QDir(r).entryList(QDir::Hidden | QDir::AllEntries | QDir::NoDotAndDotDot).size() == 4); QTest::keyClick(q, Qt::Key_Escape); QTest::keyClick(q, Qt::Key_Space); QTRY_VERIFY(!q || !q->isVisible());
    }
    // Hauptfenster neben Bilder vom Mac legen: SNUFFLE_MAC=ordner ./test macVergleich
    void macVergleich() {
        QString out = qEnvironmentVariable("SNUFFLE_MAC"); if (out.isEmpty()) QSKIP("nur Bildschirmfotos");
        auto *S = Settings::self(); S->set("accent", "#f74f9e"); S->set("sideDrives", false); S->set("statusBar", false); if (qEnvironmentVariableIsSet("SNUFFLE_LOOK")) S->set("look", qEnvironmentVariable("SNUFFLE_LOOK")); if (qEnvironmentVariableIsSet("SNUFFLE_LIGHT")) S->set("theme", "light"); Theme::apply(*qApp);
        QString h = r + "/03_While"; int k = 0; for (auto n : {"01_while_a1.py", "01_while_a2.py", "01_while_a3.py", "01_while_a4.py", "01_while_a5.py", "01_while_a6.py", "01_while_a7.py", "01_while_AB.pdf", "01_while_antworten.txt", "01_while_IU.pdf", "02_for_a2.py", "02_for_a3.py", "02_for_a4.py", "02_for_a5.py", "02_for_AB.pdf", "02_for_IB.pdf"}) put(h + '/' + n, QByteArray(67 + 41 * k++, 'x'));
        MainWindow w(h); w.resize(1024, 586); w.show(); QTRY_COMPARE(w.left()->model()->rowCount(), 16); w.left()->focusView();
        auto shot = [&](const char *n) { QTest::qWait(400); QVERIFY(w.grab().save(out + '/' + n + ".png")); };
        w.left()->view()->clearSelection(); shot("leer"); w.left()->select("01_while_a1.py"); shot("eins"); w.left()->view()->selectAll(); shot("alle"); QVERIFY(w.left()->view()->dragPicture().save(out + "/ziehen.png"));
        w.left()->view()->clearSelection(); w.left()->select("01_while_a3.py"); w.setSplit(true); shot("geteilt");
    }
    // Braucht eine eigene D-Bus-Sitzung mit xdg-desktop-portal: tests/portal.sh
    void portal() {
        if (!qEnvironmentVariableIsSet("SNUFFLE_PORTAL")) QSKIP("tests/portal.sh");
        for (auto n : {"ä b.png", "c.png", "d.txt"}) put(r + '/' + n, "1");
        QVERIFY(startService());
        auto ask = [&](QStringList a, std::function<void(Chooser *)> act) { QProcess p; p.setProcessChannelMode(QProcess::ForwardedErrorChannel); p.start("python3", QStringList{"-I", QFINDTESTDATA("portal_client.py")} + a);
            Chooser *c = nullptr; for (int i = 0; i < 400 && !c && p.state() != QProcess::NotRunning; ++i) { QTest::qWait(20); for (auto *w : qApp->topLevelWidgets()) if (auto *x = qobject_cast<Chooser *>(w); x && x->isVisible()) c = x; }
            if (c) { QTest::qWait(250); act(c); } for (int i = 0; i < 400 && p.state() != QProcess::NotRunning; ++i) QTest::qWait(20); return QString::fromUtf8(p.readAllStandardOutput()).trimmed(); };
        const QString u = "file://" + r + '/';
        QCOMPARE(ask({"open", r}, [](Chooser *c) { QCOMPARE(c->pane()->model()->rowCount(), 2); QCOMPARE(c->windowTitle(), "Bild wählen"); QCOMPARE(c->okButton()->text(), "Hochladen"); c->pane()->view()->selectAll(); c->okButton()->click(); }), "0 " + u + "%C3%A4%20b.png " + u + "c.png Bilder");
        QCOMPARE(ask({"open", r}, [](Chooser *c) { c->reject(); }), "1");
        QCOMPARE(ask({"save", r}, [](Chooser *c) { QCOMPARE(c->nameEdit()->text(), "neu.txt"); c->okButton()->click(); }), "0 " + u + "neu.txt");
        QCOMPARE(ask({"folder", r}, [](Chooser *c) { c->okButton()->click(); }), "0 file://" + r);
        QPointer<Chooser> left; ask({"close", r}, [&](Chooser *c) { left = c; for (int i = 0; i < 100 && left; ++i) QTest::qWait(20); }); QVERIFY(!left); // App bricht ab
    }
    void defaultApp() {
        QString was, niri = "[preferred]\ndefault=gnome;gtk;\norg.freedesktop.impl.portal.FileChooser=gtk;\norg.freedesktop.impl.portal.Secret=gnome-keyring;\n", on = Defaults::portalConfig(niri, true, {}, &was);
        QVERIFY(on.contains("FileChooser=snuffle;gtk;\n")); QCOMPARE(Defaults::portalConfig(on, true, {}, nullptr), on); QCOMPARE(Defaults::portalConfig(on, false, was, nullptr), niri);
        QString plain = "# x\n[preferred]\ndefault=gtk\n"; on = Defaults::portalConfig(plain, true, {}, nullptr); QVERIFY(on.contains("FileChooser=snuffle;gtk\n")); QCOMPARE(Defaults::portalConfig(on, false, {}, nullptr), plain);
        QVERIFY(Defaults::portalConfig("", true, {}, nullptr).startsWith("[preferred]\n"));
        const QString cfg = QDir::homePath() + "/.config/xdg-desktop-portal/niri-portals.conf", svc = QDir::homePath() + "/.local/share/dbus-1/services/org.freedesktop.FileManager1.service";
        put(cfg, niri.toUtf8()); QVERIFY(!Defaults::chooser()); QCOMPARE(Defaults::setChooser(true), ""); QVERIFY(Defaults::chooser()); QVERIFY(QFile::exists(QDir::homePath() + "/.local/share/xdg-desktop-portal/portals/snuffle.portal"));
        QCOMPARE(Defaults::setChooser(false), ""); QVERIFY(!Defaults::chooser()); QCOMPARE(get(cfg), niri.toUtf8()); QVERIFY(!QFile::exists(QDir::homePath() + "/.local/share/xdg-desktop-portal/portals/snuffle.portal"));
        QFile::remove(cfg); QCOMPARE(Defaults::setChooser(true), ""); QVERIFY(Defaults::chooser()); QCOMPARE(Defaults::setChooser(false), ""); QVERIFY(!QFile::exists(cfg)); // eigene Kopie wieder weg
        put(svc, "[D-BUS Service]\nExec=/usr/bin/fremd\n"); QVERIFY(!Defaults::setReveal(true).isEmpty()); QVERIFY(get(svc).contains("fremd")); QFile::remove(svc); QCOMPARE(Defaults::setReveal(true), ""); QVERIFY(Defaults::reveal()); QCOMPARE(Defaults::setReveal(false), ""); QVERIFY(!QFile::exists(svc));
        QVERIFY(!Defaults::folders()); QVERIFY(!Defaults::setFolders(true).isEmpty()); const QString apps = QDir::homePath() + "/.local/share/applications/"; for (auto n : {"snuffle", "alt"}) put(apps + n + ".desktop", "[Desktop Entry]\nType=Application\nName=x\nExec=true %u\nMimeType=inode/directory;\n");
        put(QDir::homePath() + "/.config/mimeapps.list", "[Default Applications]\ntext/html=helium.desktop\ninode/directory=alt.desktop\n"); QTest::qWait(300);
        QCOMPARE(Defaults::setFolders(true), ""); QTRY_VERIFY(Defaults::folders()); QCOMPARE(Defaults::setFolders(false), ""); QTRY_VERIFY(!Defaults::folders()); QVERIFY(get(QDir::homePath() + "/.config/mimeapps.list").contains("inode/directory=alt.desktop")); QVERIFY(get(QDir::homePath() + "/.config/mimeapps.list").contains("text/html=helium"));
    }
    void fragen() {
        // Meldungen: nichts abgeschnitten, keine Standardsymbole auf den Knoepfen, und jede Antwort kommt richtig an
        const QByteArray out = qgetenv("SNUFFLE_SHOTS"); int n = 0;
        auto look = [&](const QString &press) { QTimer::singleShot(120, this, [&, press] {
            auto *b = qobject_cast<Alert *>(QApplication::activeModalWidget()); QVERIFY(b); if (!out.isEmpty()) b->grab().save(out + QString("/frage%1.png").arg(++n));
            for (auto *l : b->findChildren<QWidget *>()) if (l->isVisible()) { QVERIFY2(b->rect().contains(QRect(l->mapTo(b, QPoint()), l->size())), qPrintable(l->metaObject()->className())); QVERIFY(l->width() >= l->sizeHint().width() && l->height() >= l->sizeHint().height()); }
            QAbstractButton *hit = nullptr; for (auto *x : b->buttons()) { QVERIFY(x->icon().isNull()); if (x->text().remove('&') == press) hit = x; } if (press.isEmpty()) QTest::keyClick(b, Qt::Key_Escape); else { QVERIFY(hit); hit->click(); } }); };
        const QString text = "You can then change and delete data in “production-main”. Changes cannot be undone.", name = "“" + QString("a_very_long_file_name_without_any_space").repeated(4) + ".txt” already exists here.";
        for (QString style : {"mac", "flat", "expressive"}) { Settings::self()->set("look", style); Theme::apply(*qApp);
            look("Allow writing"); QVERIFY(ask(nullptr, "Allow writing?", text, "Allow writing")); look(L("Cancel")); QVERIFY(!ask(nullptr, "Delete rows?", text, L("Delete"), true)); look({}); QVERIFY(!ask(nullptr, "Empty the trash?", "Short.", L("Delete"), true));
            look(L("OK")); tell(nullptr, name, name, true); QVERIFY(!QTest::currentTestFailed());
        }
        Settings::self()->set("look", "mac"); Theme::apply(*qApp);
    }
    void auswahlmenues() {
        // Jede Auswahl in den Einstellungen zeigt ihre Texte ganz, und keine Zwischenueberschrift steht doppelt auf einer Seite
        QStringList seen; QString last; for (auto &p : Settings::prefs()) { const QString s = p.page + '/' + p.section; if (p.page.isEmpty() || s == last) continue; QVERIFY2(!seen.contains(s), qPrintable(s)); seen << s; last = s; }
        QApplication::setFont(QFont("DejaVu Sans", 14), "QLabel"); QApplication::setFont(QFont("DejaVu Sans", 14), "QAbstractItemView"); Theme::apply(*qApp); for (auto c : {"QLabel", "QAbstractItemView", "QPushButton", "QMenu"}) QCOMPARE(QApplication::font(c), QApplication::font()); // Schrift des Desktops
        MainWindow w(r); w.show(); QStringList pages; for (auto &p : Settings::prefs()) if (!p.page.isEmpty() && !pages.contains(p.page)) pages << p.page; int n = 0;
        for (QString style : {"mac", "flat", "expressive"}) for (QString font : {"", "DejaVu Sans"}) { Settings::self()->set("look", style); Settings::self()->set("font", font); Theme::apply(*qApp);
            for (auto &page : pages) { auto *d = w.showSettings(page); QTest::qWait(20); for (auto *b : d->findChildren<Dropdown *>()) { if (!b->isVisible()) continue; b->showPopup(); QTest::qWait(10); auto *v = b->view(); ++n;
                for (int i = 0; i < b->count(); ++i) { const int need = QFontMetrics(b->font()).horizontalAdvance(b->itemText(i)) + 35, have = v->visualRect(b->model()->index(i, 0)).intersected(v->viewport()->rect()).width(); QVERIFY2(have >= need, qPrintable(QString("%1 %2: %3 < %4").arg(style, b->itemText(i)).arg(have).arg(need))); }
                if (b->itemData(0) == "ask" && !qEnvironmentVariable("SNUFFLE_SHOTS").isEmpty()) v->window()->grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + "/menue-" + style + ".png"); b->hidePopup(); } } }
        QVERIFY(n > 30); Settings::self()->set("look", "mac"); Settings::self()->set("font", ""); Theme::apply(*qApp);
    }
    void leisten() {
        // Git-Leiste nur in Repositories, Vorschau nur mit Auswahl, bei Datenbanken beides nie; eingeschaltet bleibt eingeschaltet
        QDir().mkpath(r + "/repo"); QDir().mkpath(r + "/normal"); for (auto f : {"/repo/a.txt", "/normal/b.txt"}) { QFile x(r + f); QVERIFY(x.open(QIODevice::WriteOnly)); x.write("x"); }
        QCOMPARE(QProcess::execute("git", {"-C", r + "/repo", "init", "-q"}), 0);
        QCOMPARE(QProcess::execute("sqlite3", {r + "/x.db", "create table t(x)"}), 0);
        MainWindow w(r + "/normal"); w.show(); auto *p = w.left(); QTRY_COMPARE(p->model()->rowCount(), 1);
        w.showPanel(1); QTRY_VERIFY(!w.action("git")->isEnabled()); QVERIFY(!w.panelVisible());
        p->go(r + "/repo"); QTRY_VERIFY(w.panelVisible()); QVERIFY(w.action("git")->isEnabled()); p->go(r + "/normal"); QTRY_VERIFY(!w.panelVisible()); p->go(r + "/repo"); QTRY_VERIFY(w.panelVisible());
        p->go("sqlite:" + r + "/x.db"); QTRY_VERIFY(p->isDb()); QTRY_VERIFY(!w.panelVisible()); QVERIFY(!w.action("git")->isEnabled() && !w.action("preview")->isEnabled());
        p->go(r + "/normal"); QTRY_COMPARE(p->model()->rowCount(), 1); w.showPanel(0); p->view()->clearSelection(); QTRY_VERIFY(!w.panelVisible()); QVERIFY(w.action("preview")->isChecked());
        p->select("b.txt"); QTRY_VERIFY(w.panelVisible()); p->view()->clearSelection(); QTRY_VERIFY(!w.panelVisible());
        p->select("b.txt"); QTRY_VERIFY(w.panelVisible()); p->go("sqlite:" + r + "/x.db"); QTRY_VERIFY(!w.panelVisible()); w.showPanel(0); QVERIFY(!w.panelVisible());
        p->go("tag:red"); QTRY_VERIFY(!w.action("git")->isEnabled());
    }
    void closeSettings() {
        MainWindow w(r); w.show();
        for (int how = 0; how < 3; ++how) { QPointer<SettingsDialog> d = w.showSettings("Keyboard"); QTest::qWait(80); QVERIFY(d->isVisible());
            if (how == 0) QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : d, Qt::Key_Escape); else if (how == 1) QTest::keyClick(d, Qt::Key_W, Qt::ControlModifier); else { auto *l = d->findChild<Lights *>(); QVERIFY(l && l->isVisible()); QTest::mouseClick(l, Qt::LeftButton, {}, QPoint(7, 10)); }
            QTRY_VERIFY(!d); QVERIFY(w.isVisible()); }
    }
    void agentWrite() {
        auto c = [](const char *s) { return Db::change(s); };
        QVERIFY(!c("SELECT 1").allowed); QVERIFY(!c("GRANT ALL ON t TO x").allowed); QVERIFY(!c("ATTACH 'x' AS y").allowed); QVERIFY(!c("VACUUM INTO 'x'").allowed); QVERIFY(!c("COPY t FROM PROGRAM 'id'").allowed); QVERIFY(!c("SET x=1").allowed);
        QCOMPARE(c("DELETE FROM t WHERE id=1").count, "SELECT count(*) FROM t WHERE id=1"); QCOMPARE(c("update \"a b\" set x='where', y=(select 1 where 1) where id=2").count, "SELECT count(*) FROM \"a b\" where id=2"); QVERIFY(c("DELETE FROM t").all); QVERIFY(c("UPDATE t SET a='x WHERE y'").all); QVERIFY(c("UPDATE t SET a=1 -- WHERE id=1").all);
        QVERIFY(!c("INSERT INTO t VALUES('delete')").risky); QVERIFY(!c("UPDATE t SET a=1 WHERE id=1").risky); for (auto s : {"DELETE FROM t WHERE id=1", "UPDATE t SET a=1", "DROP TABLE t", "WITH x AS (DELETE FROM t RETURNING *) SELECT 1", "UPDATE t SET a=1 /* /* */ WHERE id=1 */", "ALTER TABLE t ADD x int", "UPDATE t SET a='\\' WHERE id=1 --'"}) QVERIFY2(c(s).risky, s);
        QVERIFY(c("UPDATE t SET a=1 FROM b WHERE t.id=b.id").count.isEmpty()); QVERIFY(c("DELETE FROM t WHERE id=1 RETURNING *").count.isEmpty());
        auto *S = Settings::self(); auto *A = Agent::self(); const QString f = r + "/a.db"; auto sq = [&](const QString &q) { QProcess p; p.start("sqlite3", {f, q}); p.waitForFinished(); return QString::fromUtf8(p.readAllStandardOutput()).trimmed(); };
        sq("create table t(id integer primary key, x text); insert into t(x) values('a'),('b'),('c')"); DbConfig a; a.name = "Laden"; a.kind = "sqlite"; a.db = f; a.agent = true; Db::save({a}); S->set("agent", true); S->set("agentDb", true); S->set("agentChange", "ask");
        MainWindow w("db:Laden"); w.resize(1000, 640); w.show();
        QString text; bool err = false, back = false; auto send = [&](const QString &sql, QObject *who = nullptr, const char *tool = "change_database") { back = false; A->call(tool, {{"database", "Laden"}, {"sql", sql}, {"table", "t"}, {"reason", "Der Eintrag b ist doppelt vorhanden."}}, [&](QString t, bool e) { text = t; err = e; back = true; }, who); };
        send("DELETE FROM t WHERE id=2"); QTRY_VERIFY(back); QVERIFY(err); QVERIFY(text.contains("only allows reading")); QCOMPARE(sq("select count(*) from t"), "3");
        a.agentWrite = true; Db::save({a}); QVERIFY(Db::load()[0].agentWrite); send({}, nullptr, "describe_table"); QTRY_VERIFY(back); QVERIFY(!err && text.contains("integer", Qt::CaseInsensitive)); sq("create table k(id integer primary key, t_id integer references t(id))"); { QString k; A->call("describe_table", {{"database", "Laden"}, {"table", "k"}}, [&](QString t, bool e) { k = e ? "Fehler" : t; }, nullptr); QTRY_VERIFY(!k.isEmpty()); QVERIFY2(k.contains("\"references\"") && k.contains("\"primary_key\"") && k.contains("t.id"), qPrintable(k)); k.clear(); A->call("describe_table", {{"database", "Laden"}, {"table", "gibtsnicht"}}, [&](QString t, bool) { k = t; }, nullptr); QTRY_VERIFY(k.contains("no table")); } send({}, nullptr, "list_databases"); QVERIFY(text.contains("\"change\""));
        auto dlg = [&]() -> QDialog * { for (auto *d : w.findChildren<QDialog *>()) if (d->isVisible()) return d; return nullptr; };
        send("DELETE FROM t WHERE id=2"); QTRY_VERIFY(dlg()); QVERIFY(!back); QCOMPARE(sq("select count(*) from t"), "3"); { QStringList l; for (auto *x : dlg()->findChildren<QLabel *>()) l << x->text(); QVERIFY(l.join('|').contains("1 Zeile")); }
        QTest::qWait(900); if (QString o = qEnvironmentVariable("SNUFFLE_SHOTS"); !o.isEmpty()) dlg()->grab().save(o + "/erlauben.png"); QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : dlg(), Qt::Key_Return); QTRY_VERIFY(back); QVERIFY(err); QVERIFY(text.contains("declined")); QCOMPARE(sq("select count(*) from t"), "3"); // Enter lehnt ab
        QTRY_VERIFY(!dlg()); send("DELETE FROM t WHERE id=2"); QTRY_VERIFY(dlg()); { bool second = false; A->call("change_database", {{"database", "Laden"}, {"sql", "DELETE FROM t"}}, [&](QString, bool e) { second = e; }); QVERIFY(second); }
        QPushButton *yes = nullptr; for (auto *b : dlg()->findChildren<QPushButton *>()) if (b->text() == L("Allow this change")) yes = b; QVERIFY(yes && !yes->isEnabled()); QTRY_VERIFY(yes->isEnabled()); yes->click(); QTRY_VERIFY(back); QVERIFY2(!err, qPrintable(text)); QCOMPARE(sq("select count(*) from t"), "2");
        auto *gone = new QObject; QTRY_VERIFY(!dlg()); send("DELETE FROM t", gone); QTRY_VERIFY(dlg()); delete gone; QTRY_VERIFY(!dlg()); QTRY_VERIFY(back); QCOMPARE(sq("select count(*) from t"), "2"); // Agent weg: nichts passiert
        S->set("agentChange", "risky"); send("INSERT INTO t(x) VALUES('neu')"); QTRY_VERIFY(back); QVERIFY(!err); QCOMPARE(sq("select count(*) from t"), "3"); send("DELETE FROM t"); QTRY_VERIFY(dlg()); dlg()->reject(); QTRY_VERIFY(back); QCOMPARE(sq("select count(*) from t"), "3");
        S->set("agentChange", "auto"); send("INSERT INTO t(x) VALUES('1'); DELETE FROM t"); QTRY_VERIFY(back); QVERIFY(err); QCOMPARE(sq("select count(*) from t"), "3"); send("UPDATE t SET x='z' WHERE id=1"); QTRY_VERIFY(back); QVERIFY(!err); QCOMPARE(sq("select x from t where id=1"), "z");
        send("DELETE FROM t", nullptr, "query_database"); QTRY_VERIFY(back); QVERIFY(err); S->set("agentChange", "off"); send("DELETE FROM t"); QTRY_VERIFY(back); QVERIFY(err); QCOMPARE(sq("select count(*) from t"), "3");
        QVERIFY(!Agent::skillCurrent()); QCOMPARE(Agent::installSkill(), ""); QVERIFY(Agent::skillCurrent()); QVERIFY(get(Agent::skillPath()).startsWith("---\nname: snuffle")); S->set("agent", false);
    }
    // Alle Dialoge auf einmal ansehen: SNUFFLE_DLG=ordner ./test fenster
    void fenster() {
        QString out = qEnvironmentVariable("SNUFFLE_DLG"); if (out.isEmpty()) QSKIP("nur Bildschirmfotos");
        auto *S = Settings::self(); S->set("accent", "#f74f9e"); S->set("sideDrives", false); if (qEnvironmentVariableIsSet("SNUFFLE_FLAT")) S->set("look", "flat"); if (qEnvironmentVariableIsSet("SNUFFLE_LOOK")) S->set("look", qEnvironmentVariable("SNUFFLE_LOOK")); if (qEnvironmentVariableIsSet("SNUFFLE_LIGHT")) S->set("theme", "light"); Theme::apply(*qApp);
        for (auto n : {"Projekt/a.ts", "Bilder/see.jpg", "notizen.txt", "rechnung.pdf"}) put(r + '/' + n, "x");
        MainWindow w(r); w.resize(1100, 700); w.show(); QTRY_COMPARE(w.left()->model()->rowCount(), 4); w.left()->select("notizen.txt");
        int n = 0; auto later = [&](const QString &name) { QTimer::singleShot(250, &w, [&, name] { auto *m = QApplication::activePopupWidget() ? QApplication::activePopupWidget() : QApplication::activeModalWidget(); if (!m) return; m->grab().save(out + '/' + name + ".png"); ++n; m->close(); }); };
        for (auto id : {"server", "db", "mkdir", "delete", "help"}) { later(id); w.action(id)->trigger(); }
        S->set("confirmTrash", true); later("trash"); w.action("trash")->trigger();
        later("menu"); emit w.left()->menu(w.mapToGlobal(QPoint(300, 200)));
        w.left()->go(r + "/Bilder"); QTRY_COMPARE(w.left()->model()->rowCount(), 1); QTest::qWait(200); w.grab().save(out + "/bilder.png");
        for (auto pg : {"General", "Appearance", "List", "Default app", "Keyboard", "Databases", "AI agents"}) { auto *d = w.showSettings(pg); QTest::qWait(150); d->grab().save(out + "/set-" + pg + ".png"); }
        { auto *d = w.showSettings("Preview"); QTest::qWait(150); d->grab().save(out + "/dd-karte.png"); int k = 0; for (auto *b : d->findChildren<QComboBox *>()) if (b->isVisible() && k < 2) { b->showPopup(); QTest::qWait(120); b->view()->parentWidget()->grab().save(out + QString("/dd-liste%1.png").arg(k++)); b->hidePopup(); }
          d = w.showSettings("Appearance"); QTest::qWait(150); for (auto *b : d->findChildren<QFontComboBox *>()) if (b->isVisible()) { b->setFocus(); QTest::qWait(60); b->grab().save(out + "/dd-schrift.png"); b->showPopup(); QTest::qWait(200); b->view()->parentWidget()->grab().save(out + "/dd-schriften.png"); b->hidePopup(); break; } }
        QCOMPARE(n, 7);
    }
    void quickShot(const QString &h, const QString &out) { // Schnellvorschau im Bearbeiten-Modus
        QImage im(1800, 1000, QImage::Format_RGB32); { QPainter p(&im); p.setRenderHint(QPainter::Antialiasing); QLinearGradient g(0, 0, 0, 1000); g.setColorAt(0, "#26345e"); g.setColorAt(.55, "#e98a6b"); g.setColorAt(.7, "#f9c784"); p.fillRect(im.rect(), g); p.setPen(Qt::NoPen); p.setBrush(QColor("#fff0c9")); p.drawEllipse(QPointF(1150, 610), 90, 90);
          for (auto [c, y, s] : {std::tuple{"#6b4a6e", 640, 1.0}, {"#453253", 740, 1.7}, {"#241c36", 850, 2.6}}) { QPainterPath d; d.moveTo(0, 1000); for (int x = 0; x <= 1800; x += 10) d.lineTo(x, y + 60 * std::sin(x / 260.0 * s) + 26 * std::sin(x / 90.0 + s)); d.lineTo(1800, 1000); p.setBrush(QColor(c)); p.drawPath(d); } }
        im.save(h + "/docs/hills.png"); MainWindow w(h + "/docs"); w.resize(900, 600); w.show(); QTRY_VERIFY(w.left()->model()->rowCount() > 1); w.left()->focusView(); w.left()->select("hills.png"); QTest::keyClick(w.left()->view(), Qt::Key_Space); QuickLook *q = nullptr; for (auto *x : qApp->topLevelWidgets()) if (auto *y = qobject_cast<QuickLook *>(x)) q = y; QVERIFY(q); QTRY_VERIFY(!q->current().isNull());
        q->edit(true); q->setColor("#ffd60a"); q->resize(980, 640); QTest::qWait(300); auto *v = q->image(); auto at = [&](double x, double y) { return QPointF(v->target().x() + x * v->target().width(), v->target().y() + y * v->target().height()).toPoint(); };
        auto drag = [&](int t, QPoint a, QPoint b) { q->pick(t); QTest::mousePress(v, Qt::LeftButton, {}, a); QTest::mouseMove(v, (a + b) / 2); QTest::mouseMove(v, b); QTest::mouseRelease(v, Qt::LeftButton, {}, b); };
        drag(QuickLook::Ellipse, at(.56, .47), at(.72, .75)); drag(QuickLook::Arrow, at(.40, .30), at(.55, .50)); q->pick(QuickLook::Words); QTest::mouseClick(v, Qt::LeftButton, {}, at(.27, .22)); q->entry()->insert(uiLanguage() == "de" ? "Das behalten" : "Keep this one"); QTest::keyClick(q->entry(), Qt::Key_Return); q->pick(QuickLook::Pen); QTest::qWait(300); QVERIFY(q->grab().save(out + "/quicklook.png")); q->undo(); q->undo(); q->undo(); q->close();
    }
    void moreShots(const QString &h, const QString &p, const QString &out) { // PDF, Video, Dateiauswahl, Rueckfrage eines Agenten, Einstellungen
        const bool de = uiLanguage() == "de"; const QString d = QDir::homePath() + "/Documents", name = de ? "Mitgliedsantrag.pdf" : "Membership form.pdf"; QDir().mkpath(d); QCOMPARE(QProcess::execute("python3", {"-I", QFINDTESTDATA("form.py"), d + '/' + name, de ? "de" : "en"}), 0);
        const QImage hills(h + "/docs/hills.png"); QProcess::execute("ffmpeg", {"-v", "error", "-nostdin", "-y", "-loop", "1", "-i", h + "/docs/hills.png", "-f", "lavfi", "-i", "sine=d=24", "-vf", "scale=1920:-2,crop=1600:900:t*8:80", "-t", "24", "-r", "25", "-pix_fmt", "yuv420p", "-shortest", d + "/hike.mp4"});
        for (auto f : {"harbour.jpg", "lake.jpg", "sunset.png"}) hills.copy(QString(f) == "lake.jpg" ? 0 : 500, 0, 1300, 1000).save(p + '/' + f);
        qputenv("SNUFFLE_BIN", QFINDTESTDATA("../snuffle").toUtf8()); auto ql = [&] { QuickLook *q = nullptr; for (auto *x : qApp->topLevelWidgets()) if (auto *y = qobject_cast<QuickLook *>(x); y && y->isVisible()) q = y; return q; };
        { MainWindow w(d); w.resize(900, 600); w.show(); QTRY_COMPARE(w.left()->model()->rowCount(), 2); w.left()->focusView(); w.left()->select(name); QTest::keyClick(w.left()->view(), Qt::Key_Space); auto *q = ql(); QVERIFY(q); QTRY_COMPARE(q->pdf()->pages(), 2); q->edit(true); q->resize(980, 640); QTRY_COMPARE_WITH_TIMEOUT(q->fields().size(), 3, 8000); QTest::qWait(300); auto *v = q->pdf()->viewport();
          for (auto *x : q->fields()) { if (auto *e = qobject_cast<QLineEdit *>(x)) e->insert("Robin Berger"); if (auto *c = qobject_cast<QCheckBox *>(x)) c->click(); }
          auto at = [&](double x, double y) { const QRect r = q->pdf()->rect(0); return QPoint(int(r.x() + x * r.width()), int(r.y() + y * r.height())); };
          q->setColor("#ffd60a"); q->pick(QuickLook::Marker); QTest::mousePress(v, Qt::LeftButton, {}, at(.09, .232)); QTest::mouseMove(v, at(.4, .234)); QTest::mouseMove(v, at(.72, .236)); QTest::mouseRelease(v, Qt::LeftButton, {}, at(.72, .236)); QTest::qWait(900); QTRY_VERIFY(q->pdf()->rendered(0)); QTest::qWait(700); q->setFocus(); QTest::qWait(50); QVERIFY(q->grab().save(out + "/pdf.png"));
          while (q->dirty()) { q->undo(); if (q->fields().size()) break; } QTimer::singleShot(200, q, [] { if (auto *b = qobject_cast<Alert *>(qApp->activeModalWidget())) for (auto *x : b->buttons()) if (x->text().remove('&') == L("Don't save")) x->click(); }); q->close(); QTRY_VERIFY(!ql());
          Settings::self()->set("qlMute", false); Settings::self()->set("qlVolume", 0); w.left()->select("hike.mp4"); QTest::keyClick(w.left()->view(), Qt::Key_Space); q = ql(); QVERIFY(q); QTRY_VERIFY_WITH_TIMEOUT(q->player()->hasFrame() && q->player()->position() > .3, 8000); q->resize(980, 640); q->player()->seek(9); QTest::qWait(600); q->player()->setPaused(true); QTest::qWait(300); q->player()->setVolume(70); QTest::qWait(200); QVERIFY(q->grab().save(out + "/video.png")); q->close(); }
        { ChooserRequest q; q.dir = p; q.app = "Browser"; q.title = de ? "Bild hochladen" : "Upload a picture"; q.filters = {{de ? "Bilder" : "Images", {{1, "image/*"}}}, {de ? "Alle Dateien" : "All files", {{0, "*"}}}}; Chooser c(q); c.show(); QTRY_VERIFY(c.pane()->model()->rowCount() >= 4); c.pane()->select("lake.jpg"); QTRY_VERIFY(c.okButton()->isEnabled()); QTest::qWait(700); QVERIFY(c.grab().save(out + "/chooser.png")); }
        { auto *S = Settings::self(); auto *A = Agent::self(); DbConfig a; a.name = "shop"; a.kind = "sqlite"; a.db = h + "/shop.db"; a.agent = a.agentWrite = true; Db::save({a}); S->set("agent", true); S->set("agentDb", true); S->set("agentChange", "ask"); MainWindow w("db:shop"); w.resize(980, 620); w.show(); bool back = false;
          A->call("change_database", {{"database", "shop"}, {"sql", "UPDATE products SET price = 34.90 WHERE id = 1"}, {"reason", de ? "Du wolltest die Lampe günstiger machen." : "You asked me to lower the price of the lamp."}}, [&](QString, bool) { back = true; }, nullptr);
          QDialog *g = nullptr; QTRY_VERIFY([&] { for (auto *x : w.findChildren<QDialog *>()) if (x->isVisible()) g = x; return g != nullptr; }()); QTest::qWait(500); QVERIFY(g->grab().save(out + "/ask.png")); g->reject(); QTRY_VERIFY(back); S->set("agent", false); Db::save({}); }
        { MainWindow w(h); w.show(); auto *g = w.showSettings("Keyboard"); QTest::qWait(300); QVERIFY(g->grab().save(out + "/settings.png")); }
    }
    // Bilder fuer die Webseite: SNUFFLE_LANG=en QT_SCALE_FACTOR=2 SNUFFLE_WEB=ordner ./test website
    void website() {
        QString out = qEnvironmentVariable("SNUFFLE_WEB"); if (out.isEmpty()) QSKIP("nur Bildschirmfotos");
        auto *S = Settings::self(); QString h = QDir::homePath() + "/Projects/webshop", p = QDir::homePath() + "/Pictures";
        auto g = [&](QStringList a) { QProcess::execute("git", QStringList{"-C", h, "-c", "user.name=Demo", "-c", "user.email=demo@example.org"} + a); };
        auto fill = [&](const QString &f, int n) { put(f, QByteArray(n, 'x')); };
        for (auto n : {"src/cart.ts", "src/checkout.ts", "src/index.ts", "docs/plan.md", "public/logo.svg", "LICENSE", "package.json", "README.md", "server.ts", "tsconfig.json"}) put(h + '/' + n, "import { createServer } from 'node:http'\nimport { router } from './src'\n\nconst port = 8080\n\n// Every request goes through the router\ncreateServer((req, res) => {\n  router(req, res)\n}).listen(port, () => {\n  console.log('listening on', port)\n})\n");
        put(h + "/README.md", "# Webshop\n\nA small demo shop.\n"); fill(h + "/LICENSE", 1071); fill(h + "/public/logo.svg", 2310);
        QProcess p1; p1.start("sqlite3", {h + "/shop.db", "create table products(id integer primary key, name text not null, price real, stock integer, added text); insert into products(name,price,stock,added) values('Desk lamp',39.9,12,'2026-10-02'),('Notebook, dotted',6.5,240,'2026-10-02'),('Travel mug',18,57,'2026-10-14'),('Wool blanket',64,8,'2026-10-21'),('Plant pot, small',9.9,103,null),('Plant pot, large',22.5,31,null),('Candle, cedar',14,76,'2026-11-05'),('Wall clock',49,5,'2026-11-11'),('Tote bag',12,180,'2026-11-18'); create table customers(id integer primary key, name text); create table orders(id integer primary key, customer integer, total real); create table reviews(id integer primary key, product integer, stars integer);"}); QVERIFY(p1.waitForFinished());
        put(h + "/.gitignore", "shop.db\n"); QDir().mkpath(QDir::homePath() + "/srv.git"); QProcess::execute("git", {"-C", QDir::homePath() + "/srv.git", "init", "-q", "--bare", "-b", "main"});
        g({"init", "-q", "-b", "main"}); g({"add", "."}); g({"commit", "-qm", "Home page and cart"}); g({"remote", "add", "origin", QDir::homePath() + "/srv.git"}); g({"push", "-qu", "origin", "main"}); g({"push", "-q", "origin", "main:release/1.4"}); g({"push", "-q", "origin", "main:payments"}); g({"branch", "search"}); g({"branch", "dark-mode"}); g({"commit", "-q", "--allow-empty", "-m", "Shipping costs"});
        put(h + "/src/cart.ts", "export const cart = []\n"); put(h + "/package.json", "{ \"name\": \"webshop\" }\n"); fill(h + "/docs/sketch.pdf", 184320); Tags::write(h + "/server.ts", {"Red", "Blue"}); Tags::write(h + "/docs", {"Green"});
        fill(p + "/Holiday/beach.jpg", 9); fill(p + "/Mountains/a.jpg", 9); fill(p + "/backup.zip", 48123904); fill(p + "/harbour.jpg", 3423904); fill(p + "/lake.jpg", 2912345); fill(p + "/notes.txt", 812); fill(p + "/song.flac", 25123904); fill(p + "/sunset.png", 5123904); fill(p + "/video.mp4", 91123904); Tags::write(p + "/Holiday", {"Yellow"}); Tags::write(p + "/lake.jpg", {"Green"});
        S->set("sideDrives", false); S->set("statusBar", false);
        auto shot = [&](MainWindow &w, const QString &n) { QTest::qWait(700); QVERIFY(w.grab().save(out + '/' + n + ".png")); };
        S->set("startSplit", "on"); S->set("theme", "dark"); Theme::apply(*qApp);
        { MainWindow w(h); w.resize(1240, 640); w.show(); w.right()->go(p); QTRY_VERIFY(w.right()->model()->rowCount() == 9); QTRY_VERIFY(w.left()->model()->rowCount() > 5); w.left()->focusView(); w.left()->select("src"); QTest::keyClick(w.left()->view(), Qt::Key_Right); QTest::qWait(300); w.left()->select("server.ts"); shot(w, "split"); }
        S->set("startSplit", "off");
        { MainWindow w(h); w.resize(980, 620); w.show(); QTRY_VERIFY(w.left()->model()->rowCount() > 5); w.left()->focusView(); w.left()->select("src"); QTest::keyClick(w.left()->view(), Qt::Key_Right); w.showPanel(1); shot(w, "git"); }
        { MainWindow w(h); w.resize(980, 620); w.show(); w.showPanel(0); QTRY_VERIFY(w.left()->model()->rowCount() > 5); w.left()->focusView(); w.left()->select("server.ts"); shot(w, "finder"); }
        { MainWindow w(h + "/shop.db"); w.resize(980, 620); w.show(); auto *v = w.left()->db(); QVERIFY(v); QTRY_COMPARE(v->tables()->count(), 4); v->tables()->setCurrentRow(2); emit v->tables()->itemClicked(v->tables()->item(2)); QTRY_COMPARE(v->model()->rowCount(), 9); if (w.findChild<Preview *>()) w.showPanel(-1); shot(w, "database"); }
        S->set("look", "flat"); S->set("windowStyle", "right"); Theme::apply(*qApp);
        { MainWindow w(h); w.resize(980, 620); w.show(); QTRY_VERIFY(w.left()->model()->rowCount() > 5); w.left()->focusView(); w.left()->select("server.ts"); shot(w, "flat"); }
        S->set("look", "mac"); S->set("windowStyle", "none"); S->set("bgColor", "#241a35"); S->set("sideColor", "#2f2147"); S->set("folderColor", "#ff8ad1"); S->set("accent", "#e0479e"); S->set("sideServers", false); S->set("sideDbs", false); S->set("tbSearch", false); Theme::apply(*qApp);
        { MainWindow w(h); w.resize(980, 620); w.show(); QTRY_VERIFY(w.left()->model()->rowCount() > 5); w.left()->focusView(); w.left()->select("server.ts"); shot(w, "custom"); }
        for (auto k : {"bgColor", "sideColor", "folderColor"}) S->set(k, ""); for (auto k : {"sideServers", "sideDbs", "tbSearch"}) S->set(k, true); S->set("windowStyle", "right");
        S->set("look", "expressive"); S->set("accent", "auto"); Theme::apply(*qApp);
        { MainWindow w(h); w.resize(980, 620); w.show(); QTRY_VERIFY(w.left()->model()->rowCount() > 5); w.left()->focusView(); w.left()->select("server.ts"); shot(w, "expressive"); }
        S->set("look", "mac"); S->set("accent", "#0a7aff"); S->set("windowStyle", "mac"); Theme::apply(*qApp); quickShot(h, out); moreShots(h, p, out);
    }
    // Bilder der Git-Ansicht fuer die Website: Aenderungen und Konflikt
    void websiteGit() {
        const QString out = qEnvironmentVariable("SNUFFLE_WEB"); if (out.isEmpty()) QSKIP("nur Bildschirmfotos");
        put(QDir::homePath() + "/.gitconfig", "[user]\nname=Demo\nemail=demo@example.org\n"); qputenv("GIT_CONFIG_GLOBAL", (QDir::homePath() + "/.gitconfig").toUtf8());
        const QString h = QDir::homePath() + "/Projects/webshop"; auto g = [&](QStringList a) { QProcess::execute("git", QStringList{"-C", h} + a); };
        const QByteArray code = "import { round } from './math'\n\nexport const tax = 0.19\nexport const shipping = 4.9\n\nexport function price(net) {\n  return net * (1 + tax)\n}\n\nexport function total(items) {\n  let sum = 0\n  for (const item of items) {\n    sum += price(item.net)\n  }\n  return sum + shipping\n}\n";
        for (auto n : {"src/checkout.ts", "src/index.ts", "server.ts"}) put(h + '/' + n, "export {}\n"); put(h + "/src/cart.ts", code); put(h + "/README.md", "# Webshop\n"); g({"init", "-q", "-b", "main"}); g({"add", "."}); g({"commit", "-qm", "Home page and cart"});
        g({"switch", "-qc", "discount"}); put(h + "/src/cart.ts", QByteArray(code).replace("tax = 0.19", "tax = 0.16").replace("return sum + shipping", "return sum * 0.9 + shipping")); g({"commit", "-qam", "Discount"}); g({"switch", "-q", "main"});
        const QByteArray mine = QByteArray(code).replace("tax = 0.19", "tax = 0.07").replace("net * (1 + tax)", "round(net * (1 + tax))").replace("return sum + shipping", "return sum > 50 ? sum : sum + shipping"); put(h + "/src/cart.ts", mine); put(h + "/README.md", "# Webshop\n\nA small demo shop.\n");
        auto *S = Settings::self(); S->set("sideDrives", false); S->set("statusBar", false); S->set("theme", "dark"); S->set("windowStyle", "mac"); S->set("gitScanRoot", QDir::homePath() + "/Projects"); Theme::apply(*qApp);
        MainWindow w(h); w.resize(980, 620); w.show(); w.showPanel(1); auto *p = w.gitPanel(); auto *v = w.diffView(); auto idle = [&] { QTest::qWait(100); QTRY_VERIFY(!p->busy() && !p->picking() && !v->loading()); QTest::qWait(500); }; QTRY_COMPARE(p->state().files.size(), 2); p->findChild<QTabBar *>()->setCurrentIndex(1);
        p->showFiles({"src/cart.ts"}); idle(); v->text()->setUnit(1); QTest::keyClick(v->text(), Qt::Key_Space); idle(); QVERIFY(w.grab().save(out + "/changes.png"));
        p->commit("Round prices"); idle(); g({"commit", "-qam", "Lower tax"}); p->merge("discount"); idle(); QCOMPARE(p->state().busy, "merge"); p->showFiles({"src/cart.ts"}); idle(); QCOMPARE(v->text()->units().size(), 2); v->text()->setFocus(); v->text()->setUnit(0); QTest::keyClick(v->text(), Qt::Key_1); idle(); QVERIFY(w.grab().save(out + "/conflict.png"));
        qputenv("GIT_CONFIG_GLOBAL", "/dev/null");
    }
    // S3 ueber rclone. Ohne SNUFFLE_S3 (Adresse eines Testservers mit Schluessel test/testtest) startet der Test rclones eigenen Server
    void s3() {
        // Angaben ueberstehen das Speichern, der geheime Schluessel ist nie dabei
        S3::Config c; c.name = "Mein /Speicher + 1"; c.provider = "other"; c.region = "eu"; c.key = "te st&=%+"; c.bucket = "a.b-c"; c.endpoint = "https://s3.example.org:9000"; auto e = S3::Config::from(c.uri()); QCOMPARE(e.name, "Mein Speicher + 1"); QCOMPARE(e.key, c.key); QCOMPARE(e.bucket, c.bucket); QCOMPARE(e.endpoint, c.endpoint); QVERIFY(e.save); QCOMPARE(e.mountPoint(), s3Root() + "/bucket/Mein Speicher + 1");
        QCOMPARE(S3::cleanName("../../x"), ".. x"); QCOMPARE(S3::cleanName(".."), ""); QVERIFY(isRemotePath(e.mountPoint())); QVERIFY(isBucketPath(s3Root() + "/account/N/bilder")); QVERIFY(!isBucketPath(s3Root() + "/account/N/bilder/x")); QVERIFY(!isBucketPath(s3Root() + "/bucket/N/x"));
        QVERIFY(S3::explain("2026/01/01 10:00:00 ERROR : StatusCode: 403, AccessDenied", c).contains("a.b-c"));
        const QString rc = S3::program(); if (rc.isEmpty() || !QFileInfo("/dev/fuse").isWritable() || !QFileInfo(s3Root().section('/', 0, 3)).isWritable()) QSKIP("rclone oder FUSE fehlt");
        QProcess srv; QString at = qEnvironmentVariable("SNUFFLE_S3"); auto stop = qScopeGuard([&] { srv.kill(); srv.waitForFinished(); });
        if (at.isEmpty()) {
            QTcpServer free; QVERIFY(free.listen(QHostAddress::LocalHost)); const QString where = "127.0.0.1:" + QString::number(free.serverPort()); free.close(); at = "http://" + where; qputenv("RCLONE_S3_DIRECTORY_MARKERS", "false"); // rclones Server kennt die Ordner-Marken nicht
            QDir().mkpath(r + "/srv/fotos"); srv.start(rc, {"serve", "s3", r + "/srv", "--addr", where, "--auth-key", "test,testtest", "--config", ""}); if (!srv.waitForStarted() || srv.waitForFinished(700)) QSKIP("dieses rclone hat keinen S3-Server");
        }
        c = {}; c.name = "test-" + QString::number(QCoreApplication::applicationPid()); c.provider = "other"; c.endpoint = at; c.region = "us-east-1"; c.key = "test"; c.save = false; const QString m = c.mountPoint();
        S3::Trouble t; QString err; bool done; auto go = [&](const S3::Config &k, const QString &pw) { done = false; S3::connect(this, k, pw, [&](S3::Trouble x, QString y) { t = x; err = y; done = true; }); QTRY_VERIFY_WITH_TIMEOUT(done, 60000); };
        auto off = qScopeGuard([&] { QProcess::execute("fusermount3", {"-uz", m}); });
        go(c, {}); QCOMPARE(t, S3::Secret); if (qEnvironmentVariableIsEmpty("SNUFFLE_S3")) { go(c, "falsch"); QCOMPARE(t, S3::Secret); QCOMPARE(err, L("The access key or the secret key is wrong.")); }
        { auto x = c; x.bucket = "gibtsnicht"; go(x, "testtest"); QCOMPARE(t, S3::Other); QVERIFY2(err.contains("gibtsnicht"), qPrintable(err)); x = c; x.endpoint = "http://127.0.0.1:1"; go(x, "testtest"); QCOMPARE(t, S3::Other); QVERIFY2(err.contains("127.0.0.1:1"), qPrintable(err)); QVERIFY(!S3::mounted(x.mountPoint())); }
        go(c, "testtest"); QCOMPARE(err, ""); QCOMPARE(t, S3::None); QVERIFY(S3::mounted(m)); go(c, "testtest"); QCOMPARE(t, S3::None); // schon da
        const QString b = m + "/fotos"; auto ok = [&] { waitOps(); const QString x = errs.join(';'); errs.clear(); return x; }; errs.clear();
        QByteArray big(12 << 20, 'x'); for (int i = 0; i < big.size(); i += 4097) big[i] = char(i); put(r + "/hoch/ä ö.txt", "hallo"); put(r + "/hoch/unter/gross.bin", big); put(r + "/einzeln.txt", "eins");
        Ops::self()->transfer({r + "/hoch"}, b, false); QCOMPARE(ok(), ""); QCOMPARE(get(b + "/hoch/ä ö.txt"), "hallo"); QVERIFY(get(b + "/hoch/unter/gross.bin") == big);
        Ops::self()->transfer({r + "/einzeln.txt"}, b, true); QCOMPARE(ok(), ""); QVERIFY(!QFile::exists(r + "/einzeln.txt")); QCOMPARE(get(b + "/einzeln.txt"), "eins");
        Ops::self()->rename(b + "/hoch", "neu"); QCOMPARE(ok(), ""); QVERIFY(get(b + "/neu/unter/gross.bin") == big); QVERIFY(!QFile::exists(b + "/hoch"));
        // Ersetzen fragt nach, weil es keinen Papierkorb gibt; ohne Ja bleibt die alte Fassung
        put(r + "/einzeln.txt", "zwei"); int asked = 0; auto *ops = Ops::self(); ops->onConflict = [](auto &, bool *) { return Conflict::Replace; }; ops->onNoTrash = [&](auto &, bool *) { ++asked; return asked == 1 ? Conflict::Skip : Conflict::Replace; };
        ops->transfer({r + "/einzeln.txt"}, b, false); QCOMPARE(ok(), ""); QCOMPARE(get(b + "/einzeln.txt"), "eins"); ops->transfer({r + "/einzeln.txt"}, b, false); QCOMPARE(ok(), ""); QCOMPARE(asked, 2); QCOMPARE(get(b + "/einzeln.txt"), "zwei"); ops->onConflict = ops->onNoTrash = nullptr;
        { QFile f(b + "/einzeln.txt"); QVERIFY(f.open(QIODevice::ReadWrite)); f.write("Z"); f.close(); QCOMPARE(get(b + "/einzeln.txt"), "Zwei"); } // andere Programme bearbeiten an Ort und Stelle
        ops->trash({b + "/einzeln.txt"}); QVERIFY(!ok().isEmpty()); QVERIFY(QFile::exists(b + "/einzeln.txt")); QCOMPARE(QDir(b).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList({"einzeln.txt", "neu"}));
        // Buckets bleiben stehen
        ops->remove({b}); QVERIFY(ok().contains("fotos")); ops->rename(b, "x"); QVERIFY(!ok().isEmpty()); ops->mkdir(m + "/neuerbucket"); QVERIFY(!ok().isEmpty()); ops->transfer({r + "/hoch"}, m, false); QVERIFY(!ok().isEmpty()); ops->transfer({b}, r, true); QVERIFY(!ok().isEmpty()); QVERIFY(QFile::exists(b + "/einzeln.txt")); QCOMPARE(QDir(m).entryList(QDir::Dirs | QDir::NoDotAndDotDot), QStringList{"fotos"});
        ops->remove({b + "/neu"}); QCOMPARE(ok(), ""); QVERIFY(!QFile::exists(b + "/neu"));
        // Faellt der Server weg, gilt ein Verschieben nicht als gelungen und das Original bleibt
        if (srv.state() == QProcess::Running) { srv.kill(); srv.waitForFinished(); put(r + "/wichtig.txt", "wichtig"); ops->transfer({r + "/wichtig.txt"}, b, true); QTRY_VERIFY_WITH_TIMEOUT(ops->active().isEmpty(), 60000); QVERIFY(!ok().isEmpty()); QCOMPARE(get(r + "/wichtig.txt"), "wichtig"); }
        else { ops->mkdir(b + "/leer"); QCOMPARE(ok(), ""); done = false; S3::disconnect(this, c, [&](QString x) { err = x; done = true; }); QTRY_VERIFY(done); QCOMPARE(err, ""); go(c, "testtest"); QVERIFY(QFileInfo(b + "/leer").isDir()); } // leere Ordner bleiben
        done = false; S3::disconnect(this, c, [&](QString x) { err = x; done = true; }); QTRY_VERIFY_WITH_TIMEOUT(done, 20000); QCOMPARE(err, ""); QVERIFY(!S3::mounted(m)); QVERIFY(!QFile::exists(m)); qunsetenv("RCLONE_S3_DIRECTORY_MARKERS");
    }
    // Dialog, Seitenleiste und Vorschau. Verbinden nur mit eigenem Testserver in SNUFFLE_S3
    void s3Window() {
        if (S3::program().isEmpty()) { QDir().mkpath(r + "/bin"); put(r + "/bin/rclone", "#!/bin/sh\nexit 1\n"); QFile::setPermissions(r + "/bin/rclone", QFile::Permissions(0x7755)); qputenv("PATH", (r + "/bin:" + qEnvironmentVariable("PATH")).toUtf8()); }
        QSettings().setValue("servers", QStringList()); QSettings().setValue("sideHidden", QStringList()); const QString at = qEnvironmentVariable("SNUFFLE_S3"), out = qEnvironmentVariable("SNUFFLE_SHOTS"); MainWindow w(r); w.show();
        auto form = [&](std::function<void(QDialog *, QPushButton *)> fn) { bool hit = false; QTimer::singleShot(150, this, [&] { auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget()); if (!d || d->objectName() != "server") return; hit = true; QPushButton *ok = nullptr; auto *bb = d->findChild<QDialogButtonBox *>(); for (auto *b : bb->buttons()) if (bb->buttonRole(b) == QDialogButtonBox::AcceptRole) ok = qobject_cast<QPushButton *>(b); fn(d, ok); if (d->isVisible()) d->reject(); }); w.action("server")->trigger(); return hit; };
        auto pick = [](QDialog *d, const char *box, const char *v) { auto *c = d->findChild<QComboBox *>(box); c->setCurrentIndex(c->findData(v)); }; auto type = [](QDialog *d, const char *n, const QString &t) { d->findChild<QLineEdit *>(n)->setText(t); };
        QVERIFY(form([&](QDialog *d, QPushButton *ok) {
            QVERIFY(!ok->isEnabled()); QVERIFY(!d->findChild<QLineEdit *>("key")->isVisible()); pick(d, "kind", "s3"); QVERIFY(d->findChild<QComboBox *>("place")->isVisible()); QVERIFY(!d->findChild<QLineEdit *>("endpoint")->isVisible()); type(d, "key", "ABCDEF123456"); QVERIFY(!ok->isEnabled()); type(d, "secret", "geheim"); QVERIFY(ok->isEnabled());
            if (!out.isEmpty()) { QTest::qWait(150); d->grab().save(out + "/s3.png"); } pick(d, "provider", "r2"); QVERIFY(!ok->isEnabled()); type(d, "endpoint", "konto.r2.cloudflarestorage.com"); QVERIFY(ok->isEnabled()); type(d, "endpoint", "https://a:b@c"); QVERIFY(!ok->isEnabled()); pick(d, "kind", "sftp"); QVERIFY(!ok->isEnabled()); }));
        QVERIFY(QSettings().value("servers").toStringList().isEmpty()); if (at.isEmpty()) return;
        const QString name = "fenster-" + QString::number(QCoreApplication::applicationPid()), m = s3Root() + "/bucket/" + name; auto off = qScopeGuard([&] { QProcess::execute("fusermount3", {"-uz", m}); });
        QVERIFY(form([&](QDialog *d, QPushButton *ok) { pick(d, "kind", "s3"); pick(d, "provider", "other"); type(d, "endpoint", at); type(d, "key", "test"); type(d, "secret", "testtest"); type(d, "bucket", "fotos"); type(d, "name", name); d->findChild<QCheckBox *>("save")->setChecked(false); ok->click(); }));
        QTRY_COMPARE_WITH_TIMEOUT(w.left()->dir(), m, 40000); auto l = QSettings().value("servers").toStringList(); QCOMPARE(l.size(), 1); QVERIFY(!l[0].contains("testtest")); QVERIFY(!w.sidebar()->findItems(name, Qt::MatchExactly).isEmpty());
        QImage im(40, 30, QImage::Format_RGB32); im.fill(Qt::red); im.save(m + "/bild.png"); w.left()->reload(); QTRY_VERIFY(w.left()->model()->rowCount() >= 1); w.left()->select("bild.png"); auto en = *w.left()->current(); auto c = std::make_shared<std::atomic<bool>>(false); QVERIFY(Preview::make(en, c, false).img.isNull()); QVERIFY(!Preview::make(en, c).img.isNull()); if (!out.isEmpty()) { QTest::qWait(500); w.grab().save(out + "/s3-fenster.png"); }
        // Entf loescht endgueltig und sagt das auch
        QString said; QTimer::singleShot(200, this, [&] { auto *b = qobject_cast<Alert *>(QApplication::activeModalWidget()); if (!b) return; for (auto *x : b->findChildren<QLabel *>()) said += x->text(); b->buttons().last()->click(); }); w.action("trash")->trigger(); QVERIFY2(said.contains("S3"), qPrintable(said)); waitOps(); QVERIFY(!QFile::exists(m + "/bild.png")); QVERIFY(!QFile::exists(m + "/.Trash-1000"));
        w.left()->go(r); QTRY_COMPARE(w.left()->dir(), r); bool done = false; QString err; S3::disconnect(this, S3::Config::from(l[0]), [&](QString e) { err = e; done = true; }); QTRY_VERIFY_WITH_TIMEOUT(done, 20000); QCOMPARE(err, ""); QSettings().setValue("servers", QStringList());
    }
    // Manche Desktops malen bunte Symbole auf Abbrechen und OK; Qt setzt sie beim Stilwechsel wieder ein
    void plainButtons() {
        struct Icons : QProxyStyle { using QProxyStyle::QProxyStyle; int styleHint(StyleHint h, const QStyleOption *o, const QWidget *w, QStyleHintReturn *r) const override { return h == SH_DialogButtonBox_ButtonsHaveIcons ? 1 : QProxyStyle::styleHint(h, o, w, r); } };
        const QString was = qApp->style()->name(); qApp->setStyle(new Icons(was)); auto back = qScopeGuard([&] { qApp->setStyle(was); Theme::apply(*qApp); });
        QDialog d; auto *l = new QFormLayout(&d); d.ensurePolished(); auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); l->addRow(bb);
        d.show(); QTest::qWait(50); for (auto *b : bb->buttons()) QVERIFY(b->icon().isNull()); Theme::apply(*qApp); QTest::qWait(50); for (auto *b : bb->buttons()) QVERIFY(b->icon().isNull());
    }
    // Fenster zu, waehrend git oder gh noch laufen: danach darf niemand mehr etwas hineinschreiben
    void closeWhileBusy() {
        put(r + "/bin/gh", "#!/bin/sh\nexec sleep 5\n"); put(r + "/bin/git", "#!/bin/sh\nexec sleep 5\n"); for (auto n : {"gh", "git"}) QFile::setPermissions(r + "/bin/" + n, QFile::Permissions(0x7755)); const QByteArray was = qgetenv("PATH"); qputenv("PATH", (r + "/bin:").toUtf8() + was); auto back = qScopeGuard([&] { qputenv("PATH", was); });
        int late = 0; QElapsedTimer t; t.start(); { QWidget w; Git::ghReady(&w, [&](auto) { ++late; }); Git::ghList(&w, [&](auto, auto) { ++late; }); Git::run(&w, r, {"x"}, [&](auto, auto) { ++late; }); QTest::qWait(100); QCOMPARE(late, 0); }
        QTest::qWait(200); QCOMPARE(late, 0); QVERIFY2(t.elapsed() < 3000, "Schliessen darf nicht warten");
    }
    void remote() { // SNUFFLE_URI=ftp://… oder sftp://… auf einen Wegwerf-Server
        QString uri = qEnvironmentVariable("SNUFFLE_URI"); if (uri.isEmpty()) QSKIP("kein Testserver");
        auto *m = Remote::self(); QStringList log; QString path, err; bool done = false;
        m->onQuestion = [&](const QString &q, const QStringList &c) { log << "Frage: " + q.left(90).simplified() + " " + c.join('|'); return 0; };
        m->onPassword = [&](const QString &q, bool, QString *u, QString *p) { log << "Passwort: " + q.left(90).simplified(); *u = "tester"; *p = "geheim"; return true; };
        m->mount(uri, [&](QString p, QString e) { path = p; err = e; done = true; });
        QTRY_VERIFY_WITH_TIMEOUT(done, 20000); qInfo().noquote() << "Pfad:" << path << "Fehler:" << err << log;
        if (qEnvironmentVariableIsSet("SNUFFLE_NOFUSE")) { QVERIFY(err.isEmpty() || err.contains("gvfsd-fuse")); return; }
        QVERIFY2(err.isEmpty(), qPrintable(err)); QVERIFY(isRemotePath(path));
        put(r + "/hoch/ä.txt", "hallo server"); QDir().mkpath(r + "/runter");
        Ops::self()->transfer({r + "/hoch"}, path, false); waitOps(); QString e1 = errs.join(';');
        auto c = std::make_shared<std::atomic<bool>>(false); QStringList n; for (auto &e : loadDir(path, false, ColName, Qt::AscendingOrder, c).entries) n << e.name;
        Ops::self()->rename(path + "/hoch", "neu"); waitOps(); QString e2 = errs.join(';');
        Ops::self()->transfer({path + "/neu"}, r + "/runter", false); waitOps(); QString e3 = errs.join(';');
        Ops::self()->remove({path + "/neu"}); waitOps(); QString e4 = errs.join(';');
        done = false; m->unmount(path, [&](QString e) { err = e; done = true; }); QTRY_VERIFY_WITH_TIMEOUT(done, 10000);
        QCOMPARE(QStringList({e1, e2, e3, e4, err}).join('|'), "||||"); QVERIFY(n.contains("hoch")); QCOMPARE(get(r + "/runter/neu/ä.txt"), "hallo server");
    }
    void dbLinks() {
        struct { const char *in, *kind, *user, *pw, *host, *port, *db, *ssl; } t[] = {
            {"postgresql://lian:npg_x1@ep-cool-1-pooler.eu-central-1.aws.neon.tech/neondb?sslmode=require&channel_binding=require", "postgres", "lian", "npg_x1", "ep-cool-1-pooler.eu-central-1.aws.neon.tech", "5432", "neondb", "require"},
            {"psql 'postgresql://lian:npg_x1@ep-cool-1.aws.neon.tech/neondb?sslmode=require'", "postgres", "lian", "npg_x1", "ep-cool-1.aws.neon.tech", "5432", "neondb", "require"},
            {"postgresql://postgres.abc:[YOUR-PASSWORD]@aws-0-eu-central-1.pooler.supabase.com:6543/postgres?pgbouncer=true", "postgres", "postgres.abc", "", "aws-0-eu-central-1.pooler.supabase.com", "6543", "postgres", "auto"},
            {"DATABASE_URL=\"postgres://u:p%40%20w@db.example.org/x\"", "postgres", "u", "p@ w", "db.example.org", "5432", "x", "auto"},
            {"postgres://u:a@b:c/d#1@h.example/x", "postgres", "u", "a@b:c/d#1", "h.example", "5432", "x", "auto"},
            {"mysql://u:pscale_pw_1@aws.connect.psdb.cloud/shop?sslaccept=strict", "mysql", "u", "pscale_pw_1", "aws.connect.psdb.cloud", "3306", "shop", "verify"},
            {"postgres://[::1]:5433/x", "postgres", "", "", "::1", "5433", "x", "auto"}, {"sqlite:///home/a/b%20c.db", "sqlite", "", "", "", "", "/home/a/b c.db", "auto"}, {"file:/tmp/x.db?mode=ro", "sqlite", "", "", "", "", "/tmp/x.db", "auto"}};
        for (auto &x : t) { DbConfig c; QString pw, e = Db::parse(x.in, &c, &pw); QVERIFY2(e.isEmpty(), x.in); QCOMPARE((QStringList{c.kind, c.user, pw, c.host, c.port, c.db, c.ssl}), (QStringList{x.kind, x.user, x.pw, x.host, x.port, x.db, x.ssl})); QVERIFY(!c.extra.contains("pgbouncer")); }
        DbConfig c; QString pw; for (auto x : {"hallo", "https://x.de", "postgres://", "sqlite:x.db"}) QVERIFY2(!Db::parse(x, &c, &pw).isEmpty(), x);
        Db::parse(t[0].in, &c, &pw); QCOMPARE(c.name, "Neon: neondb"); QCOMPARE(c.extra, "channel_binding=require"); QCOMPARE(Db::provider("x.neon.tech.evil.com"), "");
        for (auto x : {"select 1", " -- a\n /* b */ WITH x AS (SELECT 1) SELECT * FROM x", "SHOW tables"}) QVERIFY2(Db::onlyReads(x), x);
        for (auto x : {"DELETE FROM a", "/* select */ drop table a", "selectx", "", "SET x = 1", "COPY a TO PROGRAM 'x'", "PRAGMA writable_schema=1"}) QVERIFY2(!Db::onlyReads(x), x);
        Db::save({{"A", "postgres", "h", "1", "d", "u", "auto", "", true}}); QVERIFY(Db::remember(Db::load()[0], "geheim123").isEmpty()); QSettings().sync(); QVERIFY(!get(QSettings().fileName()).contains("geheim123")); QCOMPARE(Db::password(Db::load()[0]), "geheim123");
        Db::forget(Db::load()[0]); QCOMPARE(Db::password(Db::load()[0]), ""); Db::save({});
    }
    void keyring() { // nur in einer eigenen D-Bus-Sitzung
        if (!qEnvironmentVariableIsSet("SNUFFLE_KEYRING")) QSKIP("kein Test-Schluesselbund");
        DbConfig c{"A", "postgres", "h", "1", "d", "u", "auto", "", true}, other = c; other.user = "x"; QCOMPARE(Db::password(other), "");
        if (qEnvironmentVariable("SNUFFLE_KEYRING") == "1") { QCOMPARE(Db::password(c), ""); QCOMPARE(Db::remember(c, "gehäim 1"), ""); return; } // zweiter Lauf liest
        QCOMPARE(Db::password(c), "gehäim 1"); Db::forget(c); QCOMPARE(Db::password(c), "");
    }
    // Bearbeiten ueber die Ansicht, gleich fuer alle Datenbanken
    void editRows(DbView *v, const QString &table, const QString &name) {
        for (int i = 0; i < v->tables()->count(); ++i) if (v->tables()->item(i)->text() == table) { v->tables()->setCurrentRow(i); QTest::keyClick(v->tables(), Qt::Key_Return); }
        QTRY_VERIFY(v->canEdit()); QTRY_VERIFY(v->model()->columnCount() > 0); QTest::qWait(150); const int n = v->model()->rowCount(), c = v->model()->r.cols.indexOf(name); QVERIFY(c > 0);
        QVERIFY(v->model()->editable.isEmpty()); v->insertRow({{name, "nein"}}); QTest::qWait(300); QVERIFY(!v->statusText().contains("Zeilen")); // ohne Erlaubnis bleibt alles, wie es ist
        v->allowWriting(true); QTRY_VERIFY(v->model()->editable.contains(c));
        const QString odd = "O'Brien \\ \"x\"; DROP TABLE a; -- ä😀"; v->insertRow({{name, odd}}); QTRY_COMPARE(v->model()->rowCount(), n + 1); int row = -1; for (int i = 0; i <= n; ++i) if (v->model()->r.rows[i][c] == odd) row = i; QVERIFY(row >= 0);
        v->model()->setData(v->model()->index(row, c), "neu\\'", Qt::EditRole); QTRY_COMPARE(v->model()->r.rows.value(row).value(c), "neu\\'"); for (int i = 0; i <= n; ++i) if (i != row) QVERIFY(v->model()->r.rows[i][c] != "neu\\'");
        v->deleteRows({row}); QTRY_COMPARE(v->model()->rowCount(), n); v->allowWriting(false); QTRY_VERIFY(v->model()->editable.isEmpty());
        v->runSql("DELETE FROM " + table); QTRY_VERIFY(!v->statusText().contains("Läuft") && !v->statusText().contains("ausgeführt")); QTest::qWait(200); v->runSql("SELECT count(*) FROM " + table); QTRY_COMPARE(v->model()->r.rows.value(0).value(0), QString::number(n));
    }
    void sqlite() {
        QString f = r + "/laden 1.sqlite"; QProcess p; p.start("sqlite3", {f, "create table ware(id integer primary key, name text not null, preis real default 1.5); insert into ware(name) values('a'),('b'); create table \"o'dd\"\"\"(x); insert into \"o'dd\"\"\" values(null),(x'00ff'),('');"}); QVERIFY(p.waitForFinished()); QCOMPARE(p.exitCode(), 0);
        put(r + "/kein.db", "SQLite? nein"); QVERIFY(Db::isSqlite(f)); QVERIFY(!Db::isSqlite(r + "/kein.db"));
        MainWindow w(f); w.resize(1200, 700); w.show(); auto *v = w.left()->db(); QVERIFY(v); QTRY_COMPARE(v->tables()->count(), 2); QCOMPARE(w.left()->title(), "laden 1.sqlite");
        QCOMPARE(v->tables()->item(0)->text(), "o'dd\""); v->tables()->setCurrentRow(0); QTest::keyClick(v->tables(), Qt::Key_Return); QTRY_COMPARE(v->model()->rowCount(), 3); QVERIFY(v->model()->r.rows[0][0].isNull()); QCOMPARE(v->model()->r.rows[1][0], "0x00ff"); QVERIFY(!v->model()->r.rows[2][0].isNull()); QVERIFY(!v->canEdit());
        editRows(v, "ware", "name"); w.grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + "/sqlite.png");
        v->runSql("WITH RECURSIVE x(n) AS (SELECT 1 UNION ALL SELECT n+1 FROM x) SELECT count(*) FROM x"); QTest::qWait(200); v->findChildren<QPushButton *>(); for (auto *b : v->findChildren<QPushButton *>()) if (b->text() == L("Cancel")) b->click(); QTRY_VERIFY(v->statusText().contains("interrupted"));
        w.left()->up(); QTRY_COMPARE(w.left()->loc(), r);
    }
    void mysql() {
        QString port = qEnvironmentVariable("SNUFFLE_MYSQL"); if (port.isEmpty()) QSKIP("kein Testserver");
        DbConfig c; QString pw; QCOMPARE(Db::parse("mysql://t:p@ss:w/rt@127.0.0.1:" + port + "/laden", &c, &pw), ""); c.name = "Laden"; Db::save({c}); QCOMPARE(pw, "p@ss:w/rt"); columnsOf(c, pw); QVERIFY(!QTest::currentTestFailed());
        MainWindow w(r); w.resize(1200, 700); w.show(); w.left()->openDb("db:Laden", pw); auto *v = w.left()->db(); QTRY_COMPARE_WITH_TIMEOUT(v->tables()->count(), 1, 8000); QCOMPARE(v->tables()->item(0)->text(), "ware");
        v->runSql("SELECT * FROM ware"); QTRY_COMPARE(v->model()->rowCount(), 300); QCOMPARE(v->model()->r.rows[0][3], "0x00ff"); QCOMPARE(v->model()->r.rows[1][2], "1.00");
        for (auto x : {"DROP TABLE ware", "/* a */ ALTER TABLE ware ADD x int", "TRUNCATE ware", "SET autocommit=1", "CREATE TABLE neu(a int)", "SELECT 1; DROP TABLE ware", "/*! DROP TABLE ware */", "WITH a AS (SELECT 1) DELETE FROM ware"}) { v->runSql("SELECT 1"); QTRY_COMPARE(v->model()->rowCount(), 1); v->runSql(x); QTest::qWait(150); QVERIFY2(!v->statusText().contains("Zeilen geändert"), x); }
        { auto d = DbDriver::make("mysql"); bool need; QCOMPARE(d->open(c, pw, &need), ""); QCOMPARE(d->run("SELECT count(*) FROM ware", 10, false).rows.value(0).value(0), "300"); QCOMPARE(d->run("SHOW TABLES", 10, false).rows.size(), 1); }
        v->runSql("SELECT id FROM ware ORDER BY id DESC LIMIT 100"); QTRY_COMPARE(v->model()->rowCount(), 100); w.grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + "/mysql.png");
        Settings::self()->set("dbPage", 1000); editRows(v, "ware", "name");
        v->runSql("SELECT SLEEP(20)"); QTest::qWait(300); QElapsedTimer t; t.start(); for (auto *b : v->findChildren<QPushButton *>()) if (b->text() == L("Cancel")) b->click(); QTRY_VERIFY_WITH_TIMEOUT(!v->statusText().contains("…"), 5000); QVERIFY(t.elapsed() < 5000);
        v->runSql("SELECT a.id FROM ware a, ware b, ware c"); QTRY_COMPARE_WITH_TIMEOUT(v->model()->rowCount(), 5000, 8000);
        w.left()->openDb("db:Laden", {}); QTRY_COMPARE(v->tables()->count(), 1); // Passwort bleibt fuer die Sitzung bekannt
    }
    void pgEdit() { // direkt und hinter PgBouncer im Transaktionsmodus wie bei Neon und Supabase
        QString sock = qEnvironmentVariable("SNUFFLE_PGSOCK"); if (sock.isEmpty()) QSKIP("kein Testserver");
        Db::save({{"Direkt", "postgres", sock, "54329", "rw", "tester"}, {"Pooler", "postgres", "127.0.0.1", "54330", "rw", "tester"}});
        for (QString n : {"Direkt", "Pooler"}) {
            MainWindow w("db:" + n); w.show(); auto *v = w.left()->db(); QTRY_VERIFY2(v->tables()->count() == 1, qPrintable(n + v->statusText())); editRows(v, "notizen", "titel");
            QCOMPARE(v->model()->r.rows[0][0], "0"); QCOMPARE(v->columns().size(), 0);
            for (auto x : {"COMMIT; DELETE FROM notizen", "/* a */ SET TRANSACTION READ WRITE; DELETE FROM notizen", "SELECT 1; end; DROP TABLE notizen"}) { v->runSql(x); QTRY_VERIFY2(v->statusText().contains("Nur Lesen"), qPrintable(v->statusText())); }
            for (auto x : {"DROP TABLE notizen", "BEGIN; DELETE FROM notizen; ", "TRUNCATE notizen", "SELECT nextval('notizen_id_seq')"}) { v->runSql(x); QTRY_VERIFY2(v->statusText().contains("read-only"), qPrintable(v->statusText())); v->runSql("SELECT count(*) FROM notizen"); QTRY_COMPARE(v->model()->r.rows.value(0).value(0), "0"); }
            v->runSql("SELECT pg_terminate_backend(pg_backend_pid())"); QTest::qWait(400); v->runSql("SELECT 7"); QTRY_COMPARE(v->model()->r.rows.value(0).value(0), "7"); // eingeschlafene Verbindung
        }
        auto d = DbDriver::make("postgres"); bool need; QCOMPARE(d->open(Db::load()[1], {}, &need), ""); QVERIFY(!d->run("SELECT 1; DELETE FROM notizen", 10, false, true).error.isEmpty()); QCOMPARE(d->run("SELECT 5", 10, false, true).rows.value(0).value(0), "5");
    }
    void agent() {
        auto *S = Settings::self(); auto *A = Agent::self(); qputenv("XDG_RUNTIME_DIR", r.toUtf8());
        QProcess p; p.start("sqlite3", {r + "/a.db", "create table t(x); insert into t values('geheim')"}); p.waitForFinished();
        DbConfig a; a.name = "Geteilt"; a.kind = "sqlite"; a.db = r + "/a.db"; a.agent = true; DbConfig b = a; b.name = "Privat"; b.agent = false; Db::save({a, b}); put(r + "/x/datei.txt", "1"); put(r + "/x/b.txt", "1");
        MainWindow w(r); w.show(); QTRY_VERIFY(w.left()->model()->rowCount() > 1);
        QString text; bool err; auto call = [&](const QString &t, QJsonObject o = {}) { bool done = false; A->call(t, o, [&](QString x, bool e) { text = x; err = e; done = true; }); QElapsedTimer c; c.start(); while (!done && c.elapsed() < 5000) QTest::qWait(5); return done; };
        QVERIFY(call("get_view")); QVERIFY(err); QVERIFY(!QFile::exists(Agent::socketPath())); // aus ist aus
        S->set("agent", true); QVERIFY(QFile::exists(Agent::socketPath())); QVERIFY(!(QFile::permissions(Agent::socketPath()) & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther)));
        call("show_file", {{"path", r + "/x/datei.txt"}}); QVERIFY2(!err, qPrintable(text)); QTRY_COMPARE(w.left()->selectedPaths(), QStringList{r + "/x/datei.txt"}); call("get_view"); QVERIFY(text.contains("/x/datei.txt")); call("show_file", {{"path", "/gibt/es/nicht"}}); QVERIFY(err);
        call("list_databases"); QVERIFY(err); S->set("agentDb", true); call("list_databases"); QVERIFY(text.contains("Geteilt") && !text.contains("Privat")); call("query_database", {{"database", "Geteilt"}, {"sql", "SELECT * FROM t"}}); QVERIFY2(text.contains("geheim"), qPrintable(text));
        for (auto x : {"DELETE FROM t", "SELECT 1; DELETE FROM t", "ATTACH '/x' AS y"}) { call("query_database", {{"database", "Geteilt"}, {"sql", x}}); QVERIFY2(err, x); }
        call("query_database", {{"database", "Privat"}, {"sql", "SELECT * FROM t"}}); QVERIFY(err && !text.contains("geheim"));
        call("list_tables", {{"database", "Geteilt"}}); QVERIFY(text.contains("\"t\"")); S->set("agentView", false); call("get_view"); QVERIFY(err); S->set("agentView", true); QVERIFY(A->log.size() > 5);
        // Ganzer Weg ueber den Socket
        QLocalSocket s; s.connectToServer(Agent::socketPath()); QTRY_COMPARE(s.state(), QLocalSocket::ConnectedState); s.write("{\"tool\":\"query_database\",\"args\":{\"database\":\"Geteilt\",\"sql\":\"SELECT 42\"}}\n"); QTRY_VERIFY(s.canReadLine()); QVERIFY(s.readLine().contains("42"));
        auto *d = w.showSettings("AI agents"); QTest::qWait(200); d->grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + "/agent.png");
        S->set("agent", false); QVERIFY(!QFile::exists(Agent::socketPath())); S->set("agentDb", false); Db::save({});
    }
    void customize() {
        auto *S = Settings::self(); put(r + "/a.txt", "1"); MainWindow w(r); w.resize(1200, 760); w.show(); auto *sb = w.sidebar(); QTRY_COMPARE(w.left()->model()->rowCount(), 1);
        auto has = [&](const QString &t) { return !sb->findItems(t, Qt::MatchExactly).isEmpty(); }; auto rebuild = [&] { S->set("sideSize", cfgI("sideSize") == 28 ? 29 : 28); };
        QVERIFY(has("Rot") && has("Papierkorb")); QSettings().setValue("sideHidden", QStringList{"tag:Red"}); QSettings().setValue("sideNames", QVariantMap{{"tag:Blue", "Arbeit"}}); QSettings().setValue("sideOrder", QStringList{"sideTags", "quatsch"}); rebuild();
        QVERIFY(!has("Rot") && has("Arbeit") && !has("Blau")); QCOMPARE(sb->item(0)->text(), "Tags"); QCOMPARE(Tags::label("Blue"), "Arbeit"); S->set("sideTags", false); QVERIFY(!has("Tags") && !has("Arbeit")); S->set("sideTags", true); S->set("sideAdd", false); QVERIFY(!has("Verbinden …"));
        S->set("listHeader", false); QVERIFY(w.left()->view()->header()->isHidden()); S->set("toolbar", false); QVERIFY(!w.searchBox()->isVisible()); w.action("search")->trigger(); QVERIFY(w.searchBox()->isVisible()); S->set("toolbar", true); S->set("tbSearch", false); QVERIFY(!w.searchBox()->isVisible());
        for (auto x : {"gitTabBranches", "gitTabChanges", "gitTabLog"}) S->set(x, false);
        S->set("bgColor", "#201430"); S->set("sideColor", "#301c48"); S->set("textColor", "#f4e9ff"); S->set("folderColor", "#ff8ad8"); QCOMPARE(Theme::get().bg, QColor("#201430")); QCOMPARE(Theme::get().text, QColor("#f4e9ff"));
        QDir().mkpath(r + "/ordner"); QTRY_COMPARE(w.left()->model()->rowCount(), 2); QTest::qWait(100); w.grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + "/eigen.png");
        // Weitergeben: Aussehen ja, Programme und Rechte nein
        S->set("terminal", "boese"); S->set("agent", false); QByteArray j = S->exportAll(); QVERIFY(j.contains("#201430") && !j.contains("boese")); for (auto x : {"General", "Appearance", "List", "Sidebar", "Git"}) S->resetPage(x); QCOMPARE(cfgS("bgColor"), "auto");
        QCOMPARE(S->importAll(j), ""); QCOMPARE(cfgS("bgColor"), "#201430"); QVERIFY(!cfgB("listHeader"));
        QVERIFY(!S->importAll("{}").isEmpty()); S->importAll("{\"snuffle\":1,\"settings\":{\"terminal\":\"rm\",\"agent\":true,\"agentDb\":true,\"rowHeight\":9999,\"theme\":\"x\",\"bgColor\":\"};x\"},\"keys\":{\"../a\":\"1\"}}"); QCOMPARE(cfgS("terminal"), ""); QVERIFY(!cfgB("agent") && !cfgB("agentDb")); QCOMPARE(cfgI("rowHeight"), 60); QCOMPARE(cfgS("theme"), "auto"); QCOMPARE(cfgS("bgColor"), "auto");
        for (QString link : {"postgresql://lian:npg_abc123@ep-cool-forest-1-pooler.eu-central-1.aws.neon.tech/neondb?sslmode=require&channel_binding=require", "sqlite:/tmp/x.db"}) {
            bool seen = false; QTimer::singleShot(200, [&] { auto *m = QApplication::activeModalWidget(); auto e = m->findChildren<QLineEdit *>(); for (auto *x : e) if (x->placeholderText() == "postgresql://…") x->setText(link); QTest::qWait(100); m->grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + (link.startsWith("sql") ? "/db-lite.png" : "/db-neon.png")); for (auto *x : e) if (x->text() == "neondb") seen = true; static_cast<QDialog *>(m)->reject(); });
            w.action("db")->trigger(); QCOMPARE(seen, link.startsWith("post")); QVERIFY(Db::load().isEmpty());
        }
        auto *d = w.showSettings("Context menu"); QTest::qWait(150); d->grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + "/kontext.png"); d->showPage("Sidebar"); QTest::qWait(150); d->grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + "/seite.png");
    }
    void postgres() {
        QString sock = qEnvironmentVariable("SNUFFLE_PGSOCK"); if (sock.isEmpty()) QSKIP("kein Testserver");
        columnsOf({"", "postgres", sock, "54329", "refs", "tester"}); QVERIFY(!QTest::currentTestFailed());
        Db::save({{"Testdb", "postgres", sock, "54329", "postgres", "tester"}});
        MainWindow w("db:Testdb"); w.resize(1300, 760); w.show();
        auto *pg = w.left()->db(); QTRY_COMPARE(pg->tables()->count(), 3); QCOMPARE(w.sidebar()->findItems("Testdb", Qt::MatchExactly).size(), 1);
        QCOMPARE(pg->tables()->item(0)->text(), "Seltsamer \"Name\"");
        QTest::keyClick(pg->tables(), Qt::Key_Down); QTest::keyClick(pg->tables(), Qt::Key_Return); QTRY_COMPARE(pg->model()->rowCount(), 200);
        QVERIFY(pg->model()->r.truncated); QVERIFY(pg->model()->r.rows[0][2].isNull()); QVERIFY(!pg->model()->r.rows[1][2].isNull()); w.grab().save(qEnvironmentVariable("SNUFFLE_SHOTS") + "/pg.png");
        pg->tables()->setCurrentRow(0); QTest::keyClick(pg->tables(), Qt::Key_Return); QTRY_COMPARE(pg->model()->rowCount(), 0); QTRY_COMPARE(pg->model()->columnCount(), 1);
        pg->runSql("DELETE FROM kunden"); QTRY_VERIFY2(pg->statusText().contains("read-only") || pg->statusText().contains("nur lesen", Qt::CaseInsensitive), qPrintable(pg->statusText()));
        pg->runSql("SELECT count(*) FROM kunden"); QTRY_COMPARE(pg->model()->r.rows.value(0).value(0), "450");
        pg->runSql("SELECT * FROM generate_series(1,1000000)"); QTRY_COMPARE(pg->model()->rowCount(), 5000);
        pg->runSql("SELECT 1; SELECT 2 AS b, 3"); QTRY_COMPARE(pg->model()->r.rows.value(0).value(0), "2");
        pg->runSql("SELEC"); QTRY_VERIFY(pg->statusText().contains("SELEC"));
        pg->runSql("COPY kunden TO STDOUT"); QTRY_VERIFY(pg->statusText().contains("COPY"));
    }
};
int main(int argc, char **argv) {
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    for (auto [k, s] : {std::pair{"XDG_DATA_HOME", "/.local/share"}, {"XDG_CONFIG_HOME", "/.config"}, {"XDG_CACHE_HOME", "/.cache"}}) { qputenv(k, (home.path() + s).toUtf8()); QDir().mkpath(home.path() + s); }
    qputenv("GIT_CONFIG_GLOBAL", "/dev/null"); if (!qEnvironmentVariableIsSet("SNUFFLE_UI")) qputenv("QT_QPA_PLATFORM", "offscreen"); /* SNUFFLE_UI=1: echte Fenster */ qputenv("XDG_CURRENT_DESKTOP", "niri");
    QApplication app(argc, argv); Db::useKeyring = qEnvironmentVariableIsSet("SNUFFLE_KEYRING");
    app.setApplicationName("snuffle-test"); app.setOrganizationName("snuffle-test");
    Settings::self()->set("language", qEnvironmentVariable("SNUFFLE_LANG", "de")); initLanguage();
    QTranslator tr; if (tr.load("qtbase_" + uiLanguage(), QLibraryInfo::path(QLibraryInfo::TranslationsPath))) app.installTranslator(&tr);
    Settings::self()->set("theme", "dark"); Theme::apply(app); dressDialogs(app);
    T t;
    return QTest::qExec(&t, argc, argv);
}
#include "test.moc"
