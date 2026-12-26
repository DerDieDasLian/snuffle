#include "i18n.h"
#include "git.h"
#include "dirmodel.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
namespace Git {
QString findRoot(const QString &dir) {
    if (isRemotePath(dir) || !dir.startsWith('/')) return {};
    for (QString d = QFileInfo(dir).canonicalFilePath(); !d.isEmpty(); d = QFileInfo(d).path()) {
        if (QFileInfo::exists(d + "/.git")) return d;
        if (d == "/") break;
    }
    return {};
}
// U=Konflikt M=geaendert A=vorgemerkt ?=neu
static int rank(char c) { return c == 'U' ? 4 : c == 'M' ? 3 : c == 'A' ? 2 : c == '?' ? 1 : 0; }
GitInfo parse(const QByteArray &out, const QString &root, const QString &dir) {
    GitInfo g;
    g.root = root;
    QString prefix = QDir(root).relativeFilePath(QFileInfo(dir).canonicalFilePath());
    prefix = prefix == "." ? QString() : prefix + '/';
    auto parts = out.split('\0');
    for (int i = 0; i < parts.size(); ++i) {
        const QByteArray &p = parts[i];
        if (p.startsWith("## ")) {
            QString h = QString::fromUtf8(p.mid(3));
            static const QRegularExpression a("ahead (\\d+)"), b("behind (\\d+)");
            g.ahead = a.match(h).captured(1).toInt(); g.behind = b.match(h).captured(1).toInt();
            if (h.startsWith("No commits yet on ")) h = h.mid(18);
            g.branch = h.section("...", 0, 0).section(" [", 0, 0);
            if (h.startsWith("HEAD (no branch)")) g.branch = L("detached HEAD");
            continue;
        }
        if (p.size() < 4) continue;
        char x = p[0], y = p[1];
        if (x == 'R' || x == 'C') ++i;
        char c = x == '?' ? '?' : (x == 'U' || y == 'U' || (x == 'A' && y == 'A') || (x == 'D' && y == 'D')) ? 'U' : y != ' ' ? 'M' : 'A';
        if (x != ' ' && x != '?') ++g.staged;
        QString f = QFile::decodeName(p.mid(3));
        if (!f.startsWith(prefix)) continue;
        f = f.mid(prefix.size());
        if (f.endsWith('/')) f.chop(1);
        for (int i = f.size(); i > 0; i = f.lastIndexOf('/', i - 1)) { QString k = f.left(i); if (rank(c) > rank(g.status.value(k, 0))) g.status[k] = c; }
    }
    return g;
}
static QStringList base(const QString &root) { return {"-c", "core.fsmonitor=false", "--no-optional-locks", "-C", root}; }
void status(QObject *ctx, const QString &dir, std::function<void(GitInfo)> done) {
    QString root = findRoot(dir);
    if (root.isEmpty()) return done({});
    auto *p = new QProcess(ctx);
    QObject::connect(p, &QProcess::finished, ctx, [=](int code) {
        done(code == 0 ? parse(p->readAllStandardOutput(), root, dir) : GitInfo{});
        p->deleteLater();
    });
    QObject::connect(p, &QProcess::errorOccurred, ctx, [=](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { done({}); p->deleteLater(); } });
    p->start("git", base(root) + QStringList{"status", "--porcelain=v1", "-z", "--branch", "-unormal"});
}
QProcessEnvironment env() {
    auto e = QProcessEnvironment::systemEnvironment();
    // Passwoerter fragt ein kleines Snuffle-Fenster ab; git darf nie unsichtbar auf eine Eingabe warten
    QString self = QCoreApplication::applicationFilePath();
    e.insert("SNUFFLE_ASKPASS", "1"); e.insert("GIT_ASKPASS", self); e.insert("SSH_ASKPASS", self); e.insert("SSH_ASKPASS_REQUIRE", "force");
    e.insert("GIT_TERMINAL_PROMPT", "0"); e.insert("GIT_EDITOR", "true"); e.insert("LC_ALL", "C.UTF-8");
    return e;
}
QByteArray read(const QString &root, const QStringList &args, bool *ok) {
    QProcess p;
    p.setProcessEnvironment(env());
    p.start("git", base(root) + args);
    bool good = p.waitForFinished(15000) && p.exitCode() == 0 && p.exitStatus() == QProcess::NormalExit;
    if (ok) *ok = good;
    return p.readAllStandardOutput();
}
RepoState load(const QString &root, int logCount) {
    RepoState r;
    r.root = root;
    QByteArray st = read(root, {"status", "--porcelain=v1", "-z", "--branch", "-unormal"}, &r.ok);
    if (!r.ok) return r;
    r.info = parse(st, root, root);
    auto parts = st.split('\0');
    for (int i = 0; i < parts.size(); ++i) {
        auto &p = parts[i];
        if (p.startsWith("## ") || p.size() < 4) continue;
        RepoFile f{QFile::decodeName(p.mid(3)), {}, p[0], p[1]};
        if ((f.x == 'R' || f.x == 'C') && i + 1 < parts.size()) f.from = QFile::decodeName(parts[++i]);
        r.files << f;
    }
    // Git nennt Vorgemerktes zuerst: ohne feste Reihenfolge wuerden Zeilen beim Anhaken springen
    std::sort(r.files.begin(), r.files.end(), [](auto &a, auto &b) { return a.path < b.path; });
    for (auto &l : read(root, {"for-each-ref", "--sort=-committerdate", "--format=%(refname)%00%(refname:short)%00%(upstream:short)%00%(upstream:track,nobracket)%00%(committerdate:unix)%00%(HEAD)%00%(symref)", "refs/heads", "refs/remotes"}).split('\n')) {
        auto f = l.split('\0');
        if (f.size() < 7 || !f[6].isEmpty()) continue; // origin/HEAD ueberspringen
        r.branches << Branch{QString::fromUtf8(f[1]), QString::fromUtf8(f[2]), QString::fromUtf8(f[3]), f[4].toLongLong(), f[0].startsWith("refs/remotes/"), f[5] == "*"};
    }
    for (auto &b : r.branches) if (b.current) r.upstream = b.upstream;
    r.remotes = QString::fromUtf8(read(root, {"remote"})).split('\n', Qt::SkipEmptyParts);
    for (auto &l : read(root, {"log", "-n", QString::number(logCount), "-z", "--format=%h%x01%s%x01%an%x01%ct%x01%D"}).split('\0')) {
        auto f = l.split('\1');
        if (f.size() == 5) r.log << Commit{QString::fromUtf8(f[0]), QString::fromUtf8(f[1]), QString::fromUtf8(f[2]), f[3].toLongLong(), QString::fromUtf8(f[4])};
    }
    QString gd = QString::fromUtf8(read(root, {"rev-parse", "--absolute-git-dir"})).trimmed();
    if (QFileInfo::exists(gd + "/MERGE_HEAD")) r.busy = "merge";
    else if (QFileInfo::exists(gd + "/rebase-merge") || QFileInfo::exists(gd + "/rebase-apply")) r.busy = "rebase";
    else if (QFileInfo::exists(gd + "/CHERRY_PICK_HEAD")) r.busy = "cherry-pick";
    return r;
}
void run(QObject *ctx, const QString &root, const QStringList &args, std::function<void(bool, QString)> done) {
    auto *p = new QProcess(ctx);
    p->setProcessEnvironment(env());
    p->setProcessChannelMode(QProcess::MergedChannels);
    p->setStandardInputFile(QProcess::nullDevice());
    QObject::connect(p, &QProcess::finished, ctx, [=](int code, QProcess::ExitStatus x) { done(code == 0 && x == QProcess::NormalExit, QString::fromUtf8(p->readAll()).trimmed()); p->deleteLater(); });
    QObject::connect(p, &QProcess::errorOccurred, ctx, [=](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { done(false, L("Git is not installed.")); p->deleteLater(); } });
    p->start("git", QStringList{"--literal-pathspecs", "-C", root} + args);
}
QString link(const QString &text) {
    QString t = text.trimmed();
    static const QRegularExpression cmd("^git\\s+clone\\s+"), web("^https?://\\w\\S*/\\S+$"), url("^(ssh|git|file)://\\S+$"), scp("^\\w[\\w.-]*(@\\w[\\w.-]*)?:(?!//)\\S+$"), bare("^\\w[\\w-]*(\\.[\\w-]+)+/[^\\s/]+/\\S+$");
    t.remove(cmd);
    if (t.startsWith('/')) return QFileInfo(t).isDir() ? t : QString();
    if (bare.match(t).hasMatch()) t.prepend("https://");
    if (web.match(t).hasMatch()) { // Adresse einer Unterseite: nur das Repository selbst
        t = t.section('#', 0, 0).section('?', 0, 0); if (int i = t.indexOf("/-/"); i > 0) t.truncate(i);
        const QString host = t.section('/', 2, 2).section('@', -1);
        if (host == "github.com" || host == "codeberg.org" || host == "bitbucket.org") { if (t.section('/', 4, 4).isEmpty()) return {}; t = t.section('/', 0, 4); }
        while (t.endsWith('/')) t.chop(1);
        return t;
    }
    return url.match(t).hasMatch() || scp.match(t).hasMatch() ? t : QString();
}
QString nameOf(const QString &l) {
    QString t = l; while (t.endsWith('/')) t.chop(1);
    if (t.endsWith("/.git")) t.chop(5); else if (t.endsWith(".git")) t.chop(4);
    return t.section('/', -1).section(':', -1);
}
static const char ghKey[] = "credential.https://github.com.helper=!gh auth git-credential";
// Wartet auf ein langes Programm und meldet den Fortschritt
static QString follow(QProcess &p, const QString &prog, const QStringList &args, std::function<bool(int)> tick, bool *stopped = nullptr) {
    p.setStandardInputFile(QProcess::nullDevice()); p.setStandardOutputFile(QProcess::nullDevice());
    p.start(prog, args);
    if (!p.waitForStarted()) return prog == "git" ? L("Git is not installed.") : p.errorString();
    QByteArray log; static const QRegularExpression pc("^(Receiving objects|Updating files|Checking out files|Writing objects): +(\\d+)%"), noise("^(remote: )?(Enumerating|Counting|Compressing|Receiving|Resolving|Updating|Checking|Writing|Delta|Total|Cloning into)\\b");
    auto read = [&] { log += p.readAllStandardError(); log.replace('\r', '\n'); };
    int now = -1;
    while (p.state() != QProcess::NotRunning) {
        p.waitForFinished(100); read();
        const auto lines = log.split('\n'); for (int i = lines.size() - 1; i >= 0 && i > lines.size() - 6; --i) if (auto m = pc.match(QString::fromUtf8(lines[i])); m.hasMatch()) { now = m.captured(2).toInt(); break; }
        if (!tick(now)) { if (stopped) *stopped = true; p.terminate(); if (!p.waitForFinished(5000)) { p.kill(); p.waitForFinished(1000); } return {}; } // git raeumt den halben Ordner selbst weg
    }
    read(); if (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) return {};
    QStringList why; for (auto &x : QString::fromUtf8(log).split('\n', Qt::SkipEmptyParts)) if (!noise.match(x).hasMatch()) why << x.trimmed();
    return why.isEmpty() ? L("Git reported an error") : why.mid(qMax(0, int(why.size()) - 6)).join('\n');
}
QString clone(const QString &l, const QString &dest, std::function<bool(int)> tick) {
    QStringList a{"clone", "--progress"}; bool set = false;
    // Ueber https fragt git sonst nach einem Passwort, das GitHub gar nicht mehr annimmt
    if (l.startsWith("https://github.com/") && !QStandardPaths::findExecutable("gh").isEmpty() && read("/", {"config", "--get-urlmatch", "credential.helper", "https://github.com"}, &set).trimmed().isEmpty()) a << "-c" << ghKey;
    QProcess p; p.setProcessEnvironment(env()); return follow(p, "git", a << "--" << l << dest, tick);
}
void ghList(QObject *ctx, std::function<void(QList<GhItem>, QString)> done) {
    auto e = env(); e.insert("GH_PROMPT_DISABLED", "1"); e.insert("GH_HOST", "github.com"); e.insert("NO_COLOR", "1");
    auto *p = new QProcess(ctx); p->setProcessEnvironment(e); p->setStandardInputFile(QProcess::nullDevice());
    QObject::connect(p, &QProcess::finished, ctx, [=](int code) {
        p->deleteLater(); if (code) return done({}, QString::fromUtf8(p->readAllStandardError()).trimmed().right(400));
        QProcess c; c.start("gh", {"config", "get", "git_protocol", "--host", "github.com"}); const bool ssh = c.waitForFinished(2000) && c.readAllStandardOutput().trimmed() == "ssh";
        QList<GhItem> r; for (auto &x : p->readAllStandardOutput().split('\n')) if (const auto o = QJsonDocument::fromJson(x).object(); !o.isEmpty()) r << GhItem{o["n"].toString(), o["d"].toString().simplified(), o[ssh ? "s" : "h"].toString(), o["p"].toBool()};
        done(r, {});
    });
    QObject::connect(p, &QProcess::errorOccurred, ctx, [=](QProcess::ProcessError x) { if (x == QProcess::FailedToStart) { done({}, p->errorString()); p->deleteLater(); } });
    p->start("gh", {"api", "--paginate", "user/repos?per_page=100&sort=pushed", "--jq", ".[] | {n: .full_name, d: .description, p: .private, s: .ssh_url, h: .clone_url}"});
}
void ghReady(QObject *ctx, std::function<void(QString)> done) {
    const QString in = L("Sign in to GitHub once: open a terminal and run “gh auth login”.");
    if (QStandardPaths::findExecutable("gh").isEmpty()) 
#ifdef __APPLE__
        return done(L("This needs GitHub's own program “gh”. Install it with “brew install gh”, then run “gh auth login” in a terminal."));
#else
        return done(L("This needs GitHub's own program “gh”. Install it (package “github-cli” or “gh”), then run “gh auth login” in a terminal."));
#endif
    auto *p = new QProcess(ctx); p->setStandardOutputFile(QProcess::nullDevice()); p->setStandardErrorFile(QProcess::nullDevice()); // das Token wird verworfen, nur der Rueckgabewert zaehlt
    QObject::connect(p, &QProcess::finished, ctx, [=](int code) { done(code ? in : QString()); p->deleteLater(); });
    QObject::connect(p, &QProcess::errorOccurred, ctx, [=](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { done(in); p->deleteLater(); } });
    p->start("gh", {"auth", "token", "--hostname", "github.com"});
}
QString ghCreate(const QString &root, const GhRepo &r, std::function<bool(int)> tick) {
    bool stop = false; { auto e = env(); e.insert("GH_PROMPT_DISABLED", "1"); e.insert("GH_HOST", "github.com"); e.insert("NO_COLOR", "1");
        QStringList a{"repo", "create", r.name, r.open ? "--public" : "--private", "--source", root, "--remote", "origin"}; if (!r.about.isEmpty()) a << "--description=" + r.about;
        QProcess p; p.setProcessEnvironment(e); if (QString x = follow(p, "gh", a, tick, &stop); !x.isEmpty() || stop) return x; }
    // Ueber https fragt git sonst nach einem Passwort, das GitHub gar nicht mehr annimmt
    const QString url = QString::fromUtf8(read(root, {"remote", "get-url", "origin"})).trimmed(); bool set = false;
    if (url.startsWith("https://github.com/")) { if (read(root, {"config", "--get-urlmatch", "credential.helper", "https://github.com"}, &set).trimmed().isEmpty()) read(root, {"config", "credential.https://github.com.helper", "!gh auth git-credential"}); }
    bool commits = false; read(root, {"rev-parse", "--verify", "-q", "HEAD"}, &commits); if (!commits) return {};
    QProcess p; p.setProcessEnvironment(env()); const QString x = follow(p, "git", {"-C", root, "push", "--progress", "-u", "origin", "HEAD"}, tick);
    return x.isEmpty() ? x : L("The repository is on GitHub now, but uploading the commits failed. Try again with Push.") + "\n" + x;
}
QStringList scan(const QString &dir, int depth) {
    QStringList r;
    if (QFileInfo::exists(dir + "/.git")) return {dir};
    if (depth == 0) return r;
    for (auto &d : QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks))
        if (d != "node_modules") r += scan(dir + '/' + d, depth - 1);
    return r;
}
}
