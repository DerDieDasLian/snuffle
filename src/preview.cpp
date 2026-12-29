#include "i18n.h"
#include "preview.h"
#include "fileops.h"
#include "settings.h"
#include "theme.h"
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QImageReader>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProcess>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QtConcurrent>
#include <sys/stat.h>
Preview::Preview(QWidget *p) : QWidget(p), m_cancel(std::make_shared<std::atomic<bool>>()) {
    setObjectName("previewpane");
    setAttribute(Qt::WA_StyledBackground);
    m_stack = new QStackedWidget;
    m_image = new QLabel; m_image->setAlignment(Qt::AlignCenter); m_image->setObjectName("dim"); m_image->setMinimumSize(1, 1);
    m_text = new QPlainTextEdit; m_text->setReadOnly(true); m_text->setFrameShape(QFrame::NoFrame);
    m_text->setLineWrapMode(QPlainTextEdit::NoWrap); m_text->setFocusPolicy(Qt::ClickFocus);
    applyPrefs();
    m_stack->addWidget(m_image); m_stack->addWidget(m_text);
    m_name = new QLabel; m_name->setObjectName("previewname"); m_name->setWordWrap(true); m_name->setTextFormat(Qt::PlainText);
    m_info = new QLabel; m_info->setObjectName("dim"); m_info->setWordWrap(true); m_info->setTextFormat(Qt::PlainText);
    m_info->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(14, 14, 14, 14); l->setSpacing(6);
    l->addWidget(m_stack, 1); l->addWidget(m_name); l->addWidget(m_info);
    setMinimumWidth(180); applyPrefs();
}
void Preview::applyPrefs() {
    QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont); f.setPointSizeF(cfgD("prevFont")); m_text->setFont(f);
    m_text->setLineWrapMode(cfgB("prevWrap") ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    if (layout()) { const bool m = Theme::get().m3; layout()->setContentsMargins(m ? 18 : 14, m ? 18 : 14, m ? 26 : 14, m ? 26 : 14); }
    m_cur = {};
    if (m_name) { m_name->setVisible(cfgB("prevInfo")); m_info->setVisible(cfgB("prevInfo")); }
}
QString Preview::text() const { return m_text->toPlainText(); }
static QImage thumbnailer(const QString &prog, const QStringList &args, const Cancel &c) {
    QProcess p;
    p.start(prog, args, QIODevice::ReadOnly);
    for (int i = 0; i < 100 && !p.waitForFinished(100); ++i) if (*c || p.state() == QProcess::NotRunning) break;
    if (p.state() != QProcess::NotRunning) { p.kill(); p.waitForFinished(500); return {}; }
    return QImage::fromData(p.readAllStandardOutput());
}
Preview::Result Preview::make(const Entry &e, const Cancel &c, bool wanted) {
    Result r;
    QString p = e.path(), k = iconOf(e);
    bool remote = isRemotePath(p);
    if (e.isDir) {
        if (!remote) r.extra = QString(L("%1 items")).arg(QDir(p).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size());
        return r;
    }
    if (!S_ISREG(e.mode) || *c) return r;
    if (!wanted && isS3Path(p) && !cfgB("prevS3")) { r.extra = L("Press Space to load it"); return r; }
    if (remote && e.size > cfgI("prevRemoteMb") * 1000000LL) { r.extra = L("Previews of large files on servers are off"); return r; }
    if (k == "image") {
        QImageReader rd(p);
        rd.setAutoTransform(true);
        rd.setDecideFormatFromContent(true);
        QSize s = rd.size();
        if (s.isValid()) { r.extra = QString(L("%1 × %2 pixels")).arg(s.width()).arg(s.height()); int m = cfgI("prevPixels"); if (s.width() > m || s.height() > m) rd.setScaledSize(s.scaled(m, m, Qt::KeepAspectRatio)); }
        r.img = rd.read();
        if (!r.img.isNull()) return r;
    }
    if (k == "pdf") { if (!cfgB("prevPdf")) return r; r.img = thumbnailer("pdftoppm", {"-png", "-singlefile", "-f", "1", "-scale-to", "1100", p}, c); return r; }
    if (k == "video") { if (!cfgB("prevVideo")) return r; r.img = thumbnailer("ffmpegthumbnailer", {"-i", p, "-o", "-", "-c", "png", "-s", "800"}, c); return r; }
    if (isArchive(e.name)) {
        QString err;
        auto items = listArchive(p, 500, &err);
        for (auto &i : items) r.text += i.name + (i.dir ? "" : "   " + humanSize(i.size)) + '\n';
        r.extra = !err.isEmpty() ? err : items.size() == 500 ? L("The first 500 entries") : QString(L("%1 entries in the archive")).arg(items.size());
        return r;
    }
    if (k == "music") {
        if (!cfgB("prevAudio")) return r;
        QProcess q; // Titel, Dauer und Cover aus der Datei
        q.start("ffprobe", {"-v", "error", "-show_entries", "format=duration:format_tags=title,artist,album", "-of", "default=nw=1", p});
        if (q.waitForStarted(1000) && q.waitForFinished(4000)) {
            QMap<QString, QString> t;
            for (auto &l : QString::fromUtf8(q.readAllStandardOutput()).split('\n')) t[l.section('=', 0, 0).remove("TAG:").toLower()] = l.section('=', 1).trimmed();
            QStringList x; for (auto f : {"title", "artist", "album"}) if (!t[f].isEmpty()) x << t[f];
            int s = qRound(t["duration"].toDouble()); if (s > 0) x << QString(L("Length: %1:%2")).arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
            r.extra = x.join('\n');
        } else { q.kill(); q.waitForFinished(300); }
        if (!*c) r.img = thumbnailer("ffmpeg", {"-v", "error", "-nostdin", "-i", p, "-map", "0:v:0", "-frames:v", "1", "-c:v", "png", "-f", "image2pipe", "-"}, c);
        return r;
    }
    QFile f(p);
    if (!f.open(QIODevice::ReadOnly)) { r.extra = L("No read access"); return r; }
    QByteArray d = f.read(cfgI("prevTextKb") * 1024);
    if (!d.contains('\0')) r.text = QString::fromUtf8(d) + (e.size > d.size() ? "\n…" : "");
    return r;
}
void Preview::show(const Entry *e, int count, qint64 size) {
    if (e && count == 1 && *e == m_cur) return;
    *m_cancel = true;
    m_cancel = std::make_shared<std::atomic<bool>>();
    m_img = {}; m_text->clear(); m_stack->setCurrentIndex(0);
    if (!e || count != 1) {
        m_cur = {};
        m_image->setText(count > 1 ? QString(L("%1 items selected")).arg(count) : L("Nothing selected"));
        m_name->clear();
        m_info->setText(count > 1 ? humanSize(size) : QString());
        return;
    }
    m_cur = *e;
    m_name->setText(e->name);
    QString info = kindOf(*e) + (e->isDir ? "" : " · " + humanSize(e->size)) + "\n" + L("Changed: %1").arg(humanDate(e->mtime));
    if (e->isLink) info += "\n" + L("Link to: %1").arg(QFile::symLinkTarget(e->path()));
    if (!e->tags.isEmpty()) info += "\n" + L("Tags: %1").arg([&] { QStringList t; for (auto &x : e->tags) t << L(x); return t.join(", "); }());
    m_info->setText(info);
    place();
    auto c = m_cancel;
    QtConcurrent::run([en = *e, c] { return make(en, c, false); }).then(this, [this, c, info](Result r) {
        if (*c) return;
        m_img = r.img;
        if (!r.extra.isEmpty()) m_info->setText(info + '\n' + r.extra);
        if (!r.text.isEmpty()) { m_text->setPlainText(r.text); m_stack->setCurrentIndex(1); }
        place();
    });
}
void Preview::place() {
    if (m_cur.name.isEmpty()) return;
    qreal d = devicePixelRatioF();
    if (m_img.isNull()) { m_image->setPixmap(Theme::file(iconOf(m_cur), 128, d, m_cur.isDir ? QString() : extOf(m_cur.name))); return; }
    QSize s = m_img.size().scaled(m_stack->size() * d, Qt::KeepAspectRatio);
    if (s.width() > m_img.width()) s = m_img.size();
    QPixmap pm = QPixmap::fromImage(m_img.scaled(s, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    pm.setDevicePixelRatio(d);
    m_image->setPixmap(pm);
}
