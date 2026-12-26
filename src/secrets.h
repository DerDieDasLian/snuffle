#pragma once
#include <QString>
// Passwoerter im Schluesselbund des Systems: libsecret unter Linux, Keychain auf dem Mac.
namespace Secrets {
QString get(const QString &id);
QString set(const QString &id, const QString &label, const QString &secret); // Fehlertext oder leer
void remove(const QString &id);
}
