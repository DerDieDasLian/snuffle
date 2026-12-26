// Auftraege im Hintergrund samt Rueckfragen. Was sie mit Dateien tun, steht in fileops.cpp.
#include "fileops.h"
#include <QCoreApplication>
#include <QThread>
Conflict Job::ask(const QString &name, bool noTrash) {
    int &mem = noTrash ? rememberedGone : remembered;
    if (mem >= 0) return Conflict(mem);
    Conflict r = Conflict::Abort;
    bool all = false;
    QMetaObject::invokeMethod(ops, [&] { if (auto &f = noTrash ? ops->onNoTrash : ops->onConflict) r = f(name, &all); }, Qt::BlockingQueuedConnection);
    if (r == Conflict::Abort) cancel = true;
    else if (all) mem = int(r);
    return r;
}
QString Job::password(const QString &a) {
    QString r;
    QMetaObject::invokeMethod(ops, [&] { if (ops->onPassword) r = ops->onPassword(a); }, Qt::BlockingQueuedConnection);
    return r;
}
Ops *Ops::self() { static Ops *o = new Ops; return o; }
JobPtr Ops::start(const QString &title, std::function<void(Job &)> fn) {
    auto j = std::make_shared<Job>();
    j->title = title; j->ops = this;
    auto *t = QThread::create([j, fn] { fn(*j); });
    m_jobs << j;
    m_threads.insert(j.get(), t);
    connect(t, &QThread::finished, this, [this, j, t] {
        m_jobs.removeOne(j); m_threads.remove(j.get());
        t->deleteLater();
        emit finished(j);
    });
    t->start(QThread::LowPriority);
    emit started();
    return j;
}
void Ops::cancelAndWait() {
    onConflict = onNoTrash = nullptr; onPassword = nullptr;
    for (auto &j : m_jobs) j->cancel = true;
    while (!m_jobs.isEmpty()) QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 100);
}
