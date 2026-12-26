#pragma once
#include <QColor>
#include <QStringList>
// Tags liegen als erweitertes Attribut "user.xdg.tags" an der Datei (kompatibel zu Dolphin).
namespace Tags {
struct Def { const char *name; const char *color; };
extern const Def defs[7];
QColor color(const QString &tag);
QString label(const QString &tag);                          // eigener Name oder uebersetzt; gespeichert bleibt der englische
QStringList read(const QByteArray &path);
QString write(const QString &path, const QStringList &tags); // Fehlertext oder leer
void remember(const QStringList &paths);                     // fuer die Tag-Ansicht merken
QStringList known();
}
