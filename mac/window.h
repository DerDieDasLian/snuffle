#pragma once
#include <QMainWindow>
#include <QMap>
#include <QStringList>
#include <functional>
class DbView; class DiffView; struct DiffWant; class GitPanel; class QLabel; class QListWidget; class QListWidgetItem; class QProgressBar; class QSplitter; class QStackedWidget; class QToolButton; class Repos; class SettingsDialog; struct DbConfig;
void prepareEnvironment(); // Suchpfade fuer gh und die mitgelieferten Teile; vom Finder gestartete Apps kennen die der Shell nicht
// Fenster der Mac-Fassung: links Datenbanken und Repositories, rechts das Gewaehlte.
class Window : public QMainWindow {
    Q_OBJECT
public:
    Window();
    void open(const QString &loc, const QString &password = {}); // Ordner eines Repositories oder "db:Name" oder "sqlite:/pfad"
    QString place() const { return m_loc; }
    GitPanel *git() const { return m_git; } DiffView *diff() const { return m_diff; } bool diffOpen() const; DbView *db() const { return m_db; } QListWidget *sidebar() const { return m_side; }
    const QMap<QString, QAction *> &actions() const { return m_act; }
    SettingsDialog *showSettings();
    std::function<void(const QString &program, const QStringList &args)> launch; // oeffnet Finder und Terminal
protected:
    void changeEvent(QEvent *e) override; void closeEvent(QCloseEvent *e) override; void dragEnterEvent(QDragEnterEvent *e) override; void dropEvent(QDropEvent *e) override;
private slots:
    void schemeChanged();
private:
    void showDiff(const DiffWant &w); void closeDiff(); void rebuild(); void scan(); void take(const QString &root, bool show); void editDb(const DbConfig &old); void menu(QPoint p); void buildMenus(); void updateHead(); void applyPrefs(const QString &key); void reveal(const QString &path); void terminal(const QString &path); void forget(const QString &loc);
    QAction *add(class QMenu *m, const QString &id, const QString &text, const QKeySequence &key, std::function<void()> fn);
    QMap<QString, QAction *> m_act; QStringList m_order, m_repos; QString m_loc;
    QListWidget *m_side; QStackedWidget *m_stack; GitPanel *m_git; DiffView *m_diff; QSplitter *m_repo; DbView *m_db; Repos *m_ui; QSplitter *m_split; SettingsDialog *m_settings = nullptr;
    QWidget *m_head, *m_jobs; QLabel *m_title, *m_sub, *m_jobText, *m_hello; QProgressBar *m_prog; QToolButton *m_finder, *m_term, *m_reload;
};
