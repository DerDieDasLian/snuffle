#pragma once
#include "db.h"
#include <QString>
#include <functional>
class QObject;
// S3-Speicher (Hetzner, AWS, Cloudflare R2 …) als Ordner. Das Einhaengen macht rclone; wie bei gvfs bleibt der Ordner bis zum Trennen oder Abmelden da.
namespace S3 {
struct Config {
    QString name, provider = "hetzner", endpoint, region, key, bucket; bool save = true; // bucket leer: alle Buckets des Kontos
    QString uri() const; static Config from(const QString &uri); // ohne den geheimen Schluessel
    QString mountPoint() const;
    DbConfig secret() const;                                     // unter diesem Eintrag liegt der geheime Schluessel im Schluesselbund
};
QString cleanName(QString n);   // als Ordnername brauchbar
QString program();              // Pfad zu rclone, sonst leer
QString installHint();          // Befehl zum Nachinstallieren
bool mounted(const QString &mountPoint);
enum Trouble { None, Secret, Other }; // Secret: den geheimen Schluessel (neu) eingeben
void connect(QObject *ctx, const Config &c, const QString &secret, std::function<void(Trouble, QString error)> done);
void disconnect(QObject *ctx, const Config &c, std::function<void(QString error)> done);
QString explain(const QString &log, const Config &c); // Meldung von rclone in verstaendlich
}
