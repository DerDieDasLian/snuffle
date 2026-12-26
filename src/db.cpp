#include <libsecret/secret.h> // vor Qt, weil GLib "signals" als Namen benutzt
#include "i18n.h"
#include "db.h"
#include "settings.h"
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLibrary>
#include <QMutex>
#include <QRegularExpression>
#include <QSettings>
#include <QUrl>
#include <QUrlQuery>
#include <QtConcurrent>
#include <libpq-fe.h>
#include <sqlite3.h>
static QString cell(const char *p, qsizetype n) { // NULL bleibt ein null-QString, leerer Text nicht
    if (!p) return {};
    if (!n) return QStringLiteral("");
    QByteArrayView v(p, n);
    if (!v.isValidUtf8() || v.contains('\0')) return "0x" + QString::fromLatin1(v.first(qMin<qsizetype>(n, 2000)).toByteArray().toHex());
    return QString::fromUtf8(v);
}
static const QString gap = R"((?:\s|--[^\n]*(?:\n|$)|/\*.*?\*/)*)"; // Leerraum und Kommentare
static QString readOnlyText() { return L("Only reading is possible. Turn on “Allow writing” to change something."); }
static bool local(const QString &h) { return h.isEmpty() || h.startsWith('/') || h == "localhost" || h == "127.0.0.1" || h == "::1"; }

class PgDriver : public DbDriver {
    PGconn *m_c = nullptr; PGcancel *m_x = nullptr; QMutex m_mtx;
    void setCancel(PGcancel *c) { QMutexLocker l(&m_mtx); if (m_x) PQfreeCancel(m_x); m_x = c; }
    QString err() const { return QString::fromUtf8(PQerrorMessage(m_c)).trimmed(); }
    bool cmd(const char *q) { PGresult *r = PQexec(m_c, q); bool ok = PQresultStatus(r) == PGRES_COMMAND_OK; PQclear(r); return ok; }
public:
    ~PgDriver() override { setCancel(nullptr); if (m_c) PQfinish(m_c); }
    void cancel() override { QMutexLocker l(&m_mtx); char e[256]; if (m_x) PQcancel(m_x, e, sizeof e); }
    QString open(const DbConfig &c, const QString &pw, bool *need) override {
        QList<QByteArray> store; store.reserve(20); std::vector<const char *> k, v;
        auto add = [&](const char *key, const QString &val) { if (val.isEmpty()) return; store << val.toUtf8(); k.push_back(key); v.push_back(store.last().constData()); };
        add("host", c.host); add("port", c.port); add("dbname", c.db); add("user", c.user); add("password", pw);
        add("connect_timeout", QString::number(cfgI("dbTimeout"))); add("client_encoding", "UTF8"); add("application_name", "snuffle");
        add("sslmode", c.ssl == "auto" ? (Db::provider(c.host).isEmpty() ? "prefer" : "require") : c.ssl == "verify" ? "verify-full" : c.ssl == "off" ? "disable" : "require");
        const QUrlQuery q(c.extra);
        for (auto x : {"channel_binding", "options", "sslrootcert", "sslcert", "sslkey"}) add(x, q.queryItemValue(x, QUrl::FullyDecoded));
        if (c.ssl == "verify" && !q.hasQueryItem("sslrootcert")) add("sslrootcert", "system");
        k.push_back(nullptr); v.push_back(nullptr);
        m_c = PQconnectdbParams(k.data(), v.data(), 0);
        if (PQstatus(m_c) == CONNECTION_OK) return {};
        *need = PQconnectionNeedsPassword(m_c) || (!pw.isEmpty() && PQconnectionUsedPassword(m_c));
        QString e = err();
        static const QRegularExpression direct(R"(^db\.[a-z0-9]+\.supabase\.co$)");
        if (direct.match(c.host).hasMatch() && !*need) e += "\n" + L("Supabase offers this address only over IPv6. If your network has no IPv6, copy the “Session pooler” link in Supabase instead.");
        return e;
    }
    DbResult run(const QString &sql, int limit, bool write, bool single) override {
        DbResult out;
        if (!write && !single) { // die Nur-Lese-Transaktion darf nicht vorzeitig enden
            static const QRegularExpression leave("(?:^|;)" + gap + R"((?:commit|end|rollback|abort|set|reset|start)\b)", QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
            if (leave.match(sql).hasMatch()) { out.error = readOnlyText(); return out; }
        }
        // Je Abfrage eine Transaktion statt einer Sitzungs-Einstellung: das funktioniert auch hinter PgBouncer (Neon, Supabase)
        if (!write && !cmd("BEGIN TRANSACTION READ ONLY")) { out.error = err(); out.lost = PQstatus(m_c) == CONNECTION_BAD; return out; }
        const QByteArray u = sql.toUtf8();
        if (!(single ? PQsendQueryParams(m_c, u, 0, nullptr, nullptr, nullptr, nullptr, 0) : PQsendQuery(m_c, u))) { out.error = err(); out.lost = PQstatus(m_c) == CONNECTION_BAD; return out; }
        PQsetSingleRowMode(m_c);
        setCancel(PQgetCancel(m_c));
        bool cancelled = false;
        while (PGresult *r = PQgetResult(m_c)) {
            auto st = PQresultStatus(r);
            if (st == PGRES_SINGLE_TUPLE || st == PGRES_TUPLES_OK) {
                if (st == PGRES_TUPLES_OK && PQntuples(r) == 0 && !out.cols.isEmpty() && out.status.isEmpty() && !out.rows.isEmpty()) {
                    out.status = QString::fromUtf8(PQcmdStatus(r)); // Abschluss des Einzelzeilen-Modus
                } else {
                    if (!out.status.isEmpty() || out.cols.isEmpty()) {
                        out = {};
                        for (int i = 0; i < PQnfields(r); ++i) out.cols << QString::fromUtf8(PQfname(r, i));
                    }
                    for (int row = 0; row < PQntuples(r); ++row) {
                        if (out.rows.size() >= limit) {
                            out.truncated = true;
                            if (!write && !cancelled) { cancelled = true; cancel(); } // beim Schreiben wuerde ein Abbruch Aenderungen zuruecknehmen
                            break;
                        }
                        QList<QString> v;
                        for (int i = 0; i < PQnfields(r); ++i) v << (PQgetisnull(r, row, i) ? QString() : cell(PQgetvalue(r, row, i), PQgetlength(r, row, i)));
                        out.rows << v;
                    }
                    if (st == PGRES_TUPLES_OK) out.status = QString::fromUtf8(PQcmdStatus(r));
                }
            } else if (st == PGRES_COMMAND_OK) { out = {}; out.status = QString::fromUtf8(PQcmdStatus(r)); }
            else if (st == PGRES_COPY_IN || st == PGRES_COPY_BOTH) PQputCopyEnd(m_c, "COPY FROM STDIN is not supported here");
            else if (st == PGRES_COPY_OUT) { char *b; while (PQgetCopyData(m_c, &b, 0) > 0) PQfreemem(b); out.error = L("COPY TO STDOUT is not shown here."); }
            else if (st == PGRES_FATAL_ERROR && !cancelled) out.error = QString::fromUtf8(PQresultErrorMessage(r)).trimmed();
            PQclear(r);
            if (PQstatus(m_c) == CONNECTION_BAD) { out.error = L("Connection lost.") + " " + out.error; out.lost = true; break; }
        }
        setCancel(nullptr);
        if (!write && !out.lost) cmd("ROLLBACK");
        return out;
    }
};

class SqliteDriver : public DbDriver {
    sqlite3 *m_c = nullptr; QMutex m_mtx; QString m_path;
    QString reopen(bool write) {
        sqlite3 *n = nullptr;
        int rc = sqlite3_open_v2(m_path.toUtf8(), &n, (write ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READONLY) | SQLITE_OPEN_NOMUTEX, nullptr);
        if (rc == SQLITE_OK) { sqlite3_busy_timeout(n, 3000); rc = sqlite3_exec(n, "SELECT count(*) FROM sqlite_schema", nullptr, nullptr, nullptr); }
        QString e = rc == SQLITE_OK ? QString() : QString::fromUtf8(sqlite3_errmsg(n));
        if (!e.isEmpty()) { sqlite3_close(n); return e; }
        QMutexLocker l(&m_mtx); sqlite3_close(m_c); m_c = n;
        return {};
    }
public:
    ~SqliteDriver() override { sqlite3_close(m_c); }
    void cancel() override { QMutexLocker l(&m_mtx); if (m_c) sqlite3_interrupt(m_c); }
    QString open(const DbConfig &c, const QString &, bool *) override { m_path = c.db; return QFileInfo(m_path).isFile() ? reopen(false) : L("The file “%1” does not exist.").arg(m_path); }
    QString setWritable(bool w) override { return reopen(w); }
    DbResult run(const QString &sql, int limit, bool, bool single) override {
        DbResult out; QByteArray u = sql.toUtf8(); const char *p = u.constData();
        int before = sqlite3_total_changes(m_c);
        for (int n = 0; *p; ) {
            sqlite3_stmt *s = nullptr;
            if (sqlite3_prepare_v2(m_c, p, -1, &s, &p) != SQLITE_OK) { out.error = QString::fromUtf8(sqlite3_errmsg(m_c)); return out; }
            if (!s) continue; // nur Leerraum oder Kommentar
            if (single && !n++) { // vor dem Ausfuehren pruefen, ob noch etwas folgt
                sqlite3_stmt *more = nullptr; const char *q = p; bool extra = false;
                while (*q && !extra) { extra = sqlite3_prepare_v2(m_c, q, -1, &more, &q) != SQLITE_OK || more; sqlite3_finalize(more); more = nullptr; }
                if (extra) { sqlite3_finalize(s); out = {}; out.error = "Only one statement per call is allowed."; return out; }
            }
            out = {};
            for (int i = 0; i < sqlite3_column_count(s); ++i) out.cols << QString::fromUtf8(sqlite3_column_name(s, i));
            int rc;
            while ((rc = sqlite3_step(s)) == SQLITE_ROW) {
                if (out.rows.size() >= limit) { out.truncated = true; break; }
                QList<QString> v;
                for (int i = 0; i < out.cols.size(); ++i) {
                    if (sqlite3_column_type(s, i) == SQLITE_NULL) { v << QString(); continue; }
                    auto *b = static_cast<const char *>(sqlite3_column_blob(s, i)); int len = sqlite3_column_bytes(s, i);
                    v << (len ? cell(b, len) : QStringLiteral(""));
                }
                out.rows << v;
            }
            if (rc != SQLITE_ROW && rc != SQLITE_DONE) out.error = QString::fromUtf8(sqlite3_errmsg(m_c));
            sqlite3_finalize(s);
            if (!out.error.isEmpty()) return out;
        }
        if (out.cols.isEmpty()) out.status = L("%1 rows changed").arg(sqlite3_total_changes(m_c) - before);
        return out;
    }
};

namespace My { // die wenigen benoetigten Teile der stabilen C-Schnittstelle von libmariadb.so.3
struct Field { char *name; }; // weitere Felder werden nicht gelesen
enum { ConnectTimeout = 0, Charset = 7, LocalInfile = 8, VerifyCert = 21, Enforce = 38 };
struct Api {
    void *(*init)(void *); int (*options)(void *, int, const void *); void *(*connect)(void *, const char *, const char *, const char *, const char *, unsigned, const char *, unsigned long);
    int (*query)(void *, const char *, unsigned long); void *(*use)(void *); void (*free)(void *); char **(*row)(void *); unsigned long *(*lengths)(void *); unsigned (*fields)(void *); Field *(*field)(void *);
    const char *(*error)(void *); unsigned (*errnum)(void *); void (*close)(void *); unsigned long (*id)(void *); unsigned long long (*affected)(void *); unsigned (*count)(void *);
    bool ok = false;
};
static const Api &api() {
    static const Api a = [] {
        Api x; static QLibrary l("mariadb", 3);
        auto r = [&](auto &f, const char *n) { f = reinterpret_cast<std::decay_t<decltype(f)>>(l.resolve(n)); return f != nullptr; };
        x.ok = l.load() && r(x.init, "mysql_init") && r(x.options, "mysql_options") && r(x.connect, "mysql_real_connect") && r(x.query, "mysql_real_query") && r(x.use, "mysql_use_result") && r(x.free, "mysql_free_result") && r(x.row, "mysql_fetch_row")
            && r(x.lengths, "mysql_fetch_lengths") && r(x.fields, "mysql_num_fields") && r(x.field, "mysql_fetch_field") && r(x.error, "mysql_error") && r(x.errnum, "mysql_errno") && r(x.close, "mysql_close") && r(x.id, "mysql_thread_id") && r(x.affected, "mysql_affected_rows") && r(x.count, "mysql_field_count");
        return x;
    }();
    return a;
}
static void *dial(const DbConfig &c, const QString &pw, QString *err, unsigned *num) {
    auto &a = api();
    const bool cloud = !Db::provider(c.host).isEmpty(), here = local(c.host);
    auto attempt = [&](bool tls, bool verify) -> void * {
        void *m = a.init(nullptr); unsigned t = cfgI("dbTimeout"), off = 0; char e = tls, v = verify;
        a.options(m, ConnectTimeout, &t); a.options(m, Charset, "utf8mb4"); a.options(m, LocalInfile, &off); // sonst koennte ein Server lokale Dateien anfordern
        a.options(m, Enforce, &e); a.options(m, VerifyCert, &v);
        QByteArray h = c.host.toUtf8(), u = c.user.toUtf8(), p = pw.toUtf8(), d = c.db.toUtf8(); bool sock = c.host.startsWith('/');
        if (a.connect(m, sock ? "localhost" : h.constData(), u, p, d.isEmpty() ? nullptr : d.constData(), c.port.toUInt(), sock ? h.constData() : nullptr, 0)) return m;
        *num = a.errnum(m); *err = QString::fromUtf8(a.error(m)); a.close(m);
        return nullptr;
    };
    if (c.ssl == "off" || (c.ssl == "auto" && here)) return attempt(false, false);
    if (c.ssl != "auto" || cloud) return attempt(true, c.ssl == "verify" || (c.ssl == "auto" && cloud));
    void *m = attempt(true, false);
    return m || *num != 2026 ? m : attempt(false, false); // 2026: Server kann kein TLS
}
}
class MyDriver : public DbDriver {
    void *m_c = nullptr; DbConfig m_cfg; QString m_pw; unsigned long m_id = 0; QMutex m_mtx; bool m_busy = false;
    void done() { QMutexLocker l(&m_mtx); m_busy = false; }
public:
    ~MyDriver() override { if (m_c) My::api().close(m_c); }
    void cancel() override { // MySQL bricht nur ueber eine zweite Verbindung ab
        QMutexLocker l(&m_mtx);
        if (!m_busy) return;
        (void)QtConcurrent::run([c = m_cfg, pw = m_pw, id = m_id] { QString e; unsigned n = 0; if (void *m = My::dial(c, pw, &e, &n)) { QByteArray q = "KILL QUERY " + QByteArray::number(qulonglong(id)); My::api().query(m, q, q.size()); My::api().close(m); } });
    }
    QString open(const DbConfig &c, const QString &pw, bool *need) override {
        if (!My::api().ok) return L("For MySQL and MariaDB, please install the package “mariadb-libs” (Arch) or “libmariadb3” (Debian, Ubuntu).");
        QString e; unsigned n = 0;
        m_c = My::dial(c, pw, &e, &n); m_cfg = c; m_pw = pw;
        if (!m_c) { *need = n == 1045 || n == 1698; return e; } // Zugriff verweigert
        m_id = My::api().id(m_c);
        return {};
    }
    DbResult run(const QString &sql, int limit, bool write, bool) override {
        auto &a = My::api(); DbResult out;
        auto fail = [&] { unsigned n = a.errnum(m_c); out.error = QString::fromUtf8(a.error(m_c)); out.lost = n == 2006 || n == 2013; };
        auto cmd = [&](const char *q) { return a.query(m_c, q, qstrlen(q)) == 0; };
        // MariaDB fuehrt DROP, ALTER usw. auch in einer Nur-Lese-Transaktion aus (stilles COMMIT davor), darum zusaetzlich nach dem Befehl entscheiden
        if (!write && !Db::onlyReads(sql)) { out.error = readOnlyText(); return out; }
        if (!write && !cmd("START TRANSACTION READ ONLY")) { fail(); return out; }
        { QMutexLocker l(&m_mtx); m_busy = true; }
        QByteArray u = sql.toUtf8(); // mehrere Befehle auf einmal laesst der Server so nicht zu
        if (a.query(m_c, u, u.size())) fail();
        else if (void *r = a.use(m_c)) {
            unsigned n = a.fields(r);
            while (auto *f = a.field(r)) out.cols << QString::fromUtf8(f->name);
            while (char **row = a.row(r)) {
                if (out.rows.size() >= limit) { out.truncated = true; if (!write) cancel(); break; }
                auto *len = a.lengths(r); QList<QString> v;
                for (unsigned i = 0; i < n; ++i) v << cell(row[i], row[i] ? len[i] : 0);
                out.rows << v;
            }
            if (!out.truncated && a.errnum(m_c)) fail();
            a.free(r); // liest den Rest weg
        } else if (a.count(m_c)) fail();
        else out.status = L("%1 rows changed").arg(a.affected(m_c));
        done();
        if (!write && !out.lost) cmd("ROLLBACK");
        return out;
    }
};
std::shared_ptr<DbDriver> DbDriver::make(const QString &k) { if (k == "sqlite") return std::make_shared<SqliteDriver>(); if (k == "mysql") return std::make_shared<MyDriver>(); return std::make_shared<PgDriver>(); }

namespace Db {
bool useKeyring = true;
QList<DbConfig> load() {
    QSettings s; QList<DbConfig> r; int n = s.beginReadArray("databases");
    for (int i = 0; i < n; ++i) { s.setArrayIndex(i); auto t = [&](const char *k) { return s.value(k).toString(); }; r << DbConfig{t("name"), t("kind"), t("host"), t("port"), t("db"), t("user"), t("ssl"), t("extra"), s.value("save").toBool(), s.value("agent").toBool(), s.value("agentWrite").toBool()}; }
    s.endArray();
    return r;
}
void save(const QList<DbConfig> &l) {
    QSettings s; s.remove("databases"); s.beginWriteArray("databases", l.size());
    for (int i = 0; i < l.size(); ++i) { s.setArrayIndex(i); auto &c = l[i]; for (auto &[k, v] : {std::pair<const char *, QVariant>{"name", c.name}, {"kind", c.kind}, {"host", c.host}, {"port", c.port}, {"db", c.db}, {"user", c.user}, {"ssl", c.ssl}, {"extra", c.extra}, {"save", c.save}, {"agent", c.agent}, {"agentWrite", c.agent && c.agentWrite}}) s.setValue(k, v); }
    s.endArray();
}
DbConfig find(const QString &loc) {
    if (loc.startsWith("sqlite:")) { DbConfig c; c.kind = "sqlite"; c.db = loc.mid(7); c.name = c.db.section('/', -1); return c; }
    for (auto &c : load()) if (c.name == loc.mid(3)) return c;
    return {};
}
QString provider(const QString &h) {
    static const std::pair<const char *, const char *> l[] = {{".neon.tech", "Neon"}, {".supabase.co", "Supabase"}, {".supabase.com", "Supabase"}, {".psdb.cloud", "PlanetScale"}, {".render.com", "Render"}, {".rlwy.net", "Railway"}, {".railway.app", "Railway"}, {".cockroachlabs.cloud", "CockroachDB"},
        {".tidbcloud.com", "TiDB Cloud"}, {".aivencloud.com", "Aiven"}, {".ondigitalocean.com", "DigitalOcean"}, {".rds.amazonaws.com", "Amazon RDS"}, {".database.azure.com", "Azure"}, {".tsdb.cloud.timescale.com", "Timescale"}, {".prisma.io", "Prisma"}, {".xata.sh", "Xata"}};
    for (auto &[s, n] : l) if (h.endsWith(QLatin1String(s), Qt::CaseInsensitive)) return n;
    return {};
}
QString parse(const QString &text, DbConfig *c, QString *pw) {
    static const QRegularExpression find(R"((postgres|postgresql|mysql|mariadb|sqlite|file):[^\s"'`]+)", QRegularExpression::CaseInsensitiveOption);
    // Das Passwort darf rohe Sonderzeichen enthalten; darum zaehlt das letzte @ vor dem Server
    static const QRegularExpression url(R"(^(?:(?<user>[^:@/]*)(?::(?<pw>.*))?@)?(?<host>\[[^\]]+\]|[^:/?#@]*)(?::(?<port>\d+))?(?:/(?<db>[^?#]*))?(?:\?(?<q>.*))?$)");
    auto m = find.match(text);
    if (!m.hasMatch()) return L("This is not a connection link. It should start with postgresql://, mysql:// or sqlite:");
    QString s = m.captured(0), scheme = m.captured(1).toLower(), rest = s.mid(scheme.size() + 1);
    *c = {}; pw->clear();
    if (scheme == "sqlite" || scheme == "file") { c->kind = "sqlite"; c->db = QUrl::fromPercentEncoding(rest.section('?', 0, 0).toUtf8()); if (c->db.startsWith("///")) c->db.remove(0, 2); if (!c->db.startsWith('/')) return L("Please use the full path of the SQLite file."); return {}; }
    if (rest.startsWith("//")) rest.remove(0, 2);
    auto u = url.match(rest);
    if (!u.hasMatch() || u.captured("host").isEmpty()) return L("The server is missing in this link.");
    auto dec = [&](const char *n) { return QUrl::fromPercentEncoding(u.captured(n).toUtf8()); };
    c->kind = scheme.startsWith("post") ? "postgres" : "mysql";
    c->user = dec("user"); *pw = dec("pw"); c->host = u.captured("host").remove('[').remove(']'); c->db = dec("db");
    c->port = u.captured("port").isEmpty() ? (c->kind == "mysql" ? "3306" : "5432") : u.captured("port");
    if (pw->startsWith('[') && pw->endsWith(']') && pw->contains("PASSWORD", Qt::CaseInsensitive)) pw->clear(); // Platzhalter von Supabase
    if (*pw == "********" || (!pw->isEmpty() && pw->count('*') == pw->size())) pw->clear();                       // verdeckt kopiert
    const QUrlQuery q(u.captured("q")); QUrlQuery keep; QString mode = (q.queryItemValue("sslmode") + q.queryItemValue("ssl-mode")).toLower();
    if (mode.startsWith("verify") || q.queryItemValue("sslaccept") == "strict") c->ssl = "verify"; else if (mode.startsWith("disable")) c->ssl = "off"; else if (mode.startsWith("require")) c->ssl = "require";
    for (auto x : {"channel_binding", "options", "sslrootcert", "sslcert", "sslkey"}) if (q.hasQueryItem(x)) keep.addQueryItem(x, q.queryItemValue(x, QUrl::FullyEncoded)); // pgbouncer=true usw. kennt libpq nicht
    c->extra = keep.toString(QUrl::FullyEncoded);
    QString p = provider(c->host);
    c->name = p.isEmpty() ? (c->db.isEmpty() ? c->host : c->db + "@" + c->host) : p + (c->db.isEmpty() ? "" : ": " + c->db);
    return {};
}
QString tablesSql(const DbConfig &c) {
    if (c.kind == "sqlite") return "SELECT '', name FROM sqlite_schema WHERE type IN ('table','view') AND name NOT LIKE 'sqlite\\_%' ESCAPE '\\' ORDER BY 2";
    if (c.kind == "mysql") return "SELECT table_schema, table_name FROM information_schema.tables WHERE table_schema NOT IN ('information_schema','mysql','performance_schema','sys')" + QString(c.db.isEmpty() ? "" : " AND table_schema = DATABASE()") + " ORDER BY 1, 2";
    return "SELECT n.nspname, c.relname FROM pg_catalog.pg_class c JOIN pg_catalog.pg_namespace n ON n.oid = c.relnamespace WHERE c.relkind IN ('r','p','v','m','f') AND n.nspname NOT IN ('pg_catalog','information_schema','crdb_internal') AND n.nspname !~ '^pg_' ORDER BY n.nspname <> 'public', 1, 2";
}
QString columnsSql(const DbConfig &c, const QString &schema, const QString &table, bool refs) {
    auto hex = [](const QString &s) { return QString::fromLatin1(s.toUtf8().toHex()); }; // Namen nie roh in SQL einsetzen
    if (c.kind == "sqlite") return "SELECT p.name, p.type, p.pk > 0 AS primary_key, p.dflt_value AS \"default\", p.\"notnull\" AS required" + QString(refs ? ", (SELECT group_concat(f.\"table\" || coalesce('.' || f.\"to\", ''), ', ') FROM pragma_foreign_key_list(CAST(x'" + hex(table) + "' AS TEXT)) f WHERE f.\"from\" = p.name) AS \"references\"" : "") + " FROM pragma_table_info(CAST(x'" + hex(table) + "' AS TEXT)) p ORDER BY p.cid";
    if (c.kind == "mysql") return "SELECT c.column_name AS name, c.column_type AS type, c.column_key = 'PRI' AS primary_key, IF(c.extra LIKE '%auto_increment%', 'auto_increment', c.column_default) AS `default`, c.is_nullable = 'NO' AS required" + QString(refs ? ", (SELECT GROUP_CONCAT(k.referenced_table_name, '.', k.referenced_column_name SEPARATOR ', ') FROM information_schema.key_column_usage k WHERE k.table_schema = c.table_schema AND k.table_name = c.table_name AND k.column_name = c.column_name AND k.referenced_table_name IS NOT NULL) AS `references`" : "") + " FROM information_schema.columns c WHERE c.table_schema = CONVERT(0x" + hex(schema) + " USING utf8mb4) AND c.table_name = CONVERT(0x" + hex(table) + " USING utf8mb4) ORDER BY c.ordinal_position";
    return "SELECT a.attname AS name, format_type(a.atttypid, a.atttypmod) AS type, (i.indrelid IS NOT NULL)::int AS primary_key, CASE WHEN a.attidentity <> '' THEN 'identity' ELSE pg_get_expr(d.adbin, d.adrelid) END AS \"default\", a.attnotnull::int AS required" + QString(refs ? ", (SELECT string_agg(k.confrelid::regclass::text || '.' || o.attname, ', ') FROM pg_constraint k CROSS JOIN LATERAL unnest(k.conkey, k.confkey) u(own, other) JOIN pg_attribute o ON o.attrelid = k.confrelid AND o.attnum = u.other WHERE k.contype = 'f' AND k.conrelid = t.oid AND u.own = a.attnum) AS \"references\"" : "") + " FROM pg_attribute a JOIN pg_class t ON t.oid = a.attrelid JOIN pg_namespace n ON n.oid = t.relnamespace "
           "LEFT JOIN pg_index i ON i.indrelid = t.oid AND i.indisprimary AND a.attnum = ANY(i.indkey) LEFT JOIN pg_attrdef d ON d.adrelid = t.oid AND d.adnum = a.attnum "
           "WHERE n.nspname = convert_from(decode('" + hex(schema) + "', 'hex'), 'UTF8') AND t.relname = convert_from(decode('" + hex(table) + "', 'hex'), 'UTF8') AND a.attnum > 0 AND NOT a.attisdropped ORDER BY a.attnum";
}
QString quote(const DbConfig &c, QString s) { QChar q = c.kind == "mysql" ? '`' : '"'; return q + s.replace(q, QString(2, q)) + q; }
bool isSqlite(const QString &p) { QFile f(p); return QFileInfo(p).isFile() && f.open(QIODevice::ReadOnly) && f.read(16) == QByteArray("SQLite format 3\0", 16); }
bool onlyReads(const QString &sql) { static const QRegularExpression r("^" + gap + R"((?:select|with|show|explain|describe|desc|values|table)\b)", QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption); return r.match(sql).hasMatch(); }
Change change(const QString &sql) {
    Change c;
    static const QRegularExpression first("^" + gap + R"((insert|update|delete|replace|merge|create|alter|drop|truncate|with)\b)", QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    auto m = first.match(sql); if (!m.hasMatch()) return c;
    c.allowed = true; c.verb = m.captured(1).toUpper();
    // Texte, Namen und Kommentare ausblenden, Laenge bleibt gleich. Klammerinhalt ebenso, damit nur die oberste Ebene zaehlt
    QString flat = sql, top; int depth = 0; const bool odd = sql.contains('\\') || sql.contains('$') || sql.contains('#') || sql.contains("/*") || sql.contains("--");
    for (int i = 0; i < flat.size(); ++i) {
        const QChar q = flat[i]; int e = -1;
        if (q == '\'' || q == '"' || q == '`') { e = i + 1; while (e < flat.size() && (flat[e] != q || (e + 1 < flat.size() && flat[e + 1] == q))) e += flat[e] == q ? 2 : 1; }
        else if (q == '-' && flat.mid(i, 2) == "--") { e = flat.indexOf('\n', i); if (e < 0) e = flat.size() - 1; }
        else if (q == '/' && flat.mid(i, 2) == "/*") { e = flat.indexOf("*/", i + 2); e = e < 0 ? flat.size() - 1 : e + 1; }
        if (e < 0) continue;
        e = qMin(e, int(flat.size()) - 1); for (int k = i; k <= e; ++k) flat[k] = q == '-' || q == '/' ? ' ' : '_'; i = e;
    }
    top = flat; for (int i = 0; i < top.size(); ++i) { if (top[i] == ')') depth = qMax(0, depth - 1); const QChar o = top[i]; if (depth) top[i] = ' '; if (o == '(') ++depth; }
    auto word = [](const QString &s, const char *w) { return QRegularExpression(QString("\\b(?:%1)\\b").arg(w), QRegularExpression::CaseInsensitiveOption).match(s).capturedStart(); };
    const int where = word(top, "where");
    c.all = (c.verb == "UPDATE" || c.verb == "DELETE") && where < 0;
    c.risky = odd || c.all || c.verb == "WITH" || word(flat, "delete|drop|truncate|alter|replace") >= 0;
    // Nur bei ganz einfachen Befehlen zaehlen: eine falsche Zahl waere schlimmer als keine
    if (odd || flat.contains(';') || word(top, "returning|limit|order|using|join|with") >= 0) return c;
    const QString cond = where < 0 ? QString() : " " + sql.mid(where);
    static const QRegularExpression name(R"(^\S+(?:\s*\.\s*\S+)?$)");
    if (c.verb == "DELETE") { int f = word(top, "from"); if (f >= 0) { QString t = sql.mid(f + 4, (where < 0 ? sql.size() : where) - f - 4).trimmed(); if (name.match(flat.mid(f + 4, (where < 0 ? sql.size() : where) - f - 4).trimmed()).hasMatch()) c.count = "SELECT count(*) FROM " + t + cond; } }
    if (c.verb == "UPDATE" && word(top, "from") < 0) { int s = word(top, "set"), u = word(top, "update"); if (s > 0) { QString t = sql.mid(u + 6, s - u - 6).trimmed(); if (name.match(flat.mid(u + 6, s - u - 6).trimmed()).hasMatch()) c.count = "SELECT count(*) FROM " + t + cond; } }
    return c;
}
static QMutex mtx; static QHash<QString, QString> session;
static const SecretSchema *schema() { static const SecretSchema s = {"dev.whirlybyte.snuffle", SECRET_SCHEMA_NONE, {{"database", SECRET_SCHEMA_ATTRIBUTE_STRING}}, 0, 0, 0, 0, 0, 0, 0, 0}; return &s; }
QString password(const DbConfig &c) {
    { QMutexLocker l(&mtx); if (auto i = session.constFind(c.id()); i != session.cend()) return *i; }
    if (!c.save || !useKeyring) return {};
    char *p = secret_password_lookup_sync(schema(), nullptr, nullptr, "database", c.id().toUtf8().constData(), nullptr);
    QString r = QString::fromUtf8(p); if (p) secret_password_free(p);
    return r;
}
QString remember(const DbConfig &c, const QString &pw) {
    { QMutexLocker l(&mtx); session[c.id()] = pw; }
    if (!c.save || !useKeyring) return {};
    GError *e = nullptr;
    secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, ("Snuffle: " + c.name).toUtf8().constData(), pw.toUtf8().constData(), nullptr, &e, "database", c.id().toUtf8().constData(), nullptr);
    QString r = e ? L("The password could not be saved: %1").arg(QString::fromUtf8(e->message)) : QString();
    if (e) g_error_free(e);
    return r;
}
void forget(const DbConfig &c) { { QMutexLocker l(&mtx); session.remove(c.id()); } if (c.save && useKeyring) secret_password_clear_sync(schema(), nullptr, nullptr, "database", c.id().toUtf8().constData(), nullptr); }
}
