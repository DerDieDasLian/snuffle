#pragma once
#include <QString>
// Snuffle als Standard einrichten. Alles steht im eigenen Benutzerordner und laesst sich wieder ausschalten. Rueckgabe: Fehlertext oder leer.
namespace Defaults {
bool folders(); QString setFolders(bool on);     // Ordner aus anderen Programmen oeffnen
bool reveal(); QString setReveal(bool on);       // "Im Ordner zeigen", z.B. im Browser
bool chooser(); QString setChooser(bool on);     // Dateiauswahl anderer Programme
void restartPortal();
QString portalConfig(const QString &old, bool on, const QString &before, QString *replaced); // nur Text, fuer Tests
}
