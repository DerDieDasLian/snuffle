#include "i18n.h"
#include "sidebar.h"
#include "settings.h"
#include "tags.h"
#include "theme.h"
#include <QDir>
#include <QFileInfo>
#include <QMap>
#include <QPainter>
#include <QSettings>
#include <QStandardPaths>
using namespace Side;
QSize SideDelegate::sizeHint(const QStyleOptionViewItem &, const QModelIndex &i) const { int h = cfgI("sideSize") + (Theme::get().m3 ? 6 : 0); return {100, i.data(HeadRole).toBool() ? (i.row() ? h + 6 : h - 4) : h}; }
void SideDelegate::paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const {
    const Theme &t = Theme::get();
    QRect r = o.rect.adjusted(10, 0, -10, 0);
    const int ic = cfgI("sideIcon") + (t.m3 ? 1 : 0);
    QString text = i.data(Qt::DisplayRole).toString(), loc = i.data(Loc).toString();
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    if (i.data(HeadRole).toBool()) {
        QFont f = o.font; f.setPointSizeF(f.pointSizeF() * 0.86); f.setWeight(QFont::DemiBold);
        p->setFont(f); p->setPen(t.m3 ? t.tint : t.dim); p->drawText(r.adjusted(t.m3 ? 12 : 6, 0, 0, -5), Qt::AlignLeft | Qt::AlignBottom, text);
    } else {
        const bool now = here && here() == loc;
        if (now) { p->setPen(Qt::NoPen); p->setBrush(t.flat || t.m3 ? t.sel : t.inactive); const double q = t.m3 ? (r.height() - 2) / 2.0 : t.r(6); p->drawRoundedRect(t.m3 ? r.adjusted(0, 1, 0, -1) : r, q, q); }
        if (o.state & QStyle::State_HasFocus) { p->setPen(QPen(t.flat ? t.tint : t.accent, 1.5)); p->setBrush(Qt::NoBrush); p->drawRoundedRect(QRectF(r).adjusted(1, 1, -1, -1), t.r(6), t.r(6)); }
        if (loc.startsWith("tag:")) { p->setPen(Qt::NoPen); p->setBrush(Tags::color(loc.mid(4))); p->drawEllipse(QRectF(r.x() + (t.m3 ? 13 : 7) + (ic - 10) / 2.0, r.center().y() - 4.5, 10, 10)); }
        else p->drawPixmap(r.x() + (t.m3 ? 13 : 7), r.y() + (r.height() - ic) / 2, Theme::pixmap(i.data(IconRole).toString(), ic, p->device()->devicePixelRatioF(), loc.startsWith("add:") || (t.flat && !now) ? t.dim : !t.flat && QStringList{"drive", "server", "db", "git", "trash"}.contains(i.data(IconRole).toString()) ? (t.m3 && now ? t.selText : t.text) : t.m3 && now ? t.selText : t.tint));
        p->setPen(loc.startsWith("add:") ? t.dim : t.m3 && now ? t.selText : t.text);
        p->drawText(r.adjusted(ic + (t.m3 ? 23 : 14), 0, -6, 0), Qt::AlignVCenter | Qt::TextSingleLine, QFontMetrics(o.font).elidedText(text, Qt::ElideMiddle, r.width() - ic - (t.m3 ? 32 : 20)));
    }
    p->restore();
}
static QStringList defaults() {
    QStringList r{QDir::homePath()};
    for (auto l : {QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation, QStandardPaths::DownloadLocation, QStandardPaths::PicturesLocation, QStandardPaths::MusicLocation, QStandardPaths::MoviesLocation}) {
        QString p = QStandardPaths::writableLocation(l);
        if (!r.contains(p) && QFileInfo::exists(p)) r << p;
    }
    if (QString p = QDir::homePath() + "/Projects"; QFileInfo::exists(p)) r << p;
    return r;
}
namespace Side {
QStringList list(const char *k) { return QSettings().value(k).toStringList(); }
QStringList favorites() { QSettings s; return s.contains("favorites") ? s.value("favorites").toStringList() : defaults(); }
QString label(const QString &p) { QString own = QSettings().value("sideNames").toMap().value(p).toString(); return !own.isEmpty() ? own : p == QDir::homePath() ? L("Home") : p == "/" ? L("Computer") : p.section('/', -1); }
QString icon(const QString &p) {
    static const QMap<QString, QString> m{{QDir::homePath(), "home"}, {QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), "desktop"}, {QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation), "doc"},
        {QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), "download"}, {QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), "image"}, {QStandardPaths::writableLocation(QStandardPaths::MusicLocation), "music"}, {QStandardPaths::writableLocation(QStandardPaths::MoviesLocation), "video"}};
    return m.value(p, "folder");
}
QString trashDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash/files"; }
}
