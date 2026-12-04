QT += core testlib
CONFIG += c++17 testcase
TARGET = glide_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/profile.h ../src/libinputcurve.h ../src/store.h ../src/hyprinput.h ../src/hyprconfig.h
SOURCES += glide_tests.cpp ../src/profile.cpp ../src/libinputcurve.cpp ../src/store.cpp ../src/hyprinput.cpp ../src/hyprconfig.cpp
