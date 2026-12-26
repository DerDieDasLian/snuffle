include(../mac.pri)
QT += testlib
CONFIG -= app_bundle
macos: QMAKE_MACOSX_DEPLOYMENT_TARGET = 15.0
macos: QMAKE_APPLE_DEVICE_ARCHS = arm64
TARGET = test
SOURCES += test.cpp
