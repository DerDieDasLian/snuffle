#pragma once
#include <QColor>
#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QPointF>
#include <QString>
class QPainter;
// Eine Markierung auf einem Bild oder einer PDF-Seite. Punkte sind Anteile von Breite und Hoehe (0 bis 1), die Strichbreite ein Anteil der Breite.
struct Mark {
    enum Kind { Pen, Marker, Arrow, Rect, Ellipse, Text, Highlight } kind = Pen; // Highlight: Zeilen im PDF, Punkte paarweise oben links und unten rechts
    int page = 0; QList<QPointF> pts; QColor color; double width = 0.004; QString text;
    void paint(QPainter &p, const QRectF &on) const;
    QJsonObject json() const; static Mark from(const QJsonObject &o);
};
struct Edit { // ein Bearbeitungsschritt am Bild; alle Schritte zusammen lassen sich auf das volle Bild anwenden
    enum Kind { Draw, Rotate, Flip, Crop, Resize } kind = Draw; Mark mark; int n = 0; QRectF crop; QSize size;
    void apply(QImage &i) const;
};
// PDF-Werkzeug auf Basis von poppler-glib. Laeuft in einem eigenen Prozess ("snuffle --pdf-tool"), damit kaputte Dateien nur diesen treffen.
QJsonObject pdfTool(const QJsonObject &in);
int pdfToolMain();                                   // Auftrag auf der Standardeingabe, Antwort auf der Ausgabe
QJsonObject runPdfTool(const QJsonObject &in);       // startet den Prozess und wartet; nicht im GUI-Thread aufrufen
// Schreibt erst daneben und ersetzt dann; das Original landet im Papierkorb. Rechte und Tags bleiben erhalten.
QString replaceFile(const QString &fresh, const QString &target);
