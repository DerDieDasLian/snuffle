#include "i18n.h"
#include "git.h"
#include "settings.h"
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
#include <QSaveFile>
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
// Ein Kind von ctx wuerde beim Schliessen des Fensters noch "fertig" melden, wenn dessen Daten schon weg sind. So endet es still.
static QProcess *process(QObject *ctx) {
    auto *p = new QProcess; QObject::connect(ctx, &QObject::destroyed, p, [p] { p->disconnect(); p->kill(); p->deleteLater(); }); return p;
}
void status(QObject *ctx, const QString &dir, std::function<void(GitInfo)> done) {
    QString root = findRoot(dir);
    if (root.isEmpty()) return done({});
    auto *p = process(ctx);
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
static QList<RepoFile> filesOf(const QByteArray &st) {
    QList<RepoFile> r; const auto parts = st.split('\0');
    for (int i = 0; i < parts.size(); ++i) {
        auto &p = parts[i]; if (p.startsWith("## ") || p.size() < 4) continue;
        RepoFile f{QFile::decodeName(p.mid(3)), {}, p[0], p[1]}; if ((f.x == 'R' || f.x == 'C') && i + 1 < parts.size()) f.from = QFile::decodeName(parts[++i]);
        r << f;
    }
    return r;
}
RepoState load(const QString &root, int logCount) {
    RepoState r;
    r.root = root;
    QByteArray st = read(root, {"status", "--porcelain=v1", "-z", "--branch", "-unormal"}, &r.ok);
    if (!r.ok) return r;
    r.info = parse(st, root, root);
    r.files = filesOf(st);
    // Git nennt Vorgemerktes zuerst: ohne feste Reihenfolge wuerden Zeilen beim Anhaken springen
    std::sort(r.files.begin(), r.files.end(), [](auto &a, auto &b) { return a.path < b.path; });
    for (auto &l : read(root, {"for-each-ref", "--sort=-committerdate", "--format=%(refname)%00%(refname:short)%00%(upstream:short)%00%(upstream:track,nobracket)%00%(committerdate:unix)%00%(HEAD)%00%(symref)", "refs/heads", "refs/remotes"}).split('\n')) {
        auto f = l.split('\0');
        if (f.size() < 7 || !f[6].isEmpty()) continue; // origin/HEAD ueberspringen
        r.branches << Branch{QString::fromUtf8(f[1]), QString::fromUtf8(f[2]), QString::fromUtf8(f[3]), f[4].toLongLong(), f[0].startsWith("refs/remotes/"), f[5] == "*"};
    }
    for (auto &b : r.branches) if (b.current) r.upstream = b.upstream;
    r.remotes = QString::fromUtf8(read(root, {"remote"})).split('\n', Qt::SkipEmptyParts);
    for (auto &l : read(root, {"log", "-n", QString::number(logCount), "-z", "--format=%h%x01%s%x01%an%x01%ct%x01%D%x01%p"}).split('\0')) {
        auto f = l.split('\1');
        if (f.size() == 6) r.log << Commit{QString::fromUtf8(f[0]), QString::fromUtf8(f[1]), QString::fromUtf8(f[2]), f[3].toLongLong(), QString::fromUtf8(f[4]), int(f[5].simplified().split(' ').size()) - f[5].trimmed().isEmpty(), r.remotes.isEmpty()};
    }
    if (!r.remotes.isEmpty()) { const auto mine = read(root, {"log", "-n", QString::number(logCount), "--format=%h", "HEAD", "--not", "--remotes"}).split('\n'); const QSet<QByteArray> own(mine.begin(), mine.end()); for (auto &c : r.log) c.local = own.contains(c.hash.toUtf8()); }
    for (auto &l : read(root, {"stash", "list", "-z", "--format=%H%x01%gs%x01%ct"}).split('\0')) { auto f = l.split('\1'); if (f.size() == 3) r.stashes << Stash{QString::fromUtf8(f[0]), QString::fromUtf8(f[1]), f[2].toLongLong()}; }
    QString gd = QString::fromUtf8(read(root, {"rev-parse", "--absolute-git-dir"})).trimmed();
    if (QFileInfo::exists(gd + "/MERGE_HEAD")) r.busy = "merge";
    else if (QFileInfo::exists(gd + "/rebase-merge") || QFileInfo::exists(gd + "/rebase-apply")) r.busy = "rebase";
    else if (QFileInfo::exists(gd + "/CHERRY_PICK_HEAD")) r.busy = "cherry-pick";
    else if (QFileInfo::exists(gd + "/REVERT_HEAD")) r.busy = "revert";
    return r;
}
void run(QObject *ctx, const QString &root, const QStringList &args, std::function<void(bool, QString)> done) {
    auto *p = process(ctx);
    p->setProcessEnvironment(env());
    p->setProcessChannelMode(QProcess::MergedChannels);
    p->setStandardInputFile(QProcess::nullDevice());
    QObject::connect(p, &QProcess::finished, ctx, [=](int code, QProcess::ExitStatus x) { done(code == 0 && x == QProcess::NormalExit, QString::fromUtf8(p->readAll()).trimmed()); p->deleteLater(); });
    QObject::connect(p, &QProcess::errorOccurred, ctx, [=](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { done(false, L("Git is not installed.")); p->deleteLater(); } });
    // "git stash" raeumt neue Dateien intern ueber ein Muster weg, das woertlich genommen nichts trifft
    p->start("git", (args.value(0) == "stash" ? QStringList{} : QStringList{"--literal-pathspecs"}) + QStringList{"-C", root} + args);
}
QString exec(const QString &root, const QStringList &args) {
    QProcess p; p.setProcessEnvironment(env()); p.setProcessChannelMode(QProcess::MergedChannels); p.setStandardInputFile(QProcess::nullDevice());
    p.start("git", (args.value(0) == "stash" ? QStringList{} : QStringList{"--literal-pathspecs"}) + QStringList{"-C", root} + args);
    if (!p.waitForStarted()) return L("Git is not installed.");
    p.waitForFinished(-1); const QString o = QString::fromUtf8(p.readAll()).trimmed();
    return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0 ? QString() : o.isEmpty() ? L("Git reported an error") : o;
}
// Liest hoechstens max Bytes: ein riesiger Commit darf den Speicher nicht fuellen
static QByteArray readMax(const QString &root, const QStringList &args, qint64 max, bool *cut, bool *ok) {
    QProcess p; p.setProcessEnvironment(env()); p.setStandardInputFile(QProcess::nullDevice()); p.setStandardErrorFile(QProcess::nullDevice());
    p.start("git", QStringList{"--literal-pathspecs", "-c", "core.quotePath=false", "-c", "log.showRoot=true"} + base(root) + args);
    QByteArray o; if (!p.waitForStarted()) { *ok = false; return o; }
    while (o.size() < max && (p.bytesAvailable() || p.waitForReadyRead(30000))) o += p.readAllStandardOutput();
    if (o.size() >= max) { *cut = true; p.kill(); p.waitForFinished(2000); return o; }
    *ok = (p.state() == QProcess::NotRunning || p.waitForFinished(30000)) && p.exitStatus() == QProcess::NormalExit && p.exitCode() <= 1; return o; // 1 heisst bei --no-index: Unterschiede gefunden
}
static QString pathOf(QByteArray s) { // Pfad aus einer +++/---/rename-Zeile, bei Sonderzeichen in Anfuehrungszeichen
    if (s.endsWith('\t')) s.chop(1);
    if (s.size() < 2 || !s.startsWith('"') || !s.endsWith('"')) return QString::fromUtf8(s);
    QByteArray o; static const QByteArray from = "abtnvfr", to = "\a\b\t\n\v\f\r";
    for (int i = 1; i < s.size() - 1; ++i) {
        if (s[i] != '\\') { o += s[i]; continue; }
        ++i; if (int k = from.indexOf(s[i]); k >= 0) o += to[k]; else if (s[i] >= '0' && s[i] <= '3') { o += char(s.mid(i, 3).toInt(nullptr, 8)); i += 2; } else o += s[i];
    }
    return QString::fromUtf8(o);
}
static QString strip(const QString &p) { return p == "/dev/null" ? QString() : p.mid(2); } // a/ und b/
// Was sich innerhalb einer Zeile geaendert hat: gleicher Anfang und gleiches Ende fallen weg
static void markPairs(QList<DiffLine> &l) {
    for (int i = 0; i < l.size();) {
        int d = i; while (d < l.size() && l[d].kind == '-') ++d;
        int a = d; while (a < l.size() && l[a].kind == '+') ++a;
        if (d > i && a - d == d - i) for (int k = 0; k < d - i; ++k) {
            auto &x = l[i + k], &y = l[d + k]; const int n = int(qMin(x.text.size(), y.text.size())); int s = 0, e = 0;
            while (s < n && x.text[s] == y.text[s]) ++s;
            while (e < n - s && x.text[x.text.size() - 1 - e] == y.text[y.text.size() - 1 - e]) ++e;
            // Ganze Woerter markieren; das deckt auch zweiteilige Zeichen wie Emojis ab
            auto word = [](QChar c) { return c.isLetterOrNumber() || c == '_' || c.isSurrogate(); }; auto cuts = [&](const QString &t, qsizetype i) { return i > 0 && i < t.size() && word(t[i - 1]) && word(t[i]); };
            while (s && (cuts(x.text, s) || cuts(y.text, s))) --s;
            while (e && (cuts(x.text, x.text.size() - e) || cuts(y.text, y.text.size() - e))) --e;
            if ((s + e) * 3 < n) continue; // fast alles anders: dann hilft die Markierung nicht
            x.mark = y.mark = s; x.end = int(x.text.size()) - e; y.end = int(y.text.size()) - e;
        }
        i = qMax(a, i + 1);
    }
}
QList<DiffFile> parseDiff(const QByteArray &out, int maxLines, bool *cut) {
    QList<DiffFile> r; int na = 0, nb = 0, a = 0, b = 0, total = 0; static const QRegularExpression hunk("^@@ -(\\d+)(?:,(\\d+))? \\+(\\d+)(?:,(\\d+))? @@ ?(.*)$");
    qsizetype at = 0; bool full = false, crlf = false, lf = false;
    auto done = [&] { if (r.isEmpty()) return; auto &l = r.last().lines; if (!(crlf && lf)) for (auto &x : l) if (x.text.endsWith(QChar(0x240d))) x.text.chop(1); markPairs(l); crlf = lf = false; };
    while (at < out.size()) {
        qsizetype e = out.indexOf('\n', at); if (e < 0) e = out.size(); const QByteArray s = out.mid(at, e - at); at = e + 1;
        if (s.startsWith('\\') && !r.isEmpty()) { if (!full) r.last().lines << DiffLine{'!', 0, 0, L("No line break at the end of the file")}; continue; } // steht auch nach der letzten gezaehlten Zeile
        if (na > 0 || nb > 0) {
            const char k = s.isEmpty() ? ' ' : s[0];
            DiffLine d; d.kind = k; if (k != '+') { d.a = a++; --na; } if (k != '-') { d.b = b++; --nb; }
            (k == '+' ? r.last().add : r.last().del) += k != ' ';
            if (full) continue;
            QByteArray raw = s.mid(1); if (raw.size() > 4000) { raw.truncate(4000); raw += " …"; }
            d.text = QString::fromUtf8(raw); if (k != ' ') (d.text.endsWith('\r') ? crlf : lf) = true;
            for (auto &c : d.text) if (c == '\r') c = QChar(0x240d); else if (c == QChar(0x2028) || c == QChar(0x2029) || c == QChar(0) || c == QChar(0xfdd0) || c == QChar(0xfdd1)) c = QChar(0xfffd);
            r.last().lines << d; if (++total >= maxLines) { full = true; if (cut) *cut = true; }
            continue;
        }
        if (s.startsWith("diff --git ")) { done(); r << DiffFile{}; // Pfad steht nur hier, wenn sich nur Rechte oder Binaerdaten aendern: beide Haelften sind dann gleich
            const QByteArray h = s.mid(11); if (h.startsWith('"')) { const int q = int(h.indexOf("\" \"")); r.last().path = strip(pathOf(h.mid(q + 2))); } else r.last().path = strip(QString::fromUtf8(h.mid(h.size() / 2 + 1)));
            continue; }
        if (r.isEmpty()) continue;
        auto &f = r.last();
        if (auto m = hunk.match(QString::fromUtf8(s)); m.hasMatch()) {
            a = m.captured(1).toInt(); na = m.capturedLength(2) ? m.captured(2).toInt() : 1; b = m.captured(3).toInt(); nb = m.capturedLength(4) ? m.captured(4).toInt() : 1;
            if (!full) f.lines << DiffLine{'@', a, b, m.captured(5).trimmed()};
        } else if (s.startsWith("+++ ")) { if (auto p = strip(pathOf(s.mid(4))); !p.isEmpty()) f.path = p; }
        else if (s.startsWith("--- ")) { if (auto p = strip(pathOf(s.mid(4))); !p.isEmpty()) f.path = p; }
        else if (s.startsWith("new file")) f.what = 'A'; else if (s.startsWith("deleted file")) f.what = 'D';
        else if (s.startsWith("rename from ")) { f.what = 'R'; f.from = pathOf(s.mid(12)); } else if (s.startsWith("rename to ")) f.path = pathOf(s.mid(10));
        else if (s.startsWith("old mode ")) f.lines << DiffLine{'!', 0, 0, L("The permissions were changed")};
        else if (s.startsWith("Binary files ")) f.binary = true;
    }
    done(); return r;
}
static QStringList diffArgs() {
    // Nichts aus der git-Konfiguration darf hier fremde Programme starten oder die Ausgabe veraendern
    QStringList a{"--patch", "--no-color", "--no-ext-diff", "--no-textconv", "--src-prefix=a/", "--dst-prefix=b/", "--submodule=short", "-U" + QString::number(cfgI("gitContext"))};
    if (cfgB("gitNoSpace")) a << "-w";
    return a;
}
static QHash<QString, QList<Section>> sectionsOf(const QByteArray &o) { // aus einem Vergleich ohne Umgebungszeilen
    QHash<QString, QList<Section>> r; QString path; int na = 0, nb = 0; char last = 0; Section *s = nullptr; static const QRegularExpression hunk("^@@ -(\\d+)(?:,(\\d+))? \\+(\\d+)(?:,(\\d+))? @@");
    for (qsizetype at = 0; at < o.size();) {
        qsizetype e = o.indexOf('\n', at); if (e < 0) e = o.size(); const QByteArray l = o.mid(at, e - at); at = e + 1;
        if (l.startsWith('\\')) { if (s && last == '+' && s->text.endsWith('\n')) s->text.chop(1); continue; }
        if (na > 0 || nb > 0) { last = l.isEmpty() ? ' ' : l[0]; if (last == '+') { --nb; if (s) s->text += l.mid(1) + '\n'; } else --na; continue; }
        if (l.startsWith("diff --git ")) { path.clear(); s = nullptr; }
        else if (l.startsWith("+++ ")) path = strip(pathOf(l.mid(4)));
        else if (l.startsWith("@@ ")) if (const auto m = hunk.match(QString::fromUtf8(l)); m.hasMatch()) {
            na = m.capturedLength(2) ? m.captured(2).toInt() : 1; nb = m.capturedLength(4) ? m.captured(4).toInt() : 1; s = nullptr;
            if (!path.isEmpty()) { auto &x = r[path]; x << Section{m.captured(1).toInt(), na, m.captured(3).toInt(), nb, {}, false}; s = &x.last(); }
        }
    }
    return r;
}
static constexpr qint64 diffBytes = 8 << 20; static constexpr int diffLines = 20000;
Diff diffWork(const QString &root, const QStringList &paths) {
    Diff d; bool born = false; read(root, {"rev-parse", "--verify", "-q", "HEAD"}, &born);
    const QString from = born ? "HEAD" : QString::fromUtf8(read(root, {"hash-object", "-t", "tree", "/dev/null"})).trimmed();
    QByteArray o = readMax(root, QStringList{"diff"} + diffArgs() + QStringList{"-M", from, "--"} + paths, diffBytes, &d.cut, &d.ok);
    if (!d.ok) return d;
    d.files = parseDiff(o, diffLines, &d.cut); int left = diffLines; for (auto &f : d.files) left -= int(f.lines.size());
    if (born) {
        // Welche Stellen schon vorgemerkt sind, zeigt der Vergleich des Vorgemerkten mit dem letzten Commit
        const QStringList raw{"--patch", "--no-color", "--no-ext-diff", "--no-textconv", "--src-prefix=a/", "--dst-prefix=b/", "--submodule=short", "-U0", "--inter-hunk-context=0", "--no-renames"};
        bool c1 = false, c2 = false, k1 = false, k2 = false; const auto now = sectionsOf(readMax(root, QStringList{"diff"} + raw + QStringList{"HEAD", "--"} + paths, diffBytes, &c1, &k1)), set = sectionsOf(readMax(root, QStringList{"diff", "--cached"} + raw + QStringList{"HEAD", "--"} + paths, diffBytes, &c2, &k2));
        if (!c1 && !c2 && k1 && k2) for (auto &f : d.files) {
            if (f.what != 'M' || f.binary) continue;
            f.sections = now.value(f.path); auto in = set.value(f.path);
            for (auto &s : f.sections) for (int i = 0; i < in.size(); ++i) if (s.same(in[i])) { s.on = true; in.removeAt(i); break; }
            f.foreign = !in.isEmpty();
        }
    }
    // Neue Dateien kennt git noch nicht, sie werden mit "nichts" verglichen
    int n = 0; for (auto &x : read(root, QStringList{"--literal-pathspecs", "ls-files", "-o", "--exclude-standard", "-z", "--"} + paths).split('\0')) {
        if (x.isEmpty()) continue;
        if (++n > 300 || left <= 0) { d.cut = true; break; }
        const QString p = QFile::decodeName(x); DiffFile f; f.path = p; f.what = 'A'; const QFileInfo i(root + '/' + p);
        if (p.endsWith('/')) f.lines << DiffLine{'!', 0, 0, L("This is a repository of its own")};
        else if (!i.isSymLink() && i.size() > 2 << 20) f.lines << DiffLine{'!', 0, 0, L("The file is too big to show")};
        else { bool c = false, ok = true; const auto l = parseDiff(readMax(root, QStringList{"diff", "--no-index"} + diffArgs() + QStringList{"--", "/dev/null", p}, diffBytes, &c, &ok), left, &c); d.cut |= c; if (!l.isEmpty()) { f = l[0]; f.path = p; } }
        left -= int(f.lines.size()); d.files << f;
    }
    std::sort(d.files.begin(), d.files.end(), [](auto &a, auto &b) { return a.path < b.path; });
    return d;
}
Diff diffCommit(const QString &root, const QString &hash, bool stash) {
    Diff d; if (hash.isEmpty() || hash.startsWith('-')) { d.ok = false; return d; }
    const QByteArray o = readMax(root, (stash ? QStringList{"stash", "show", "--include-untracked"} : QStringList{"show", "--format=", "--no-show-signature", "--diff-merges=first-parent"}) + diffArgs() + QStringList{"-M", hash}, diffBytes, &d.cut, &d.ok);
    if (!d.ok) return d;
    d.files = parseDiff(o, diffLines, &d.cut); if (!stash) d.message = QString::fromUtf8(read(root, {"log", "-1", "--no-show-signature", "--format=%B", hash})).trimmed();
    return d;
}
QList<RepoFile> changed(const QString &root, const QStringList &paths, bool *ok) { return filesOf(read(root, QStringList{"--literal-pathspecs", "status", "--porcelain=v1", "-z", "-unormal", "--"} + paths, ok)); }
QString discard(const QString &root, const QList<RepoFile> &files) {
    QStringList all; for (auto &f : files) for (auto p : {f.path, f.x == 'C' ? QString() : f.from}) { while (p.endsWith('/')) p.chop(1); if (!p.isEmpty() && !all.contains(p)) all << p; }
    if (all.isEmpty()) return {};
    QSet<QString> known; for (auto &x : read(root, QStringList{"--literal-pathspecs", "ls-tree", "-r", "-z", "HEAD", "--"} + all).split('\0')) {
        const int t = int(x.indexOf('\t')); if (t < 0) continue; const QString p = QFile::decodeName(x.mid(t + 1));
        if (x.startsWith("160000")) return L("“%1” is a repository inside this one. Discard the changes there.").arg(p);
        known << p;
    }
    // Erst sichern, dann zuruecksetzen: was nicht in den Papierkorb geht, bleibt unberuehrt
    QStringList done, back; QString bad;
    for (auto &p : all) {
        const QString full = root + '/' + p; const QFileInfo i(full);
        if (i.isSymLink() ? !QFile::remove(full) : i.exists() && !QFile::moveToTrash(full)) { bad = p; break; }
        done << p; if (known.contains(p)) back << p;
    }
    QString e; if (!done.isEmpty()) e = exec(root, QStringList{"reset", "-q", "--"} + done);
    if (e.isEmpty() && !back.isEmpty()) e = exec(root, QStringList{"restore", "--source=HEAD", "--worktree", "--"} + back);
    if (!e.isEmpty()) return e + "\n\n" + L("The previous versions are in the trash.");
    return bad.isEmpty() ? QString() : L("“%1” could not be moved to the trash, so it was not changed.").arg(bad);
}
// Schreibt Bytes als Objekt nach git, ohne die Datei im Ordner anzufassen
static QString store(const QString &root, const QByteArray &data) {
    QProcess p; p.setProcessEnvironment(env()); p.start("git", base(root) + QStringList{"hash-object", "-w", "--stdin"}); if (!p.waitForStarted()) return {};
    p.write(data); p.closeWriteChannel(); if (p.state() != QProcess::NotRunning) p.waitForFinished(-1);
    return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0 ? QString::fromUtf8(p.readAllStandardOutput()).trimmed() : QString();
}
static QList<QByteArray> linesOf(const QByteArray &x) { QList<QByteArray> l; for (qsizetype at = 0; at < x.size();) { qsizetype e = x.indexOf('\n', at); e = e < 0 ? x.size() : e + 1; l << x.mid(at, e - at); at = e; } return l; }
QString pickSections(const QString &root, const QString &path, const QList<Section> &seen, const QList<bool> &want) {
    const QString stale = L("The file has changed in the meantime. Check the changes again.");
    const Diff d = diffWork(root, {path}); if (d.files.size() != 1 || d.files[0].sections.size() != seen.size() || seen.size() != want.size() || seen.isEmpty()) return stale;
    for (int i = 0; i < seen.size(); ++i) if (!seen[i].same(d.files[0].sections[i])) return stale;
    if (!want.contains(false)) return exec(root, {"add", "--", path});
    // Vorgemerkt wird der letzte Commit plus genau die gewuenschten Stellen
    bool ok = false; const auto old = linesOf(read(root, {"cat-file", "blob", "HEAD:" + path}, &ok)); if (!ok) return L("Git reported an error");
    QByteArray out; int at = 0;
    for (int i = 0; i < seen.size(); ++i) {
        const auto &s = seen[i]; const int from = s.del ? s.a - 1 : s.a; if (from < at || from + s.del > old.size()) return stale;
        while (at < from) out += old[at++];
        if (want[i]) { if (!out.isEmpty() && !out.endsWith('\n')) out += '\n'; out += s.text; at += s.del; }
    }
    while (at < old.size()) out += old[at++];
    const QByteArray entry = read(root, {"--literal-pathspecs", "ls-files", "-s", "-z", "--", path}); const QString mode = QString::fromUtf8(entry.left(entry.indexOf(' ')));
    if (mode != "100644" && mode != "100755") return stale;
    const QString sha = store(root, out); if (sha.isEmpty()) return L("Git reported an error");
    return exec(root, {"update-index", "--cacheinfo", mode + "," + sha + "," + path});
}
ConflictFile loadConflict(const QString &root, const QString &path) {
    ConflictFile c; const auto st = read(root, {"--literal-pathspecs", "ls-files", "-u", "-z", "--", path}).split('\0'); c.hasA = c.hasB = false;
    for (auto &x : st) if (const int t = int(x.indexOf('\t')); t > 1) { c.ok = true; c.hasA |= x[t - 1] == '2'; c.hasB |= x[t - 1] == '3'; c.module |= x.startsWith("160000"); }
    if (!c.ok || c.module) return c;
    const QFileInfo info(root + '/' + path); QFile f(info.filePath());
    if (!c.hasA || !c.hasB || info.isSymLink() || info.size() > diffBytes || !f.open(QIODevice::ReadOnly)) { c.whole = true; return c; }
    c.raw = f.readAll(); if (c.raw.left(8000).contains('\0')) { c.whole = true; return c; }
    enum { Same, A, Base, B } at = Same; ConflictPart p;
    for (auto &l : linesOf(c.raw)) {
        QByteArray t = l; while (t.endsWith('\n') || t.endsWith('\r')) t.chop(1);
        const bool open = t.startsWith("<<<<<<< ") || t == "<<<<<<<", mid = t == "=======", base = t.startsWith("||||||| ") || t == "|||||||", end = t.startsWith(">>>>>>> ") || t == ">>>>>>>";
        if (at == Same) { if (open) { if (!p.same.isEmpty()) c.parts << p; p = {}; p.open = true; at = A; if (c.nameA.isEmpty()) c.nameA = QString::fromUtf8(t.mid(8)); } else if (end) c.whole = true; else p.same += l; }
        else if (open) c.whole = true;
        else if (at == A && base) at = Base; else if ((at == A || at == Base) && mid) at = B; else if (at == B && mid) c.whole = true; // steht "=======" im Text selbst, laesst es sich nicht sicher zuordnen
        else if (at == B && end) { if (c.nameB.isEmpty()) c.nameB = QString::fromUtf8(t.mid(8)); c.parts << p; p = {}; at = Same; }
        else if (end || base) c.whole = true;
        else if (at == A) p.a += l; else if (at == B) p.b += l;
    }
    if (at != Same) c.whole = true;
    if (!p.same.isEmpty() && !p.open) c.parts << p;
    if (c.whole) c.parts.clear();
    return c;
}
QString solve(const QString &root, const QString &path, const QByteArray &seen, const QList<int> &take) {
    const QString stale = L("The file has changed in the meantime. Check the changes again."); const ConflictFile c = loadConflict(root, path);
    if (!c.ok || c.whole || c.module || c.raw != seen || c.count() != take.size() || take.contains(0)) return stale;
    QByteArray out; int n = 0; auto put = [&](const QByteArray &x) { if (!x.isEmpty() && !out.isEmpty() && !out.endsWith('\n')) out += '\n'; out += x; };
    for (auto &p : c.parts) { if (!p.open) { put(p.same); continue; } const int t = take[n++]; if (t & 1) put(p.a); if (t & 2) put(p.b); }
    QSaveFile f(root + '/' + path); f.setDirectWriteFallback(true); if (!f.open(QIODevice::WriteOnly) || f.write(out) != out.size() || !f.commit()) return L("Could not save") + ": " + f.errorString();
    return exec(root, {"add", "--", path});
}
QString solveWhole(const QString &root, const QString &path, bool second) {
    const ConflictFile c = loadConflict(root, path); if (!c.ok || c.module) return L("The file has changed in the meantime. Check the changes again.");
    const QString full = root + '/' + path; const QFileInfo i(full);
    if (i.isSymLink() ? !QFile::remove(full) : i.exists() && !QFile::moveToTrash(full)) return L("“%1” could not be moved to the trash, so it was not changed.").arg(path);
    if (second ? !c.hasB : !c.hasA) return exec(root, {"rm", "-q", "--", path});
    if (const QString e = exec(root, {"checkout", second ? "--theirs" : "--ours", "--", path}); !e.isEmpty()) return e;
    return exec(root, {"add", "--", path});
}
QString stashRef(const QString &root, const QString &hash) {
    const auto l = read(root, {"stash", "list", "--format=%H"}).split('\n'); const int n = int(l.indexOf(hash.toUtf8())); return n < 0 ? QString() : QString("stash@{%1}").arg(n);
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
    auto *p = process(ctx); p->setProcessEnvironment(e); p->setStandardInputFile(QProcess::nullDevice());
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
    auto *p = process(ctx); p->setStandardOutputFile(QProcess::nullDevice()); p->setStandardErrorFile(QProcess::nullDevice()); // das Token wird verworfen, nur der Rueckgabewert zaehlt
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
