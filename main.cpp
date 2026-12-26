#include "i18n.h"
#include "agent.h"
#include "branding.h"
#include "mainwindow.h"
#include "marks.h"
#include "portal.h"
#include "pane.h"
#include "theme.h"
#include "dialogs.h"
#include <QApplication>
#include <QElapsedTimer>
#include <QSettings>
#include <QInputDialog>
#include <QLibraryInfo>
#include <QMessageBox>
#include <QProcess>
#include <QTranslator>
#include <QTimer>
#include <cstdio>
#include <cstdlib>
#include <cstring>
// git und ssh rufen Snuffle mit der Frage als Argument auf und lesen die Antwort von der Standardausgabe.
static int askpass(const QString &q) {
    Theme::apply(*qApp);
    if (q.contains("yes/no")) {
        QMessageBox b(QMessageBox::Question, L("Confirm server"), L("Unknown server")); b.setTextFormat(Qt::PlainText); b.setInformativeText(q);
        b.addButton(L("Trust"), QMessageBox::AcceptRole); b.addButton(L("Cancel"), QMessageBox::RejectRole); b.exec();
        std::puts(b.buttonRole(b.clickedButton()) == QMessageBox::AcceptRole ? "yes" : "no");
        return 0;
    }
    bool ok, user = q.startsWith("Username");
    QString a = QInputDialog::getText(nullptr, L("Sign in"), q, user ? QLineEdit::Normal : QLineEdit::Password, {}, &ok);
    if (!ok) return 1;
    std::puts(a.toUtf8().constData());
    return 0;
}
int main(int argc, char **argv) {
    if (argc == 2 && !std::strcmp(argv[1], "--version")) { std::printf("%s %s\n", QByteArray(Brand::app).toLower().constData(), Brand::version); return 0; }
    if (argc == 2 && !std::strcmp(argv[1], "--pdf-tool")) { QCoreApplication a(argc, argv); a.setApplicationName("snuffle"); initLanguage(); return pdfToolMain(); }
    if (argc == 2 && !std::strcmp(argv[1], "--mcp")) { QCoreApplication a(argc, argv); a.setApplicationName("snuffle"); return agentBridge(); }
    QElapsedTimer t;
    t.start();
    QApplication app(argc, argv);
    app.setApplicationName("snuffle"); app.setOrganizationName("snuffle"); app.setDesktopFileName("snuffle");
    QTranslator tr; // Qt-eigene Texte: "Strg", "Ja", "Nein" …
    initLanguage();
    if (tr.load("qtbase_" + uiLanguage(), QLibraryInfo::path(QLibraryInfo::TranslationsPath))) app.installTranslator(&tr);
    dressDialogs(app);
    if (qEnvironmentVariableIsSet("SNUFFLE_ASKPASS")) return askpass(app.arguments().value(1)); // Hilfsprogramm fuer git und ssh
    Theme::apply(app);
    if (argc == 2 && !std::strcmp(argv[1], "--service")) { if (!startService()) return 1; int rc = app.exec(); std::fflush(nullptr); std::_Exit(rc); }
    const QString self = app.applicationFilePath(); // vor einem Update merken, danach zeigt /proc auf die alte Datei
    const bool select = argc == 3 && !std::strcmp(argv[1], "--select"); // "Im Ordner zeigen": nur markieren, nie oeffnen
    const QString arg = argc > 1 ? QString::fromLocal8Bit(argv[argc - 1]) : QString();
    MainWindow w(select ? arg.section('/', 0, -2) + '/' : arg);
    if (select) w.active()->go(arg.section('/', 0, -2).isEmpty() ? "/" : arg.section('/', 0, -2), arg.section('/', -1));
    w.show();
    if (qEnvironmentVariableIsSet("SNUFFLE_BENCH")) // Startzeit bis zum ersten Leerlauf messen
        QTimer::singleShot(0, [&] { std::printf("start %lld ms\n", static_cast<long long>(t.elapsed())); std::fflush(stdout); });
    int rc = app.exec();
    if (w.restartRequested()) QProcess::startDetached(self, {w.active()->dir()});
    std::fflush(nullptr);
    std::_Exit(rc); // haengende Server duerfen das Beenden nicht aufhalten
}
