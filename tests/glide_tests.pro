QT += core testlib
CONFIG += c++17 testcase
TARGET = glide_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/profile.h ../src/libinputcurve.h
SOURCES += glide_tests.cpp ../src/profile.cpp ../src/libinputcurve.cpp
