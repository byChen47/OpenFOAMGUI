QT += core gui

CONFIG += console c++17
CONFIG -= app_bundle

TARGET = gif_writer_check
TEMPLATE = app

INCLUDEPATH += ../../src

DEFINES += OFGIF_TEST_SOURCE_DIR=\\\"$$PWD\\\"

SOURCES += \
    main.cpp \
    ../../src/ofgifwriter.cpp

HEADERS += \
    ../../src/ofgifwriter.h
