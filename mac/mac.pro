include(mac.pri)
TARGET = Snuffle
SOURCES += main.cpp
macos {
    QMAKE_MACOSX_DEPLOYMENT_TARGET = 15.0
    QMAKE_APPLE_DEVICE_ARCHS = arm64
    QMAKE_INFO_PLIST = Info.plist
    ICON = snuffle.icns
}
