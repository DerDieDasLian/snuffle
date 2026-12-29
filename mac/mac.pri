# The small Mac edition: Git and databases, without the file manager. It also builds on Linux, which is handy for working on it.
QT += core gui widgets svg concurrent network
CONFIG += c++20 link_pkgconfig release warn_on
CONFIG -= debug_and_release
DEFINES += SNUFFLE_LITE
PKGCONFIG += libpq sqlite3
macos: LIBS += -framework Security -framework CoreFoundation
else: PKGCONFIG += libsecret-1
INCLUDEPATH += $$PWD $$PWD/../src
OBJECTS_DIR = $$OUT_PWD/build
MOC_DIR = $$OUT_PWD/build
RCC_DIR = $$OUT_PWD/build
S = $$PWD/../src
HEADERS += $$PWD/window.h $$S/branding.h $$S/db.h $$S/dbdialog.h $$S/dbview.h $$S/dialogs.h $$S/diffview.h $$S/dirmodel.h $$S/fileops.h $$S/git.h $$S/gitpanel.h $$S/i18n.h $$S/repos.h $$S/secrets.h $$S/settings.h $$S/settingsdialog.h $$S/sidebar.h $$S/tags.h $$S/theme.h $$S/widgets.h
SOURCES += $$PWD/window.cpp $$PWD/chooser.cpp $$S/db.cpp $$S/dbdialog.cpp $$S/dbview.cpp $$S/dialogs.cpp $$S/diffview.cpp $$S/dirmodel.cpp $$S/git.cpp $$S/gitpanel.cpp $$S/i18n.cpp $$S/jobs.cpp $$S/repos.cpp $$S/secrets.cpp $$S/settings.cpp $$S/settingsdialog.cpp $$S/sidebar.cpp $$S/tags.cpp $$S/theme.cpp $$S/widgets.cpp
RESOURCES += $$PWD/../data/snuffle.qrc
