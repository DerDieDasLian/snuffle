include(../snuffle.pri)
QT += testlib
QMAKE_CXXFLAGS_RELEASE -= -flto=auto
QMAKE_LFLAGS_RELEASE -= -flto=auto
TARGET = test
SOURCES += test.cpp
