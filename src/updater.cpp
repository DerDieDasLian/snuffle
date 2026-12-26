#include "updater.h"
#include "branding.h"
#include "i18n.h"
#include "settings.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QSettings>
#include <QSysInfo>
#include <QRandomGenerator>
#include <QTimer>
#include <QVersionNumber>
#include <cstdio>
static constexpr qint64 kMax = 200'000'000;
Updater *Updater::self() { static Updater *u = new Updater; return u; }
Updater::Updater(QObject *p) : QObject(p), m_target(QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath()) {
    QUrl repo(Brand::repoUrl);
    if (repo.host() == "github.com") m_api = QUrl("https://api.github.com/repos" + repo.path() + "/releases/latest");
}
QString Updater::assetName() { return QString("%1-linux-%2").arg(QString(Brand::app).toLower(), QSysInfo::buildCpuArchitecture()); }
bool Updater::selfManaged() const { return !m_target.startsWith("/usr/") && !m_target.startsWith("/app/") && !m_target.startsWith("/nix/") && QFileInfo(QFileInfo(m_target).path()).isWritable(); }
void Updater::set(State s, const QString &e) { m_state = s; m_error = e; emit changed(); }
QNetworkReply *Updater::get(const QUrl &u) {
    if (!m_net) m_net = new QNetworkAccessManager(this);
    QNetworkRequest r(u);
    r.setHeader(QNetworkRequest::UserAgentHeader, QString(Brand::app).toLower() + "-updater");
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    r.setTransferTimeout(30000);
    return m_net->get(r);
}
void Updater::autoCheck() {
    if (!configured() || cfgS("updates") == "off") return;
    QSettings s;
    if (QDateTime::currentSecsSinceEpoch() - s.value("updateChecked").toLongLong() >= 24 * 3600) check(false);
}
void Updater::check(bool manual) {
    if (!configured() || m_state == Checking || m_state == Downloading || m_state == Ready) return;
    set(Checking);
    m_reply = get(m_api);
    connect(m_reply, &QNetworkReply::finished, this, [this, manual, r = m_reply] {
        r->deleteLater();
        if (manual && r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 404) { set(Failed, L("There is no published version yet.")); return; }
        if (r->error() != QNetworkReply::NoError) { if (manual) set(Failed, L("Could not check for updates: %1").arg(r->errorString())); else set(Idle); return; }
        QSettings().setValue("updateChecked", QDateTime::currentSecsSinceEpoch());
        auto o = QJsonDocument::fromJson(r->readAll()).object();
        QString tag = o["tag_name"].toString();
        if (tag.startsWith('v')) tag = tag.mid(1);
        if (QVersionNumber::fromString(tag) <= QVersionNumber::fromString(Brand::version)) { set(UpToDate); return; }
        m_version = tag; m_notes = o["body"].toString(); m_file.clear(); m_sha.clear();
        for (const auto &a : o["assets"].toArray()) {
            auto x = a.toObject();
            if (x["name"].toString() != assetName()) continue;
            m_file = QUrl(x["browser_download_url"].toString());
            QString d = x["digest"].toString();
            if (d.startsWith("sha256:")) m_sha = QByteArray::fromHex(d.mid(7).toLatin1());
        }
        set(Available);
        if (!manual && cfgS("updates") == "auto" && selfManaged() && !m_file.isEmpty()) install();
    });
}
void Updater::install() {
    if (m_state != Available && m_state != Failed) return;
    if (!selfManaged()) { set(Failed, L("Snuffle was installed by your package manager. Please update it there.")); return; }
    if (m_file.isEmpty() || m_sha.size() != 32) { set(Failed, L("This release has no verified file for your computer.")); return; }
    if (!m_test && m_file.scheme() != "https") { set(Failed, L("The download address is not secure.")); return; }
    m_percent = 0;
    set(Downloading);
    m_reply = get(m_file);
    connect(m_reply, &QNetworkReply::downloadProgress, this, [this, r = m_reply](qint64 a, qint64 t) {
        if (a > kMax || t > kMax) { r->abort(); return; }
        int p = t > 0 ? int(a * 100 / t) : 0;
        if (p != m_percent) { m_percent = p; emit changed(); }
    });
    connect(m_reply, &QNetworkReply::finished, this, [this, r = m_reply] {
        r->deleteLater();
        if (r->error() != QNetworkReply::NoError) { set(Failed, L("The download failed: %1").arg(r->errorString())); return; }
        finish(r->readAll());
    });
}
void Updater::finish(const QByteArray &data) {
    if (QCryptographicHash::hash(data, QCryptographicHash::Sha256) != m_sha) { set(Failed, L("The downloaded file does not match its checksum. Nothing was changed.")); return; }
    // Neben das Programm schreiben, damit das Ersetzen ein einziger, unteilbarer Schritt ist
    // QFile statt QTemporaryFile: letzteres haelt die Datei offen, und offene Dateien lassen sich nicht starten
    QString path = QFileInfo(m_target).path() + "/.update-" + QString::number(QRandomGenerator::system()->generate64(), 36);
    QFile f(path);
    bool ok = f.open(QIODevice::WriteOnly | QIODevice::NewOnly) && f.write(data) == data.size() && f.flush() && f.setPermissions(QFile::Permissions(0x7755));
    QString why = f.errorString();
    f.close();
    if (!ok || f.error() != QFile::NoError) { set(Failed, L("The update could not be saved: %1").arg(why)); QFile::remove(path); return; }
    // Probelauf: passt die neue Datei nicht zu diesem System, bleibt die alte
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);
    auto done = [this, p, path](bool good) {
        p->disconnect(this); p->deleteLater();
        if (!good) set(Failed, L("The new version does not start on this system. The current version stays installed."));
        else if (std::rename(QFile::encodeName(path).constData(), QFile::encodeName(m_target).constData()) != 0) set(Failed, L("The update could not be saved: %1").arg(qt_error_string()));
        else { set(Ready); return; }
        QFile::remove(path);
    };
    connect(p, &QProcess::finished, this, [this, p, done](int c, QProcess::ExitStatus s) { done(s == QProcess::NormalExit && c == 0 && QString::fromUtf8(p->readAll()).simplified().endsWith(' ' + m_version)); });
    connect(p, &QProcess::errorOccurred, this, [done](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) done(false); });
    QTimer::singleShot(8000, p, [p] { p->kill(); });
    p->start(path, {"--version"}, QIODevice::ReadOnly);
}
