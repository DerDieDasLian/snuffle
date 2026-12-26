#include "i18n.h"
#include "dbdialog.h"
#include "chooser.h"
#include "widgets.h"
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
bool runForm(QDialog &d, QFormLayout *f) {
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Cancel); bb->addButton(L("Connect"), QDialogButtonBox::AcceptRole); f->addRow(bb);
    QObject::connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    d.setMinimumWidth(460);
    return d.exec() == QDialog::Accepted;
}
QString editDatabase(QWidget *win, const DbConfig &old, const QString &dir, QString *password) {
    QDialog d(win); d.setWindowTitle(old.name.isEmpty() ? L("Add database") : old.name);
    auto *f = new QFormLayout(&d); f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *link = new QLineEdit; link->setPlaceholderText("postgresql://…"); link->setClearButtonEnabled(true);
    auto *info = new QLabel(L("Paste a link from Neon, Supabase, Railway, PlanetScale or another provider and the fields fill themselves in.")); info->setObjectName("dim"); info->setWordWrap(true); info->setTextFormat(Qt::PlainText); info->setMinimumHeight(QFontMetrics(win->font()).height() * 2);
    auto *kind = new Dropdown; kind->addItem("PostgreSQL", "postgres"); kind->addItem("MySQL / MariaDB", "mysql"); kind->addItem(L("SQLite file"), "sqlite");
    auto *name = new QLineEdit(old.name), *host = new QLineEdit(old.name.isEmpty() ? "localhost" : old.host), *port = new QLineEdit(old.name.isEmpty() ? "5432" : old.port), *db = new QLineEdit(old.db), *user = new QLineEdit(old.user), *pw = new QLineEdit, *file = new QLineEdit(old.kind == "sqlite" ? old.db : "");
    pw->setEchoMode(QLineEdit::Password); pw->setPlaceholderText(old.name.isEmpty() ? L("is asked for if needed") : L("unchanged")); name->setPlaceholderText(L("anything you like"));
    auto *ssl = new Dropdown; ssl->addItem(L("Automatic"), "auto"); ssl->addItem(L("Required"), "require"); ssl->addItem(L("Required, check certificate"), "verify"); ssl->addItem(L("Off"), "off"); ssl->setCurrentIndex(ssl->findData(old.ssl));
    auto *keep = new QCheckBox(L("Save password in the system keyring")); keep->setChecked(old.name.isEmpty() || old.save);
    auto *fw = new QWidget; auto *fl = new QHBoxLayout(fw); fl->setContentsMargins(0, 0, 0, 0); auto *pick = new QPushButton(L("Choose …")); pick->setAutoDefault(false); fl->addWidget(file, 1); fl->addWidget(pick);
    f->addRow(L("Connection link"), link); f->addRow(info); f->addRow(L("Kind"), kind); f->addRow(L("Display name"), name); f->addRow(L("File"), fw); f->addRow(L("Server"), host); f->addRow(L("Port"), port); f->addRow(L("Database"), db); f->addRow(L("User"), user); f->addRow(L("Password"), pw); f->addRow(L("Encryption"), ssl); f->addRow(keep);
    QString extra = old.extra;
    auto sync = [&] { bool lite = kind->currentData() == "sqlite"; f->setRowVisible(fw, lite); for (QWidget *w : std::initializer_list<QWidget *>{host, port, db, user, pw, ssl, keep}) f->setRowVisible(w, !lite); d.adjustSize(); };
    QObject::connect(kind, &QComboBox::currentIndexChanged, &d, [&] { if (port->text() == "5432" || port->text() == "3306" || port->text().isEmpty()) port->setText(kind->currentData() == "mysql" ? "3306" : "5432"); sync(); });
    QObject::connect(pick, &QPushButton::clicked, &d, [&] { QString p = Chooser::file(&d, L("SQLite file"), dir); if (!p.isEmpty()) file->setText(p); });
    QObject::connect(link, &QLineEdit::textChanged, &d, [&](const QString &t) {
        if (t.trimmed().isEmpty()) return;
        DbConfig c; QString p, e = Db::parse(t, &c, &p);
        if (!e.isEmpty()) { info->setText(e); return; }
        QSignalBlocker b(kind); kind->setCurrentIndex(kind->findData(c.kind)); if (name->text().isEmpty() || !name->isModified()) name->setText(c.name.isEmpty() ? c.db.section('/', -1) : c.name);
        host->setText(c.host); port->setText(c.port); (c.kind == "sqlite" ? file : db)->setText(c.db); user->setText(c.user); pw->setText(p); ssl->setCurrentIndex(ssl->findData(c.ssl)); extra = c.extra; sync();
        QString who = Db::provider(c.host); info->setText((who.isEmpty() ? L("Link recognized.") : L("%1 recognized.").arg(who)) + (p.isEmpty() && c.kind != "sqlite" ? " " + L("The link contains no password, please enter it below.") : QString()));
    });
    kind->setCurrentIndex(kind->findData(old.kind)); if (!old.name.isEmpty()) port->setText(old.port);
    sync(); link->setFocus();
    if (!runForm(d, f)) return {};
    DbConfig c = old; c.kind = kind->currentData().toString(); const bool lite = c.kind == "sqlite";
    c.name = name->text().trimmed(); c.host = lite ? QString() : host->text().trimmed(); c.port = lite ? QString() : port->text().trimmed(); c.db = (lite ? file : db)->text().trimmed(); c.user = lite ? QString() : user->text().trimmed(); c.ssl = ssl->currentData().toString(); c.extra = extra; c.save = !lite && keep->isChecked();
    if (c.name.isEmpty()) c.name = lite ? c.db.section('/', -1) : c.db + "@" + c.host;
    auto l = Db::load(); QString base = c.name; // Namen sind eindeutig; vorhandene Eintraege nie still ersetzen
    for (int n = 2; c.name != old.name && std::any_of(l.begin(), l.end(), [&](auto &x) { return x.name == c.name; }); ++n) c.name = base + " " + QString::number(n);
    if (!old.name.isEmpty() && (old.id() != c.id() || (old.save && !c.save))) Db::forget(old);
    bool done = false; for (auto &x : l) if (!old.name.isEmpty() && x.name == old.name) { x = c; done = true; }
    if (!done) l << c;
    Db::save(l); *password = pw->text(); return c.name;
}
