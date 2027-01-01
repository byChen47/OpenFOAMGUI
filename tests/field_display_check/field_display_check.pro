QT += core gui

CONFIG += console c++17 release warn_on
CONFIG -= app_bundle debug

TARGET = field_display_check
TEMPLATE = app

INCLUDEPATH += ../../src

# Project root (for the optional real examples/damBreak benchmark) and the
# default output folder for the preview PNGs.  Both can be overridden on the
# command line (--case DIR, --out DIR).
DEFINES += OFWB_GEOM_SOURCE_DIR=\\\"$$PWD/../..\\\"
DEFINES += OFWB_GEOM_IMAGE_DIR=\\\"$$PWD/images\\\"

# Release self-test is measured at -O2.
QMAKE_CXXFLAGS_RELEASE += -O2
QMAKE_CXXFLAGS += -Wall -Wextra -Wpedantic

SOURCES += \
    main.cpp \
    ../../src/offielddisplay.cpp \
    ../../src/ofmeshreader.cpp \
    ../../src/ofcasesource.cpp

HEADERS += \
    ../../src/offielddisplay.h \
    ../../src/ofmeshreader.h \
    ../../src/ofcasesource.h
