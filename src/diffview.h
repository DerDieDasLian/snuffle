#pragma once
#include "git.h"
#include <QPlainTextEdit>
#include <QTextBlock>
#include <QWidget>
class QLabel; class ShortLabel; class QListWidget; class QPushButton; class QToolButton;
struct DiffWant { enum Kind { Work, Commit, Stash, Conflict } kind = Work; QString root; QStringList paths; QString hash, title, sub; QString sideA, sideB; }; // sideA/B: wie die beiden Fassungen bei einem Konflikt heissen
// Zeigt den Text der Aenderungen; Farben, Zeilennummern und Vorzeichen sind nur gemalt, damit Kopieren sauberen Code liefert
class DiffText : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit DiffText(QWidget *p = nullptr);
    void setFiles(const Diff &d, bool heads);
    void setConflict(const ConflictFile &c, const QList<int> &take, const QString &a, const QString &b);
    // Anwaehlbare Stellen: Kaestchen vor geaenderten Abschnitten oder Knoepfe an Konflikten
    struct Unit { int row = 0, file = 0, index = 0; int state = 0; };
    const QList<Unit> &units() const { return m_units; }
    int unit() const { return m_unit; }
    void setUnit(int n, bool scroll = true); void setState(int n, int state);
    QRect boxRect(int n) const;             // Kaestchen in der Zahlenleiste, fuer Tests
    int fileRow(int file) const { return m_files.value(file, 0); }
    int fileAt(int row) const;
    int topRow() const { return firstVisibleBlock().blockNumber(); }
    void setSides(const QStringList &s) { m_sides = s; }
    void applyPrefs(); void goTo(int row);
signals:
    void unitClicked(int n, int value);
protected:
    void keyPressEvent(QKeyEvent *e) override;
    void paintEvent(QPaintEvent *e) override; void resizeEvent(QResizeEvent *e) override; void changeEvent(QEvent *e) override;
private:
    friend class DiffGutter;
    struct Row { char kind; int a, b, mark, end; int unit = -1; };
    void setRows(const QStringList &text, int top); void place(); void toggleAt(int row); bool m_conflict = false; QList<Unit> m_units; int m_unit = -1; QList<QWidget *> m_bars; QStringList m_sides;
    void fit(); QList<Row> m_rows; QList<int> m_files; QWidget *m_gutter; int m_digits = 2;
};
class DiffView : public QWidget {
    Q_OBJECT
public:
    explicit DiffView(QWidget *p = nullptr);
    void open(const DiffWant &w);
    void reload();                        // nach einer Aenderung im Repository; ohne Unterschied bleibt alles stehen
    void clear();
    void applyPrefs();
    const DiffWant &want() const { return m_want; }
    const Diff &diff() const { return m_diff; }
    const ConflictFile &conflict() const { return m_conf; }
    QPushButton *applyButton() const { return m_apply; }
    bool loading() const { return m_loading; }
    DiffText *text() const { return m_text; }
    QListWidget *list() const { return m_list; }
signals:
    void closeWanted(); void discardWanted(const QStringList &paths); void sectionsWanted(const QString &path, const QList<Section> &seen, const QList<bool> &want, bool foreign); void solveWanted(const QString &path, const QByteArray &seen, const QList<int> &take); void solveWholeWanted(const QString &path, bool second); void undoWanted(const QString &hash);
protected:
    void keyPressEvent(QKeyEvent *e) override;
private:
    void press(int unit, int value); void showConflict(bool fresh); void choice(); ConflictFile m_conf; QList<int> m_take; QPushButton *m_allA, *m_allB, *m_apply;
    void load(bool fresh); void show(bool fresh);
    DiffWant m_want; Diff m_diff; int m_seq = 0; bool m_loading = false, m_follow = false;
    ShortLabel *m_title, *m_sub; QLabel *m_count, *m_message, *m_empty; DiffText *m_text; QListWidget *m_list; QWidget *m_body; QPushButton *m_act; QToolButton *m_close;
};
