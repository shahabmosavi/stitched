QT += core gui testlib qml quick quickcontrols2 dbus
CONFIG += testcase c++17
TARGET = stitched_tests
SOURCES += stitched_tests.cpp ../src/backend.cpp ../src/theme.cpp ../src/translator.cpp
HEADERS += ../src/backend.h ../src/theme.h ../src/translator.h
RESOURCES += ../src/resources.qrc
