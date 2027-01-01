QT += core gui widgets svg

CONFIG += console c++17
CONFIG -= app_bundle

TARGET = editor_preview
TEMPLATE = app

INCLUDEPATH += ../../src
RESOURCES += ../../resources.qrc

SOURCES += \
    main.cpp \
    ../../src/codeeditor.cpp \
    ../../src/ofhighlighter.cpp \
    ../../src/ofintellisense.cpp \
    ../../src/linenumberarea.cpp \
    ../../src/languagedetector.cpp \
    ../../src/wbtheme.cpp

HEADERS += \
    ../../src/codeeditor.h \
    ../../src/ofhighlighter.h \
    ../../src/linenumberarea.h \
    ../../src/languagedetector.h
