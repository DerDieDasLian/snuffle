#pragma once
#include <QJsonObject>
#include <QObject>
#include <functional>
// Zugang fuer KI-Agenten (Model Context Protocol). "snuffle --mcp" spricht mit dem Agenten ueber die Standardein- und -ausgabe
// und reicht Aufrufe ueber einen lokalen Socket an das laufende Fenster weiter. Ohne Zustimmung in den Einstellungen gibt es keinen Socket.
int agentBridge();
class Agent : public QObject {
    Q_OBJECT
public:
    static Agent *self();
    void apply();                                               // Einstellung "agent" an oder aus
    std::function<QJsonObject()> view;                          // offene Ordner und Auswahl
    std::function<QString(const QString &path)> reveal;         // Fehlertext oder leer
    void call(const QString &tool, const QJsonObject &args, std::function<void(QString text, bool error)> done, QObject *caller = nullptr); // caller weg: offene Rueckfrage schliessen
    QStringList log;                                            // letzte Aktionen, fuer die Einstellungen
    static QJsonArray tools();
    static QString socketPath();
    QWidget *window = nullptr;                                  // Elternfenster fuer Rueckfragen
    static QString skillPath(); static bool skillCurrent(); static QString installSkill(); // Anleitung fuer Claude Code
signals:
    void used(); void databaseChanged(QString name);
private:
    using QObject::QObject;
    void ask(const struct DbConfig &c, const QString &sql, const QString &reason, bool all, int rows, std::function<void(bool yes, bool answered)> done, QObject *caller);
    class QLocalServer *m_srv = nullptr; bool m_asking = false;
};
