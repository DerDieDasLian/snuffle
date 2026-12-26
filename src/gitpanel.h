#pragma once
#include "git.h"
#include <QTimer>
#include <QWidget>
#include <functional>
class QCheckBox; class QLabel; class QListWidget; class QPlainTextEdit; class QPushButton; class QTabBar; class QStackedWidget; class QLineEdit;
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
    void abortBusy(); void continueBusy();
    // Rueckfrage: liefert den Index des gewaehlten Knopfs, -1 = abgebrochen
    std::function<int(const QString &title, const QString &text, const QStringList &buttons)> ask;
    std::function<void(const QString &title, const QString &text)> fail;
signals:
    void repoChanged();
    void publishWanted();
private:
    void finish(const QString &msg);
    void run(const QString &label, const QStringList &args, std::function<void(bool, QString)> then = {});
    void tick(const QList<int> &rows, bool on); void show(); void branchMenu(QPoint p); const Branch *selected() const; void updateButtons();
    RepoState m_s; QString m_root; bool m_busy = false, m_loading = false, m_again = false, m_filling = false; int m_seq = 0; bool m_staging = false; QList<std::pair<QStringList, bool>> m_todo;
    QLabel *m_name, *m_sub, *m_status, *m_bannerText; QWidget *m_banner, *m_body, *m_remote; QPushButton *m_fetch, *m_pull, *m_push, *m_publish, *m_switch, *m_merge, *m_new, *m_commit, *m_continue; QCheckBox *m_all; int m_conflicts = 0;
    QTabBar *m_tabs; QStackedWidget *m_stack; QListWidget *m_branches, *m_files, *m_log; QPlainTextEdit *m_msg; QLineEdit *m_filter; QTimer m_auto;
};
