#pragma once
#include "db.h"
class QDialog; class QFormLayout; class QWidget;
bool runForm(QDialog &d, QFormLayout *f); // Abbrechen und Verbinden darunter setzen und anzeigen
// Datenbank eintragen oder aendern. Liefert den Namen des gespeicherten Eintrags, leer bei Abbruch. dir: Startordner der Dateiauswahl
QString editDatabase(QWidget *window, const DbConfig &old, const QString &dir, QString *password);
