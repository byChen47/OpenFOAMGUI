QT += core gui widgets svg svgwidgets
CONFIG += c++17 console
TEMPLATE = app
TARGET = ui_preview

INCLUDEPATH += ../../src
SOURCES += \
    main.cpp \
    ../../src/wbcommandpalette.cpp \
    ../../src/wbtheme.cpp \
    ../../src/wbcatalog.cpp
HEADERS += \
    ../../src/wbcommandpalette.h \
    ../../src/wbtheme.h \
    ../../src/wbcatalog.h
RESOURCES += ../../resources.qrc
