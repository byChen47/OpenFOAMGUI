QT += core gui widgets svg testlib

CONFIG += c++17 console
CONFIG -= app_bundle

TARGET = colormap_preview
TEMPLATE = app

INCLUDEPATH += ../../src

SOURCES += \
    main.cpp \
    ../../src/ofcolormap.cpp \
    ../../src/ofcolormapdialog.cpp \
    ../../src/wbtheme.cpp

HEADERS += \
    ../../src/ofcolormap.h \
    ../../src/ofcolormapdialog.h \
    ../../src/wbtheme.h
