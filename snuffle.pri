QT += core gui widgets svg concurrent network
CONFIG += c++20 link_pkgconfig release warn_on
PKGCONFIG += gio-2.0 gio-unix-2.0 libarchive libpq sqlite3 libsecret-1
QMAKE_CXXFLAGS_RELEASE = -O2 -flto=auto
QMAKE_LFLAGS_RELEASE = -flto=auto -Wl,-O1 -Wl,--as-needed
INCLUDEPATH += $$PWD/src
OBJECTS_DIR = build
MOC_DIR = build
HEADERS += $$files($$PWD/src/*.h)
SOURCES += $$files($$PWD/src/*.cpp)
RESOURCES += $$PWD/data/snuffle.qrc
RCC_DIR = build
