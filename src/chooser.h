#pragma once
#include "dirmodel.h"
#include <QDialog>
class Pane; class Preview; class QListWidget; class QListWidgetItem; class QLineEdit; class QComboBox; class QPushButton; class QLabel; class QToolButton;
struct ChooserFilter {
    QString name; QList<std::pair<uint, QString>> rules; // 0: Muster wie *.png, 1: MIME-Typ wie image/*
    bool matches(const QString &file) const;
};
struct ChooserChoice { QString id, label; QList<std::pair<QString, QString>> options; QString value; }; // ohne options: Haekchen
struct ChooserRequest {
    enum Mode { Open, Save, Folder, SaveMany } mode = Open;
    QString title, app, accept, dir, name; bool multiple = false;
    QList<ChooserFilter> filters; int filter = 0; QList<ChooserChoice> choices; QStringList files;
};
// Kleine Dateiauswahl, fuer Snuffle selbst und ueber das Portal fuer andere Apps.
class Chooser : public QDialog {
    Q_OBJECT
public:
    explicit Chooser(const ChooserRequest &r, QWidget *p = nullptr);
    QStringList paths() const { return m_paths; }
    int filter() const; QList<ChooserChoice> choices() const { return m_r.choices; }
    Pane *pane() const { return m_pane; } QLineEdit *nameEdit() const { return m_name; } QPushButton *okButton() const { return m_ok; } QListWidget *sidebar() const { return m_side; }
    void accept() override;
    static QString file(QWidget *p, const QString &title, const QString &dir, const ChooserFilter &f = {});
    static QString folder(QWidget *p, const QString &title, const QString &dir);
    static QString saveAs(QWidget *p, const QString &title, const QString &dir, const QString &name);
protected:
    bool eventFilter(QObject *o, QEvent *e) override; void showEvent(QShowEvent *e) override; void resizeEvent(QResizeEvent *e) override;
private:
    void fillSide(); void openSide(QListWidgetItem *i); void refresh(); void setFilter(int i); void newFolder(); bool take(const QString &path); QStringList picked() const; bool v_active() const; void say(const QString &t);
    ChooserRequest m_r; QStringList m_paths; Pane *m_pane; Preview *m_prev; QListWidget *m_side; QLineEdit *m_name = nullptr, *m_search; QComboBox *m_filter = nullptr; QPushButton *m_ok; QLabel *m_where, *m_note; QToolButton *m_nav[2], *m_mk; QWidget *m_x = nullptr;
};
