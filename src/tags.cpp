#include "i18n.h"
#include "tags.h"
#include <QDir>
#include <QFile>
#include <QHash>
#include <QMutex>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <cerrno>
#include <cstring>
#include <sys/xattr.h>
namespace Tags {
const Def defs[7] = {{"Red", "#ff5f57"}, {"Orange", "#ff9f2e"}, {"Yellow", "#f5cf3a"}, {"Green", "#4cc95a"},
                     {"Blue", "#3d9bff"}, {"Purple", "#bf6ae0"}, {"Gray", "#98989d"}};
static const char *kAttr = "user.xdg.tags";
#ifdef __APPLE__ // dort mit zwei Angaben mehr
#undef ENODATA
#define ENODATA ENOATTR
static ssize_t getxattr(const char *p, const char *n, void *b, size_t l) { return ::getxattr(p, n, b, l, 0, 0); }
static int setxattr(const char *p, const char *n, const void *b, size_t l, int f) { return ::setxattr(p, n, b, l, 0, f); }
static int removexattr(const char *p, const char *n) { return ::removexattr(p, n, 0); }
#endif
static QMutex mtx;
static QSet<QString> idx;
static bool loaded = false;

QString label(const QString &t) { QString n = QSettings().value("sideNames").toMap().value("tag:" + t).toString(); return n.isEmpty() ? L(t) : n; }
QColor color(const QString &t) {
    for (auto &d : defs) if (t == QString::fromUtf8(d.name)) return QColor(d.color);
    return QColor("#98989d");
}
QStringList read(const QByteArray &p) {
    char buf[1024];
    ssize_t n = getxattr(p.constData(), kAttr, buf, sizeof buf);
    if (n <= 0) return {};
    auto l = QString::fromUtf8(buf, n).split(',', Qt::SkipEmptyParts);
    static const QHash<QString, QString> old{{"Rot", "Red"}, {"Gelb", "Yellow"}, {"Grün", "Green"}, {"Blau", "Blue"}, {"Lila", "Purple"}, {"Grau", "Gray"}}; // bis Version 0.2 auf Deutsch gespeichert
    for (auto &t : l) t = old.value(t, t);
    return l;
}
QString write(const QString &path, const QStringList &tags) {
    QByteArray p = QFile::encodeName(path), v = tags.join(',').toUtf8();
    int r = tags.isEmpty() ? removexattr(p, kAttr) : setxattr(p, kAttr, v.constData(), v.size(), 0);
    if (r != 0 && !(tags.isEmpty() && errno == ENODATA))
        return errno == EOPNOTSUPP ? (L("This drive does not support tags."))
                                   : QString::fromLocal8Bit(strerror(errno));
    if (!tags.isEmpty()) remember({path});
    return {};
}
static QString file() { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/tags.txt"; }
static void load() {
    if (loaded) return;
    loaded = true;
    QFile f(file());
    if (f.open(QIODevice::ReadOnly))
        for (auto &l : f.readAll().split('\0')) if (!l.isEmpty()) idx.insert(QString::fromUtf8(l));
}
void remember(const QStringList &paths) {
    QMutexLocker l(&mtx);
    load();
    auto before = idx.size();
    for (auto &p : paths) idx.insert(p);
    if (idx.size() == before) return;
    QDir().mkpath(QFileInfo(file()).path());
    QSaveFile f(file());
    if (!f.open(QIODevice::WriteOnly)) return;
    for (auto &p : std::as_const(idx)) { f.write(p.toUtf8()); f.write("\0", 1); }
    f.commit();
}
QStringList known() { QMutexLocker l(&mtx); load(); return idx.values(); }
}
