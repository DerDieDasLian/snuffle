#pragma once
#include <QHash>
#include <QObject>
#include <QStringList>
#include <atomic>
#include <functional>
#include <memory>
enum class Conflict { Replace, KeepBoth, Skip, Abort };
class Ops;
struct Job {
    QString title;
    std::atomic<bool> cancel{false};
    std::atomic<qint64> done{0}, total{0};
    std::atomic<int> percent{-1}; // statt done/total, wenn nur ein Anteil bekannt ist
    QStringList errors; // nur im Arbeits-Thread beschrieben, danach in der GUI gelesen
    int remembered = -1, rememberedGone = -1;
    bool sync = false;
    Ops *ops = nullptr;
    void fail(const QString &what, const QString &why) { errors << what + ": " + why; }
    Conflict ask(const QString &name, bool noTrash = false);
    QString password(const QString &archive);
};
using JobPtr = std::shared_ptr<Job>;
class Ops : public QObject {
    Q_OBJECT
public:
    static Ops *self();
    JobPtr start(const QString &title, std::function<void(Job &)> fn);
    void transfer(const QStringList &src, const QString &dest, bool move);
    void trash(const QStringList &p);
    void remove(const QStringList &p);
    void rename(const QString &path, const QString &name);
    void mkdir(const QString &path);
    void zip(const QStringList &p, const QString &destDir);
    void unzip(const QStringList &archives, const QString &destDir);
    QList<JobPtr> active() const { return m_jobs; }
    void cancelAndWait();
    // Rueckfragen, laufen im GUI-Thread
    std::function<Conflict(const QString &name, bool *forAll)> onConflict, onNoTrash; // onNoTrash: Ersetzen wuerde die alte Version endgueltig loeschen
    std::function<QString(const QString &archive)> onPassword;
signals:
    void started();
    void finished(JobPtr job);
    void created(const QString &path); // z.B. zum Auswaehlen in der Liste
private:
    QList<JobPtr> m_jobs;
    QHash<Job *, class QThread *> m_threads;
};
QString uniqueName(const QString &dir, const QString &name, bool isDir);
struct ArchiveItem { QString name; qint64 size; bool dir; };
QList<ArchiveItem> listArchive(const QString &path, int max, QString *err);
