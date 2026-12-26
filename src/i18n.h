#pragma once
#include <QLocale>
#include <QString>
// Texte stehen auf Englisch im Code. L() liefert die Uebersetzung aus data/i18n/<sprache>.json oder den englischen Text.
// Die Sprache steht nach initLanguage() fest; danach darf L() aus jedem Thread aufgerufen werden.
void initLanguage();
QString L(const char *english);
inline QString L(const QString &english) { return L(english.toUtf8().constData()); }
const QLocale &uiLocale();
QString uiLanguage();
