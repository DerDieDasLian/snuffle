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
QStringList scan(const QString &base, int depth); // lokale Repositories finden, laeuft im Hintergrund
}
