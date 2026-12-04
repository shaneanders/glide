QT += core gui quick quickcontrols2 testlib dbus
CONFIG += c++17 testcase
TARGET = glide_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/profile.h ../src/libinputcurve.h ../src/hyprinput.h ../src/hyprconfig.h ../src/store.h \
           ../src/backend.h ../src/filepicker.h
SOURCES += glide_tests.cpp ../src/profile.cpp ../src/libinputcurve.cpp ../src/hyprinput.cpp ../src/hyprconfig.cpp \
           ../src/store.cpp ../src/backend.cpp
