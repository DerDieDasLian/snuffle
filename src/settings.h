#pragma once
#include <QHash>
#include <QObject>
#include <QReadWriteLock>
#include <QVariant>
// Alle Einstellungen stehen als Tabelle in settings.cpp; Fenster, Standardwerte und Speichern ergeben sich daraus.
struct Pref {
    enum Type { Bool, Int, Real, Choice, Text, Folder, Color, Font };
    QString key, page, section, label; Type type; QVariant def;
    double min = 0, max = 0; QString suffix = {}; QList<std::pair<QString, QString>> choices = {}; QString hint = {};
};
class Settings : public QObject {
    Q_OBJECT
public:
    static Settings *self();
    static const QList<Pref> &prefs();
    QVariant value(const QString &key) const; // aus jedem Thread erlaubt
    void set(const QString &key, const QVariant &v);
    void resetPage(const QString &page);
    QByteArray exportAll() const; QString importAll(const QByteArray &json); // Fehlertext oder leer
signals:
    void changed(QString key);
private:
    Settings();
    QHash<QString, QVariant> m_v; mutable QReadWriteLock m_l;
};
inline bool cfgB(const char *k) { return Settings::self()->value(QLatin1String(k)).toBool(); }
inline int cfgI(const char *k) { return Settings::self()->value(QLatin1String(k)).toInt(); }
inline double cfgD(const char *k) { return Settings::self()->value(QLatin1String(k)).toDouble(); }
inline QString cfgS(const char *k) { return Settings::self()->value(QLatin1String(k)).toString(); }
