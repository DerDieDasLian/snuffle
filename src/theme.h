#pragma once
#include <QColor>
#include <QIcon>
#include <QPainterPath>
#include <QString>
#include <QtMath>
class QApplication;
struct Theme {
    bool dark;
    QColor bg, alt, side, bar, text, dim, line, accent, inactive, field, tint;
    bool flat = false;      // eigener Stil statt Finder
    QColor folder{}; QColor sel{}, selText{};    // Auswahl in der aktiven Liste
    bool m3 = false;        // Stil "Expressive": Tonflaechen aus einer Farbe, Formen statt Linien
    QColor onAcc = Qt::white; // Schrift auf der Akzentfarbe
    double r(double mac) const { return flat ? qMin(mac, 3.0) : m3 ? mac * 2 : mac; } // Eckenradius
    static QPainterPath cookie(const QRectF &r, int lobes, double depth); // Kreis mit Wellenrand
    static const Theme &get();
    // applyLate: Stylesheet erst, wenn das Fenster gebaut ist, sonst rechnet Qt es beim Einhaengen jedes Teils neu
    static void apply(QApplication &app, bool now = true); static void applyLate(QApplication &app); static void fixFonts();
    static QColor readable(QColor c, bool onDark);
    static QIcon icon(const QString &name, QColor c = {});
    static QPixmap pixmap(const QString &name, int size, qreal dpr, QColor c = {}); // Linien-Icons
    static QPixmap file(const QString &kind, int size, qreal dpr, const QString &label = {});
};
