#pragma once
#include <QHash>
#include <QObject>
#include <QStringList>
#include <functional>
struct GitInfo { QString root, branch; int ahead = 0, behind = 0, staged = 0; QHash<QString, char> status; };
struct Branch { QString name, upstream, track; qint64 date = 0; bool remote = false, current = false; };
struct RepoFile { QString path, from; char x = ' ', y = ' '; };
struct Commit { QString hash, subject, author; qint64 date = 0; QString refs; };
struct RepoState { QString root, upstream, busy; GitInfo info; QList<Branch> branches; QList<RepoFile> files; QList<Commit> log; QStringList remotes; bool ok = false; };
namespace Git {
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
