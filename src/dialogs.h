#pragma once
#include <QWidget>
class QApplication; class Lights;
// Einheitliches Aussehen fuer alle Dialoge und Menues. Ohne Fensterrahmen bekommt jeder Dialog eine eigene Titelleiste mit Schliessen-Knopf.
void dressDialogs(QApplication &app);
bool isTiling();
bool framelessWanted();     // Einstellung "Fensterknoepfe"
bool lightsRight();         // schlichte Knoepfe rechts statt Mac-Ampel links
class TitleBar : public QWidget {
    Q_OBJECT
public:
    explicit TitleBar(const QString &title, QWidget *p);
    static constexpr int H = 42;
protected:
    void mousePressEvent(QMouseEvent *e) override; void paintEvent(QPaintEvent *) override; void resizeEvent(QResizeEvent *) override;
private:
    Lights *m_l;
};
