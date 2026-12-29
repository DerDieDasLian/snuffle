#include "s3.h"
#include "dirmodel.h"
#include "i18n.h"
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
#include <QtConcurrent>
#include <cerrno>
#include <sys/stat.h>
namespace S3 {
QString Config::uri() const {
    QUrlQuery q; auto put = [&](const char *k, const QString &v) { if (!v.isEmpty()) q.addQueryItem(k, QString::fromLatin1(QUrl::toPercentEncoding(v))); };
    put("name", name); put("provider", provider); put("endpoint", endpoint); put("region", region); put("key", key); put("bucket", bucket); if (save) put("save", "1");
    return "s3://storage?" + q.query(QUrl::FullyEncoded);
}
Config Config::from(const QString &uri) {
    const QUrlQuery q{QUrl(uri)}; auto get = [&](const char *k) { return q.queryItemValue(k, QUrl::FullyDecoded); };
    Config c; c.name = cleanName(get("name")); c.provider = get("provider"); c.endpoint = get("endpoint"); c.region = get("region"); c.key = get("key"); c.bucket = get("bucket"); c.save = get("save") == "1"; return c;
}
QString cleanName(QString n) {
    static const QRegularExpression bad("[/\\x00-\\x1f]+"); n = n.replace(bad, " ").simplified(); while (n.startsWith('.')) n.remove(0, 1);
    return n.left(60).trimmed();
}
// "konto" enthaelt die Buckets als oberste Ordner, "bucket" gleich die Dateien; isBucketPath() erkennt es daran
QString Config::mountPoint() const { return s3Root() + (bucket.isEmpty() ? "/account/" : "/bucket/") + cleanName(name); }
DbConfig Config::secret() const { DbConfig d; d.kind = "s3"; d.name = name; d.host = endpoint; d.user = key; d.save = save; return d; }
QString program() { return QStandardPaths::findExecutable("rclone"); }
QString installHint() {
    for (auto &[tool, cmd] : {std::pair{"pacman", "sudo pacman -S rclone"}, {"apt", "sudo apt install rclone fuse3"}, {"dnf", "sudo dnf install rclone fuse3"}, {"zypper", "sudo zypper install rclone fuse3"}}) if (!QStandardPaths::findExecutable(tool).isEmpty()) return cmd;
    return "https://rclone.org/install/";
}
static QString fusermount() { const QString f = QStandardPaths::findExecutable("fusermount3"); return f.isEmpty() ? QString("fusermount") : f; }
static QStringList mounts() {
    QFile f("/proc/self/mounts"); QStringList l; if (!f.open(QIODevice::ReadOnly)) return l;
    for (auto &line : f.readAll().split('\n')) { QByteArray p = line.split(' ').value(1); for (auto [a, b] : {std::pair{"\\040", " "}, {"\\011", "\t"}, {"\\012", "\n"}, {"\\134", "\\"}}) p.replace(a, b); l << QFile::decodeName(p); }
    return l;
}
bool mounted(const QString &p) { return mounts().contains(p); }
static bool dead(const QString &p) { struct stat s; return ::stat(QFile::encodeName(p), &s) != 0 && (errno == ENOTCONN || errno == EIO); }
struct Ran { int code = -1; QString log; };
static Ran run(const QString &prog, const QStringList &args, const QProcessEnvironment &env, int ms) {
    QProcess p; p.setProcessEnvironment(env); p.setWorkingDirectory("/"); p.setStandardOutputFile(QProcess::nullDevice()); p.setStandardInputFile(QProcess::nullDevice()); p.start(prog, args);
    if (!p.waitForStarted(5000)) return {-1, p.errorString()};
    if (!p.waitForFinished(ms)) { p.kill(); p.waitForFinished(1000); return {-1, "timeout"}; }
    return {p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1, QString::fromUtf8(p.readAllStandardError())};
}
QString explain(const QString &log, const Config &c) {
    auto has = [&](std::initializer_list<const char *> l) { for (auto *s : l) if (log.contains(QLatin1String(s), Qt::CaseInsensitive)) return true; return false; };
    if (has({"SignatureDoesNotMatch", "InvalidAccessKeyId", "Unauthorized", "StatusCode: 401", "status code: 401"})) return L("The access key or the secret key is wrong.");
    if (has({"AccessDenied", "Forbidden", "StatusCode: 403", "status code: 403"})) return c.bucket.isEmpty() ? L("This key may not list all buckets. Enter the name of your bucket.") : L("This key has no access to the bucket “%1”.").arg(c.bucket);
    if (has({"NoSuchBucket", "directory not found"})) return L("There is no bucket called “%1” here.").arg(c.bucket);
    if (has({"no such host", "connection refused", "network is unreachable", "no route to host", "timeout", "deadline exceeded"})) return L("The server “%1” cannot be reached.").arg(c.endpoint);
    if (has({"certificate", "x509", "server gave HTTP response to HTTPS client"})) return L("The server “%1” has no valid encryption.").arg(c.endpoint);
    if (has({"fusermount", "fuse"})) return L("Your system cannot show it as a folder. The package “fuse3” may be missing.");
    static const QRegularExpression stamp(R"(^\d{4}/\d\d/\d\d \d\d:\d\d:\d\d \w+ *: )"); QString last = log.trimmed().section('\n', -1); return last.remove(stamp).left(400);
}
static QString provider(const Config &c) { return c.provider == "aws" ? "AWS" : c.provider == "r2" ? "Cloudflare" : "Other"; }
void connect(QObject *ctx, const Config &c, const QString &given, std::function<void(Trouble, QString)> done) {
    using R = std::pair<Trouble, QString>;
    QtConcurrent::run([c, given]() -> R {
        const QString at = c.mountPoint(), rc = program();
        if (mounted(at)) { if (!dead(at)) return {None, {}}; run(fusermount(), {"-u", "-z", at}, QProcessEnvironment::systemEnvironment(), 5000); }
        if (rc.isEmpty()) return {Other, L("This needs the program “rclone”. Install it, then try again:") + "\n\n" + installHint()};
        const QString pw = given.isEmpty() ? Db::password(c.secret()) : given; if (pw.isEmpty()) return {Secret, {}};
        // Die Zugangsdaten gehen nur ueber die Umgebung an rclone: nie auf die Kommandozeile, nie in eine Datei
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment(); auto set = [&](const char *k, const QString &v) { env.insert(QString("RCLONE_CONFIG_SNUFFLE_") + k, v); };
        set("TYPE", "s3"); set("PROVIDER", provider(c)); set("ACCESS_KEY_ID", c.key); set("SECRET_ACCESS_KEY", pw); set("ENDPOINT", c.provider == "aws" ? QString() : c.endpoint); set("REGION", c.region); set("ENV_AUTH", "false");
        // Als Umgebung statt als Schalter, denn aeltere Versionen brechen bei unbekannten Schaltern ab
        for (auto [k, v] : {std::pair{"RCLONE_S3_DIRECTORY_MARKERS", "true"}, {"RCLONE_S3_NO_CHECK_BUCKET", "true"}, {"RCLONE_S3_CHUNK_SIZE", "16M"}}) if (!env.contains(k)) env.insert(k, v);
        const QString remote = "snuffle:" + c.bucket;
        if (const Ran r = run(rc, {"lsf", "--config", "", "--max-depth", "1", "--contimeout", "10s", "--retries", "1", "--low-level-retries", "2", remote}, env, 45000); r.code != 0) { const QString e = explain(r.log, c); return {e == L("The access key or the secret key is wrong.") ? Secret : Other, e}; }
        if (!QDir().mkpath(at)) return {Other, L("The folder “%1” could not be created.").arg(at)};
        QFile::setPermissions(s3Root(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const QString cache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/snuffle/s3/" + QString::fromLatin1(QUrl::toPercentEncoding(c.name));
        // write-back 0: Schliessen einer Datei wartet auf das Hochladen und meldet Fehler. So gilt eine Kopie erst als fertig, wenn sie wirklich oben ist.
        const Ran m = run(rc, {"mount", "--config", "", "--daemon", "--daemon-timeout", "15s", "--vfs-cache-mode", "minimal", "--vfs-write-back", "0", "--vfs-read-chunk-size", "4M", "--use-server-modtime", "--dir-cache-time", "10s", "--cache-dir", cache, remote, at}, env, 30000);
        if (m.code != 0 || !mounted(at)) return {Other, explain(m.log, c)};
        return {None, given.isEmpty() ? QString() : Db::remember(c.secret(), given)}; // Fehlertext nur, wenn der Schluesselbund streikt
    }).then(ctx, [done](R r) { done(r.first, r.second); });
}
void disconnect(QObject *ctx, const Config &c, std::function<void(QString)> done) {
    QtConcurrent::run([at = c.mountPoint()] {
        if (!mounted(at)) return QString();
        Ran r; for (int i = 0; i < 6; ++i) { r = run(fusermount(), {"-u", at}, QProcessEnvironment::systemEnvironment(), 10000); if (r.code == 0) { QDir().rmdir(at); return QString(); } QThread::msleep(300); } // gerade geschlossene Ordner brauchen einen Moment
        return r.log.contains("busy") ? L("A program is still using files there.") : r.log.trimmed();
    }).then(ctx, done);
}
}
