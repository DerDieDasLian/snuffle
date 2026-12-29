// Tests der Mac-Fassung. Laufen in einem Wegwerf-Ordner; Bilder der Fenster landen in SNUFFLE_SHOTS.
#include "window.h"
#include "db.h"
#include "dbview.h"
#include "dialogs.h"
#include "diffview.h"
#include "gitpanel.h"
#include "i18n.h"
#include "secrets.h"
#include "settings.h"
#include "settingsdialog.h"
#include "theme.h"
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QLabel>
#include <QLibrary>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QtTest>
static void put(const QString &p, const QByteArray &d) { QDir().mkpath(QFileInfo(p).path()); QFile f(p); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(d); }
static QByteArray get(const QString &p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<fehlt>"); }
static void shot(QWidget *w, const char *name) { if (const QString d = qEnvironmentVariable("SNUFFLE_SHOTS"); !d.isEmpty()) { QTest::qWait(150); w->grab().save(d + '/' + name); } }
class T : public QObject {
    Q_OBJECT
    QString r;
    QString g(const QString &d, const QStringList &a) { QProcess p; p.start("git", QStringList{"-C", r + '/' + d} + a); p.waitForFinished(); return QString::fromUtf8(p.readAllStandardOutput()).trimmed(); }
    void sqlite(const QString &p) { QProcess q; q.start("sqlite3", {p}); q.write("create table kunden(id integer primary key, name text not null, ort text); insert into kunden(name, ort) values('Ada', 'London'), ('Grace', NULL), ('Lian', 'Mönchengladbach'); create table rechnungen(id integer primary key, betrag real);"); q.closeWriteChannel(); /* als Argument zerlegt Qt auf dem Mac die Umlaute */ QVERIFY(q.waitForFinished() && q.exitCode() == 0); }
    static QListWidgetItem *entry(Window &w, const QString &loc) { for (int i = 0; i < w.sidebar()->count(); ++i) if (w.sidebar()->item(i)->data(Qt::UserRole).toString() == loc) return w.sidebar()->item(i); return nullptr; }
private slots:
    void init() { static int n = 0; r = QDir(QDir::homePath()).canonicalPath() + "/t" + QString::number(++n); QDir().mkpath(r); QSettings().remove("repos"); QSettings().remove("lastPlace"); QSettings().remove("sideHidden"); Db::save({}); QDir().mkpath(r + "/leer"); Settings::self()->set("gitScanRoot", r + "/leer"); QApplication::clipboard()->clear(); }
    void repository() {
        g("", {"init", "-q", "-b", "main", "projekt"}); put(r + "/projekt/a.txt", "1"); g("projekt", {"add", "."}); g("projekt", {"commit", "-qm", "Erster Stand"}); g("projekt", {"branch", "idee"}); put(r + "/projekt/b.txt", "2"); put(r + "/projekt/a.txt", "neu");
        g("", {"clone", "-q", "--bare", "projekt", "server.git"}); g("projekt", {"remote", "add", "origin", r + "/server.git"}); g("projekt", {"fetch", "-q"}); g("projekt", {"branch", "-q", "-u", "origin/main"});
        Settings::self()->set("gitScanRoot", r); Settings::self()->set("gitScanDepth", 1);
        Window w; w.show(); shot(&w, "1-start.png"); QTRY_VERIFY(entry(w, r + "/projekt")); emit w.sidebar()->itemClicked(entry(w, r + "/projekt")); QCOMPARE(w.place(), r + "/projekt");
        auto *p = w.git(); QTRY_COMPARE(p->state().files.size(), 2); QCOMPARE(p->state().branches.size(), 4); shot(&w, "2-branches.png");
        p->commit("Zweiter Stand für Köln"); QTRY_COMPARE(p->state().log.size(), 2); QTRY_VERIFY(!p->busy()); QVERIFY(p->state().files.isEmpty()); QCOMPARE(g("projekt", {"log", "-1", "--format=%s"}).toUtf8(), QByteArray("Zweiter Stand für Köln")); p->push(); QTRY_COMPARE(g("server.git", {"rev-parse", "main"}), g("projekt", {"rev-parse", "main"}));
        // Finder und Terminal bekommen den Ordner
        QStringList run; w.launch = [&](const QString &x, const QStringList &a) { run << x + ' ' + a.join(' '); }; w.actions()["finder"]->trigger(); w.actions()["terminal"]->trigger(); QCOMPARE(run, QStringList({"/usr/bin/open " + r + "/projekt", "/usr/bin/open -a Terminal " + r + "/projekt"}));
        w.close(); Window again; QCOMPARE(again.place(), r + "/projekt");
    }
    // Aenderungen ansehen, einen Teil vormerken, verwerfen
    void changes() {
        QByteArray code; for (int i = 1; i < 40; ++i) code += "const wert" + QByteArray::number(i) + " = " + QByteArray::number(i) + "\n";
        g("", {"init", "-q", "-b", "main", "laden"}); put(r + "/laden/preis.ts", code); g("laden", {"add", "."}); g("laden", {"commit", "-qm", "Preise"}); put(r + "/laden/preis.ts", QByteArray(code).replace("wert5 = 5", "wert5 = 55").replace("wert30 = 30", "wert30 = 33"));
        Settings::self()->set("gitScanRoot", r); Window w; w.show(); w.open(r + "/laden"); auto *p = w.git(); auto *v = w.diff(); QTRY_COMPARE(p->state().files.size(), 1); QVERIFY(!w.diffOpen());
        p->showFiles({"preis.ts"}); QVERIFY(w.diffOpen()); QTRY_VERIFY(!v->loading()); QCOMPARE(v->text()->units().size(), 2); shot(&w, "7-aenderungen.png");
        v->text()->setFocus(); v->text()->setUnit(0); QTest::keyClick(v->text(), Qt::Key_Space);
        QTRY_VERIFY(g("laden", {"diff", "--cached"}).contains("wert5 = 55")); QVERIFY(!g("laden", {"diff", "--cached"}).contains("wert30 = 33")); QTRY_VERIFY(!p->busy());
        QString bad; p->fail = [&](auto a, auto b) { bad = a + b; }; p->ask = [](auto, auto, auto) { return 0; }; p->discard({"preis.ts"}); QTRY_VERIFY2(!w.diffOpen(), qPrintable(bad)); QCOMPARE(get(r + "/laden/preis.ts"), code);
        p->showCommit(p->state().log[0].hash); QTRY_VERIFY(w.diffOpen()); w.open("db:gibtsnicht"); QVERIFY(!w.diffOpen());
    }
    void addRepository() {
        g("", {"init", "-q", "-b", "main", "quelle"}); put(r + "/quelle/f.txt", "1"); g("quelle", {"add", "."}); g("quelle", {"commit", "-qm", "eins"}); QDir().mkpath(r + "/ziel");
        Window w; w.show(); bool ok = false;
        QTimer::singleShot(50, &w, [&] { auto *d = qobject_cast<QDialog *>(qApp->activeModalWidget()); if (!d) return; d->findChild<QLineEdit *>("link")->setText(r + "/quelle"); d->findChild<QLineEdit *>("dir")->setText(r + "/ziel"); shot(d, "3-klonen.png"); auto *bb = d->findChild<QDialogButtonBox *>(); for (auto *b : bb->buttons()) if (bb->buttonRole(b) == QDialogButtonBox::AcceptRole) { ok = b->isEnabled(); b->click(); } });
        w.actions()["addrepo"]->trigger(); QVERIFY(ok); QTRY_COMPARE(w.place(), r + "/ziel/quelle"); QCOMPARE(get(r + "/ziel/quelle/f.txt"), "1"); QVERIFY(entry(w, r + "/ziel/quelle"));
        w.close(); Window again; QVERIFY(entry(again, r + "/ziel/quelle"));
    }
    void drop() {
        g("", {"init", "-q", "-b", "main", "gezogen"}); QDir().mkpath(r + "/gezogen/unter"); Window w; w.show();
        QMimeData m; m.setUrls({QUrl::fromLocalFile(r + "/gezogen/unter")}); QDragEnterEvent in(QPoint(9, 9), Qt::CopyAction, &m, Qt::LeftButton, Qt::NoModifier); QCoreApplication::sendEvent(&w, &in); QVERIFY(in.isAccepted()); QDropEvent e(QPointF(9, 9), Qt::CopyAction, &m, Qt::LeftButton, Qt::NoModifier); QCoreApplication::sendEvent(&w, &e); QCOMPARE(w.place(), r + "/gezogen");
    }
    void sqliteFile() {
        sqlite(r + "/laden.db"); DbConfig c; c.name = "Laden"; c.kind = "sqlite"; c.db = r + "/laden.db"; Db::save({c});
        Window w; w.show(); auto *i = entry(w, "db:Laden"); QVERIFY(i); emit w.sidebar()->itemClicked(i); auto *d = w.db(); QTRY_COMPARE(d->tables()->count(), 2);
        d->tables()->setCurrentRow(0); QTest::keyClick(d->tables(), Qt::Key_Return); QTRY_COMPARE(d->model()->rowCount(), 3); QCOMPARE(d->model()->r.rows[2][2], "Mönchengladbach"); QVERIFY(d->model()->r.rows[1][2].isNull()); shot(&w, "4-datenbank.png");
        d->runSql("DELETE FROM kunden"); QTRY_VERIFY(!d->statusText().isEmpty()); d->runSql("SELECT count(*) FROM kunden"); QTRY_COMPARE(d->model()->r.rows.value(0).value(0), "3"); // ohne Erlaubnis wird nichts geaendert
    }
    void postgres() {
        const QString sock = qEnvironmentVariable("SNUFFLE_PGSOCK"); if (sock.isEmpty()) QSKIP("kein Testserver");
        auto x = DbDriver::make("postgres"); DbConfig c; c.host = sock; c.port = "54329"; c.db = "postgres"; c.user = "tester"; bool need = false; QCOMPARE(x->open(c, {}, &need), ""); QCOMPARE(x->run("SELECT 40 + 2", 10, false).rows.value(0).value(0), "42"); QVERIFY(!x->run("CREATE TABLE x(a int)", 10, false).error.isEmpty());
    }
    void mariadbLibrary() { QLibrary l("mariadb", 3); if (!l.load()) { if (qEnvironmentVariableIsSet("CI")) QFAIL(qPrintable(l.errorString())); QSKIP("libmariadb fehlt"); } QVERIFY(l.resolve("mysql_real_connect")); }
    void settings() {
        Window w; w.show(); auto *s = w.showSettings(); auto *nav = s->findChild<QListWidget *>("plain"); QStringList n; for (int i = 0; i < nav->count(); ++i) n << nav->item(i)->data(Qt::UserRole).toString();
        QCOMPARE(n, QStringList({"General", "Appearance", "Sidebar", "Git", "Databases", "About"})); s->showPage("Git"); shot(s, "5-einstellungen.png"); s->showPage("About"); shot(s, "6-ueber.png");
        for (auto look : {"flat", "expressive", "mac"}) { Settings::self()->set("look", look); QCoreApplication::processEvents(); } // baut alles neu auf
    }
};
class Keyring : public QObject {
    Q_OBJECT
private slots:
    void keychain() {
        const QString id = "snuffle-test-" + QString::number(QCoreApplication::applicationPid()); auto clean = qScopeGuard([&] { Secrets::remove(id); });
        QVERIFY(Secrets::get(id).isNull()); QCOMPARE(Secrets::set(id, "Snuffle: Test", "geheim ü"), ""); QCOMPARE(Secrets::get(id), "geheim ü"); QCOMPARE(Secrets::set(id, "Snuffle: Test", "anders"), ""); QCOMPARE(Secrets::get(id), "anders"); Secrets::remove(id); QVERIFY(Secrets::get(id).isNull());
    }
};
int main(int argc, char **argv) {
#ifdef Q_OS_MACOS
    // Ohne Bildschirm nimmt Qt 96 dpi und keine Festbreitenschrift an; ein echter Mac hat 72 dpi und Menlo
    if (!qEnvironmentVariableIsSet("QT_FONT_DPI")) qputenv("QT_FONT_DPI", "72");
    QFont::insertSubstitution("Monospace", "Menlo"); QFont::insertSubstitution("monospace", "Menlo");
#endif
    // Der Schluesselbund haengt am echten Benutzerordner und wird darum allein geprueft
    if (qEnvironmentVariableIsSet("SNUFFLE_KEYRING")) { if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen"); QStandardPaths::setTestModeEnabled(true); QApplication app(argc, argv); Keyring t; return QTest::qExec(&t, argc, argv); }
    QTemporaryDir home; qputenv("HOME", home.path().toUtf8()); qputenv("XDG_DATA_HOME", (home.path() + "/.local/share").toUtf8()); QDir().mkpath(home.path() + "/.local/share"); QDir().mkpath(home.path() + "/.Trash"); if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    put(home.path() + "/.gitconfig", "[user]\nname=T\nemail=t@t\n[init]\ndefaultBranch=main\n"); qputenv("GIT_CONFIG_GLOBAL", (home.path() + "/.gitconfig").toUtf8());
    QSettings::setDefaultFormat(QSettings::IniFormat); QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, home.path() + "/einstellungen");
    QApplication app(argc, argv); app.setApplicationName("snuffle-test"); app.setOrganizationName("snuffle-test"); Db::useKeyring = false; prepareEnvironment();
    Settings::self()->set("language", "de"); initLanguage(); Settings::self()->set("theme", qEnvironmentVariable("SNUFFLE_THEME", "dark")); Theme::apply(app); dressDialogs(app);
    T t; return QTest::qExec(&t, argc, argv);
}
#include "test.moc"
