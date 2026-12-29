#pragma once
#include "diffview.h"
#include "git.h"
#include <QTimer>
#include <QWidget>
#include <functional>
class QCheckBox; class QShortcut; class QLabel; class QListWidget; class QPlainTextEdit; class QPushButton; class QTabBar; class QStackedWidget; class QLineEdit;
class GitPanel : public QWidget {
    Q_OBJECT
public:
    explicit GitPanel(QWidget *p = nullptr);
    void setDir(const QString &dir);
    void refresh();
    void applyPrefs();
    const RepoState &state() const { return m_s; }
    bool busy() const { return m_busy || m_loading; }
    // Aktionen, auch fuer Kontextmenue und Tests
    void fetch(bool quiet = false); void pull(); void push(); void merge(const QString &branch); void checkout(const Branch &b);
    void createBranch(const QString &name); void deleteBranch(const QString &name); void stage(const QStringList &paths, bool on); void stageAll(bool on); void commit(const QString &msg);
    void discard(const QStringList &paths); void undo(const QString &hash); void stash(const QString &name); void unstash(const QString &hash); void dropStash(const QString &hash); void setAmend(bool on);
    void pickSections(const QString &path, const QList<Section> &seen, const QList<bool> &want, bool foreign); bool picking() const { return m_picking || !m_picks.isEmpty(); }
    void solve(const QString &path, const QByteArray &seen, const QList<int> &take); void solveWhole(const QString &path, bool second);
    void showFiles(const QStringList &paths); void showCommit(const QString &hash); void showStash(const QString &hash);
    void setViewing(bool on); // die grosse Ansicht ist offen: Pfeiltasten wechseln darin, Esc schliesst
    void abortBusy(); void continueBusy();
    // Rueckfrage: liefert den Index des gewaehlten Knopfs, -1 = abgebrochen
    std::function<int(const QString &title, const QString &text, const QStringList &buttons)> ask;
    std::function<void(const QString &title, const QString &text)> fail;
signals:
    void repoChanged();
    void publishWanted();
    void loaded();
    void diffWanted(const DiffWant &w);
    void diffClosed();
    void diffFocus();
private:
    void finish(const QString &msg); void send(const QStringList &extra); void work(const QString &label, std::function<QString()> job, std::function<void(bool)> then = {});
    void fileMenu(QPoint p); void logMenu(QPoint p); void stashMenu(); QStringList picked() const; const Commit *commitOf(const QString &hash) const;
    void run(const QString &label, const QStringList &args, std::function<void(bool, QString)> then = {});
    void tick(const QList<int> &rows, bool on); void show(); void branchMenu(QPoint p); const Branch *selected() const; void updateButtons();
    RepoState m_s; QString m_root; bool m_busy = false, m_loading = false, m_again = false, m_filling = false; int m_seq = 0; bool m_staging = false; QList<std::pair<QStringList, bool>> m_todo;
    QLabel *m_name, *m_sub, *m_status, *m_bannerText; QWidget *m_banner, *m_body, *m_remote; QPushButton *m_fetch, *m_pull, *m_push, *m_publish, *m_switch, *m_merge, *m_new, *m_commit, *m_continue, *m_stash, *m_undo; QCheckBox *m_all, *m_amend; QShortcut *m_esc; bool m_viewing = false, m_picking = false; struct Pick { QString path; QList<Section> seen; QList<bool> want; }; QList<Pick> m_picks; void nextPick(); void solved(const QString &path); QString m_old; int m_conflicts = 0;
    QTabBar *m_tabs; QStackedWidget *m_stack; QListWidget *m_branches, *m_files, *m_log; QPlainTextEdit *m_msg; QLineEdit *m_filter; QTimer m_auto;
};
