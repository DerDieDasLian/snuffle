#include "branding.h"
#include "dialogs.h"
#include "i18n.h"
#include "theme.h"
#include "window.h"
#include <QApplication>
#include <QLibraryInfo>
#include <QTranslator>
#include <cstdio>
#include <cstdlib>
#include <cstring>
int main(int argc, char **argv) {
    if (argc == 2 && !std::strcmp(argv[1], "--version")) { std::printf("snuffle %s\n", Brand::version); return 0; }
    QApplication app(argc, argv);
    app.setApplicationName("snuffle"); app.setApplicationDisplayName(Brand::app); app.setOrganizationName("snuffle"); app.setOrganizationDomain("whirlybyte.dev");
    initLanguage(); prepareEnvironment();
    QTranslator tr; if (tr.load("qtbase_" + uiLanguage(), app.applicationDirPath() + "/../Resources/translations") || tr.load("qtbase_" + uiLanguage(), QLibraryInfo::path(QLibraryInfo::TranslationsPath))) app.installTranslator(&tr);
    dressDialogs(app);
    if (qEnvironmentVariableIsSet("SNUFFLE_ASKPASS")) return askpass(app.arguments().value(1));
    Theme::apply(app);
    Window w; w.show();
    const int rc = app.exec(); std::fflush(nullptr); std::_Exit(rc); // haengende Server duerfen das Beenden nicht aufhalten
}
