#pragma once
#include <QDialog>
#include <QWidget>
class QApplication; class Lights; class QHBoxLayout; class QPushButton; class QVBoxLayout;
// Einheitliches Aussehen fuer alle Dialoge und Menues. Ohne Fensterrahmen bekommt jeder Dialog eine eigene Titelleiste mit Schliessen-Knopf.
void dressDialogs(QApplication &app);
// Meldung oder Rueckfrage. Ersetzt QMessageBox, das Text abschneidet und Standardsymbole auf die Knoepfe malt.
class Alert : public QDialog {
    Q_OBJECT
public:
    enum Kind { Question, Warning, Info };
    Alert(Kind k, const QString &title, const QString &text, QWidget *p);
    void add(const QString &button, bool standard = false); // von links nach rechts, der wichtigste zuletzt
    void add(QWidget *w);                                   // zwischen Text und Knoepfen
    int run();                                              // Nummer des Knopfs, -1 bei Esc
    const QList<QPushButton *> &buttons() const { return m_buttons; }
protected:
    void mousePressEvent(QMouseEvent *e) override;
private:
    QList<QPushButton *> m_buttons; QVBoxLayout *m_col; QHBoxLayout *m_row; int m_hit = -1;
};
// Rueckfrage mit Ueberschrift, Text und einem Knopf, der sagt, was passiert. Abbrechen ist vorausgewaehlt, ausser bei sure.
bool ask(QWidget *p, const QString &title, const QString &text, const QString &yes, bool danger = false, bool sure = false);
void tell(QWidget *p, const QString &title, const QString &text, bool warn = false);
int askpass(const QString &question); // git und ssh rufen Snuffle mit der Frage als Argument auf und lesen die Antwort von der Standardausgabe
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
