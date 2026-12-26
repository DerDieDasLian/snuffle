// Auf dem Mac waehlt der Dialog des Systems Dateien und Ordner aus.
#include "chooser.h"
#include <QFileDialog>
QString Chooser::file(QWidget *p, const QString &title, const QString &dir, const ChooserFilter &f) {
    QStringList l; for (auto &r : f.rules) if (!r.first) l << r.second;
    return QFileDialog::getOpenFileName(p, title, dir, l.isEmpty() ? QString() : f.name + " (" + l.join(' ') + ")");
}
QString Chooser::folder(QWidget *p, const QString &title, const QString &dir) { return QFileDialog::getExistingDirectory(p, title, dir); }
QString Chooser::saveAs(QWidget *p, const QString &title, const QString &dir, const QString &name) { return QFileDialog::getSaveFileName(p, title, dir + '/' + name); }
