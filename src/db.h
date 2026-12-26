#pragma once
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <memory>
// Datenbanken: PostgreSQL (libpq), SQLite und MySQL/MariaDB (libmariadb, erst bei Bedarf geladen).
struct DbConfig {
    QString name, kind = "postgres", host, port, db, user, ssl = "auto", extra = {}; // kind: postgres | mysql | sqlite (db = Dateipfad)
    bool save = false, agent = false, agentWrite = false;                      // Passwort im Schluesselbund; KI-Agenten duerfen lesen, auch aendern
    QString id() const { return kind + "://" + user + '@' + host + ':' + port + '/' + db; }
};
struct DbResult { QStringList cols; QList<QList<QString>> rows; QString error, status; bool truncated = false, lost = false; double ms = 0; };
Q_DECLARE_METATYPE(DbResult)
class DbDriver {
public:
    virtual ~DbDriver() = default;
    virtual QString open(const DbConfig &c, const QString &password, bool *needsPassword) = 0; // Fehlertext oder leer
    // write = false: in einer Nur-Lese-Transaktion. single: genau ein Befehl, der nur liest (fuer Agenten)
    virtual DbResult run(const QString &sql, int limit, bool write, bool single = false) = 0;
    virtual void cancel() = 0; // aus jedem Thread
    virtual QString setWritable(bool) { return {}; }
    static std::shared_ptr<DbDriver> make(const QString &kind);
};
namespace Db {
QList<DbConfig> load();
void save(const QList<DbConfig> &l);
DbConfig find(const QString &loc);                    // "db:Name" oder "sqlite:/pfad"
QString parse(const QString &text, DbConfig *c, QString *password); // Verbindungs-Link, auch als "psql '…'" oder DATABASE_URL="…"
QString provider(const QString &host);                // "Neon", "Supabase", … oder leer
QString tablesSql(const DbConfig &c);
QString columnsSql(const DbConfig &c, const QString &schema, const QString &table, bool refs = false); // name, type, key, default, required, mit refs auch die Fremdschluessel
QString quote(const DbConfig &c, QString identifier);
bool isSqlite(const QString &path);
bool onlyReads(const QString &sql);                   // beginnt mit SELECT, WITH, SHOW …
struct Change { bool allowed = false, risky = true, all = false; QString verb, count; }; // risky: loescht oder baut um; all: trifft jede Zeile; count: zaehlt die betroffenen Zeilen
Change change(const QString &sql);                    // Was ein Aenderungsbefehl eines Agenten tut
QString password(const DbConfig &c);                  // Sitzung, sonst Schluesselbund
QString remember(const DbConfig &c, const QString &password); // Fehlertext oder leer
void forget(const DbConfig &c);
extern bool useKeyring;
}
