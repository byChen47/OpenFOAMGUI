QT += core gui widgets svg

CONFIG += c++17 console
CONFIG -= app_bundle

TARGET = plot_preview
TEMPLATE = app

INCLUDEPATH += ../../src

SOURCES += \
    main.cpp \
    ../../src/ofplotdialog.cpp \
    ../../src/wbtheme.cpp

HEADERS += \
    ../../src/ofplotdialog.h \
    ../../src/wbtheme.h
