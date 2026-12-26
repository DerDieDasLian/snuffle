#pragma once
#include "git.h"
#include <QObject>
class QWidget;
// Fenster zum Hinzufuegen, Anlegen, Klonen und Hochladen von Repositories. Merken und Oeffnen ist Sache des Hauptfensters.
class Repos : public QObject {
    Q_OBJECT
public:
    explicit Repos(QWidget *window);
    void add();
    void publish(const RepoState &s); // nach Rueckfrage auf GitHub anlegen
    std::function<QString()> here;      // Ordner, in dem man gerade ist, oder leer
    std::function<QString()> place;     // aendert sich, wenn man woanders hingeht
    std::function<QStringList()> known; // schon bekannte Repositories
signals:
    void added(const QString &root, bool open);
    void published();
private:
    void init(const QString &dir, const QString &link, const Git::GhRepo *hub = nullptr); void upload(const QString &root, const Git::GhRepo &r); void error(const QString &t, const QString &x);
    QWidget *m_win;
};
