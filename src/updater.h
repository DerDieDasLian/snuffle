#pragma once
#include <QObject>
#include <QPointer>
#include <QUrl>
class QNetworkAccessManager; class QNetworkReply;
// Sucht neue Versionen in den GitHub-Releases und ersetzt die eigene Programmdatei.
// Eingespielt wird nur, was zur SHA-256-Summe des Releases passt und sich auch wirklich starten laesst.
class Updater : public QObject {
    Q_OBJECT
public:
    enum State { Idle, Checking, UpToDate, Available, Downloading, Ready, Failed };
    static Updater *self();
    explicit Updater(QObject *p = nullptr);
    void autoCheck();        // hoechstens einmal am Tag, je nach Einstellung
    void check(bool manual);
    void install();
    State state() const { return m_state; }
    QString version() const { return m_version; }
    QString notes() const { return m_notes; }
    QString error() const { return m_error; }
    int percent() const { return m_percent; }
    bool configured() const { return !m_api.isEmpty(); }
    bool selfManaged() const; // false: von einer Paketverwaltung installiert
    // Nur fuer Tests: lokaler Server und Wegwerf-Ziel
    void setTestTarget(const QUrl &api, const QString &target) { m_api = api; m_target = target; m_test = true; }
    static QString assetName();
signals:
    void changed();
private:
    void set(State s, const QString &err = {});
    void finish(const QByteArray &data);
    QNetworkReply *get(const QUrl &u);
    QNetworkAccessManager *m_net = nullptr; QPointer<QNetworkReply> m_reply;
    QUrl m_api, m_file; QString m_target, m_version, m_notes, m_error; QByteArray m_sha; State m_state = Idle; int m_percent = 0; bool m_test = false;
};
