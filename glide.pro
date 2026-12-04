QT += core gui qml quick quickcontrols2 dbus

CONFIG += c++17 release
TARGET = glide
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/cli.h \
    src/filepicker.h \
    src/hyprconfig.h \
    src/hyprinput.h \
    src/libinputcurve.h \
    src/portalfilepicker.h \
    src/profile.h \
    src/store.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/cli.cpp \
    src/hyprconfig.cpp \
    src/hyprinput.cpp \
    src/libinputcurve.cpp \
    src/portalfilepicker.cpp \
    src/profile.cpp \
    src/store.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
