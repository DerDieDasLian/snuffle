#pragma once
#include <QStringList>
#include <QStyledItemDelegate>
#include <functional>
// Gemeinsam fuer Hauptfenster und Dateiauswahl: Aussehen der Seitenleiste und die Favoriten.
namespace Side {
enum { Loc = Qt::UserRole, IconRole, HeadRole };
QStringList list(const char *key);
QStringList favorites();
QString label(const QString &path);
QString icon(const QString &path);
QString trashDir();
}
struct SideDelegate : QStyledItemDelegate {
    std::function<QString()> here; // gerade offener Ort
    SideDelegate(QObject *p, std::function<QString()> h) : QStyledItemDelegate(p), here(std::move(h)) {}
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &i) const override;
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override;
};
