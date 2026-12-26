#pragma once
#include <QDialog>
#include <QMap>
class QAction; class QListWidget; class QScrollArea; class QLineEdit;
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    SettingsDialog(const QMap<QString, QAction *> &actions, const QStringList &order, QWidget *p);
    void showPage(const QString &name);
    static void loadShortcuts(const QMap<QString, QAction *> &a);
protected:
    bool eventFilter(QObject *o, QEvent *e) override; void resizeEvent(QResizeEvent *e) override;
signals:
    void restartWanted(); void sidebarChanged();
private:
    QWidget *build(const QString &page, const QString &filter); QWidget *about(); void addUpdates(class QVBoxLayout *l); void addAgent(class QVBoxLayout *l); void addDefault(class QVBoxLayout *l); void rebuild();
    void addKeys(class QVBoxLayout *l, const QString &filter);
    QMap<QString, QAction *> m_act; QStringList m_order; QListWidget *m_nav; QScrollArea *m_area; QLineEdit *m_search; QWidget *m_x = nullptr;
};
