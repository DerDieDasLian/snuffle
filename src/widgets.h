#pragma once
#include <QAbstractButton>
#include <QComboBox>
#include <QFontComboBox>
#include <QMouseEvent>
#include <QToolButton>
#include <QVariantAnimation>
#include <QWidget>
class Tool : public QToolButton { // Werkzeugknopf; im Stil "Expressive" wird der Kreis beim Druecken und Einschalten zur weichen Kachel
    Q_OBJECT
public:
    explicit Tool(QWidget *p = nullptr);
protected:
    void paintEvent(QPaintEvent *e) override; void enterEvent(QEnterEvent *e) override { QToolButton::enterEvent(e); update(); } void leaveEvent(QEvent *e) override { QToolButton::leaveEvent(e); update(); }
private:
    void morph(); double m_t = 0; QVariantAnimation m_an;
};
class Dropdown : public QComboBox { // Auswahl wie auf dem Mac: Text, daneben ein runder Knopf mit Doppelpfeil; in Einstellungskarten ohne Kasten
    Q_OBJECT
public:
    explicit Dropdown(QWidget *p = nullptr);
    static void dressPopup(QComboBox *b); // runde Liste mit Haken und farbiger Auswahl, auch fuer beschreibbare Felder
    QSize sizeHint() const override; QSize minimumSizeHint() const override { return {70, sizeHint().height()}; }
    void showPopup() override { m_open = true; update(); QComboBox::showPopup(); } void hidePopup() override { m_open = false; update(); QComboBox::hidePopup(); }
protected:
    void paintEvent(QPaintEvent *) override; void enterEvent(QEnterEvent *e) override { m_hover = true; update(); QComboBox::enterEvent(e); } void leaveEvent(QEvent *e) override { m_hover = false; update(); QComboBox::leaveEvent(e); }
    void focusInEvent(QFocusEvent *e) override { if (e->reason() != Qt::ActiveWindowFocusReason && e->reason() != Qt::PopupFocusReason) m_ring = e->reason() != Qt::MouseFocusReason; QComboBox::focusInEvent(e); }
private:
    bool inCard() const; bool m_hover = false, m_open = false, m_ring = false;
};
class FontDrop : public QFontComboBox { // Qt setzt hier spaeter wieder die eigene Zeichnung ein, deshalb kurz vor dem Oeffnen
public:
    using QFontComboBox::QFontComboBox; void showPopup() override { setProperty("dressed", {}); Dropdown::dressPopup(this); QFontComboBox::showPopup(); }
};
class Switch : public QAbstractButton { // Schalter wie in den macOS-Systemeinstellungen
    Q_OBJECT
public:
    explicit Switch(QWidget *p = nullptr);
    QSize sizeHint() const override { return {36, 22}; }
protected:
    void paintEvent(QPaintEvent *) override;
};
class Lights : public QWidget { // Schliessen, Minimieren, Vergroessern; rechts als schlichte Linien, sonst als Mac-Ampel
    Q_OBJECT
public:
    explicit Lights(bool canMinimize, bool right = false, QWidget *p = nullptr, bool closeOnly = false);
    QSize sizeHint() const override { return m_only ? QSize(m_right ? 28 : 20, m_right ? 28 : 20) : m_right ? QSize(m_min ? 84 : 56, 28) : QSize(58, 20); }
protected:
    void paintEvent(QPaintEvent *) override; void mouseMoveEvent(QMouseEvent *e) override; void mousePressEvent(QMouseEvent *e) override { e->accept(); } void mouseReleaseEvent(QMouseEvent *e) override;
    void enterEvent(QEnterEvent *) override { m_hover = true; update(); } void leaveEvent(QEvent *) override { m_hover = false; m_at = -1; update(); }
private:
    int hit(QPoint p) const; // 0 schliessen, 1 minimieren, 2 vergroessern
    bool m_min, m_right, m_only, m_hover = false; int m_at = -1;
};
