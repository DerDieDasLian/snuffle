#pragma once
#include <QHash>
#include <QObject>
#include <QStringList>
#include <functional>
struct GitInfo { QString root, branch; int ahead = 0, behind = 0, staged = 0; QHash<QString, char> status; };
struct Branch { QString name, upstream, track; qint64 date = 0; bool remote = false, current = false; };
struct RepoFile { QString path, from; char x = ' ', y = ' '; };
struct Commit { QString hash, subject, author; qint64 date = 0; QString refs; int parents = 1; bool local = false; }; // local: noch auf keinem Server
struct Stash { QString hash, text; qint64 date = 0; };
struct RepoState { QString root, upstream, busy; GitInfo info; QList<Branch> branches; QList<RepoFile> files; QList<Commit> log; QStringList remotes; QList<Stash> stashes; bool ok = false; };
// kind: ' ' gleich, '+' neu, '-' alt, '@' Sprung, '!' Hinweis. mark/end: der geaenderte Teil der Zeile
struct DiffLine { char kind = ' '; int a = 0, b = 0; QString text; int mark = 0, end = 0; };
// Eine zusammenhaengende geaenderte Stelle, mit den Bytes wie sie im Commit stehen. a/del: Zeilen im letzten Commit (bei del 0 kommt add hinter Zeile a), b: Zeile in der Datei
struct Section { int a = 0, del = 0, b = 0, add = 0; QByteArray text; bool on = false; bool same(const Section &o) const { return a == o.a && del == o.del && text == o.text; } };
struct DiffFile { QString path, from; char what = 'M'; bool binary = false; int add = 0, del = 0; QList<DiffLine> lines; QList<Section> sections; bool foreign = false; }; // foreign: vorgemerkt ist auch etwas, das so nicht mehr in der Datei steht
// Datei mit Konflikten, zerlegt an den Markierungen. whole: nur als Ganzes entscheidbar (Bild, geloescht, unklare Markierungen)
struct ConflictPart { bool open = false; QByteArray same, a, b; };
struct ConflictFile { QByteArray raw; QList<ConflictPart> parts; QString nameA, nameB; bool whole = false, hasA = true, hasB = true, module = false, ok = false; int count() const { int n = 0; for (auto &p : parts) n += p.open; return n; } };
struct Diff { QList<DiffFile> files; QString message; bool cut = false, ok = true; };
namespace Git {
QList<DiffFile> parseDiff(const QByteArray &out, int maxLines, bool *cut = nullptr);
// Alle drei im Hintergrund aufrufen
Diff diffWork(const QString &root, const QStringList &paths);   // alles seit dem letzten Commit, auch neue Dateien
Diff diffCommit(const QString &root, const QString &hash, bool stash = false);
QString pickSections(const QString &root, const QString &path, const QList<Section> &seen, const QList<bool> &want); // genau diese Stellen vormerken; Fehlertext oder leer
ConflictFile loadConflict(const QString &root, const QString &path);
QString solve(const QString &root, const QString &path, const QByteArray &seen, const QList<int> &take); // je Stelle 1 = a, 2 = b, 3 = beide
QString solveWhole(const QString &root, const QString &path, bool second);
QList<RepoFile> changed(const QString &root, const QStringList &paths, bool *ok = nullptr);
QString discard(const QString &root, const QList<RepoFile> &files); // jetzige Fassung in den Papierkorb, dann letzter Commit; Fehlertext oder leer
QString exec(const QString &root, const QStringList &args);     // im Hintergrund, ohne Zeitgrenze; Fehlertext oder leer
QString stashRef(const QString &root, const QString &hash);     // stash@{n} zum Hash, die Nummern verschieben sich
RepoState load(const QString &root, int logCount); // im Hintergrund aufrufen
QByteArray read(const QString &root, const QStringList &args, bool *ok = nullptr);
QString findRoot(const QString &dir);
GitInfo parse(const QByteArray &out, const QString &root, const QString &dir);
void status(QObject *ctx, const QString &dir, std::function<void(GitInfo)> done);
void run(QObject *ctx, const QString &root, const QStringList &args, std::function<void(bool, QString)> done);
QString link(const QString &text);     // Adresse zum Klonen aus Eingabe oder Browser-Link, leer wenn es keine ist
QString nameOf(const QString &link);   // Ordnername wie bei git clone
QString clone(const QString &link, const QString &dest, std::function<bool(int)> tick); // im Hintergrund; tick(Prozent) liefert false zum Abbrechen; Fehlertext oder leer
// GitHub ueber dessen eigenes Programm gh; Snuffle sieht das Token nie
void ghReady(QObject *ctx, std::function<void(QString)> done); // leer, sonst was fehlt
struct GhItem { QString name, about, link; bool hidden = false; };
void ghList(QObject *ctx, std::function<void(QList<GhItem>, QString)> done); // eigene und geteilte Repositories, zuletzt geaenderte zuerst
struct GhRepo { QString name, about; bool open = false; };
QString ghCreate(const QString &root, const GhRepo &r, std::function<bool(int)> tick); // im Hintergrund: anlegen, verbinden, hochladen; Fehlertext oder leer
QStringList scan(const QString &base, int depth); // lokale Repositories finden, laeuft im Hintergrund
}
