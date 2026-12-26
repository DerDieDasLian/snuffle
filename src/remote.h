#pragma once
#include <QList>
#include <QObject>
#include <QString>
#include <functional>
// SFTP, FTP und Laufwerke ueber GIO/gvfs. Eingehaengte Server erscheinen als normale Pfade.
struct Device { QString name, path; int id; bool mounted; };
struct AppChoice { QString name, id; };
class Remote : public QObject {
    Q_OBJECT
public:
    static Remote *self();
    void mount(const QString &uri, std::function<void(QString path, QString error)> done);
    void unmount(const QString &path, std::function<void(QString error)> done);
    QList<Device> devices();
    void mountDevice(int id, std::function<void(QString path, QString error)> done);
    static QString stripPassword(const QString &uri);
    static QList<AppChoice> appsFor(const QString &path);
    static bool openWith(const QString &appId, const QStringList &paths);
    std::function<bool(const QString &msg, bool needUser, QString *user, QString *pw)> onPassword;
    std::function<int(const QString &msg, const QStringList &choices)> onQuestion;
signals:
    void devicesChanged();
private:
    Remote();
};
