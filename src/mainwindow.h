#pragma once
#include "fileops.h"
#include "git.h"
#include <QMainWindow>
#include <QPointer>
#include <QTimer>
class Pane; class Preview; class GitPanel; class DiffView; class QStackedWidget; class QToolButton; class QPushButton; class QLabel; class QLineEdit; class QListWidget; class QListWidgetItem; class QProgressBar; class QSplitter; class QAction;
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QString &start);
    ~MainWindow() override;
    Q_SLOT void schemeChanged();
    Pane *active() const { return m_active; }
    Pane *other() const { return m_active == m_a ? m_b : m_a; }
    Pane *left() const { return m_a; }
    Pane *right() const { return m_b; }
    Preview *preview() const { return m_preview; }
    QLineEdit *searchBox() const { return m_search; }
    QListWidget *sidebar() const { return m_side; }
    GitPanel *gitPanel() const { return m_git; }
    DiffView *diffView() const { return m_diff; }
    bool diffOpen() const;
    bool restartRequested() const { return m_restart; }
    void openLocation(const QString &loc);
    class SettingsDialog *showSettings(const QString &page = {});
    void quickLook();
    void showPanel(int which); // 0 Vorschau, 1 Git, -1 zu
    bool panelVisible() const;
    void setSplit(bool on);
    QAction *action(const QString &id) const { return m_act.value(id); }
protected:
    void closeEvent(QCloseEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;
    void changeEvent(QEvent *e) override;
private:
    bool m_restart = false;
    QWidget *buildToolbar(); void buildActions(); void rebuildSidebar(); void activate(Pane *p); void hook(Pane *p);
    void refreshUi(); void applyPrefs(const QString &key); void refreshIcons(); void refreshActive(); void scanRepos(); void showUpdate(); void restart(); void updatePreview(); void openFile(const QString &path); void showMenu(QPoint g); void sideMenu(QPoint p);
    void sideOpen(QListWidgetItem *i); void copyToClipboard(bool cut); void paste(); void newFolder(); void rename();
    void toggleTag(const QString &t); void toOther(bool move); void addServer(const QString &old = {}); void openS3(const QString &uri, const QString &secret = {}); void leave(const QString &root); void addRepo(); void takeRepo(const QString &root, bool open); void initRepo(const QString &dir, const QString &link, const Git::GhRepo *hub = nullptr); void publishRepo(); void publish(const QString &root, const Git::GhRepo &r); void addDb(const struct DbConfig &old);
    void addDb(); void help();
    void showDiff(const struct DiffWant &w); void closeDiff(); void fitPanel(); void removeForever(); void terminal(); void error(const QString &title, const QString &text); void trash();
    void saveList(const char *key, const QStringList &l) const;
    QAction *add(const QString &id, const QString &text, const QList<QKeySequence> &keys, std::function<void()> fn, const QString &icon = {});
    Pane *m_a, *m_b, *m_active = nullptr; Preview *m_preview; QListWidget *m_side; QSplitter *m_split, *m_outer;
    QLabel *m_title, *m_jobText; QLineEdit *m_search; QWidget *m_jobs, *m_bar; QProgressBar *m_prog;
    QMap<QString, QAction *> m_act; QStringList m_order, m_repos, m_ownRepos; QMap<QString, QString> m_icons; QMap<QString, QToolButton *> m_tb; GitPanel *m_git; DiffView *m_diff; QString m_diffLoc; QStackedWidget *m_panel, *m_main; QList<QWidget *> m_pills; QAction *m_lens = nullptr; QToolButton *m_nav[2], *m_agentBtn; QTimer m_agentTimer; QWidget *m_sideWrap, *m_lightsA, *m_lightsB, *m_lightsR; QToolButton *m_jobStop; QPointer<class SettingsDialog> m_settings; int m_want = -1; bool m_frameless, m_hideUpdate = false; QWidget *m_upd; QLabel *m_updText; QPushButton *m_updBtn; QTimer m_prevTimer, m_searchTimer, m_trim, m_jobTimer;
};
