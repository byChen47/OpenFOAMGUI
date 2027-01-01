QT += core gui

CONFIG += console c++17
CONFIG -= app_bundle

TARGET = surface_raster_check
TEMPLATE = app

INCLUDEPATH += ../../src

# Default output directory for the generated PNGs (override with --out DIR).
DEFINES += OFSR_TEST_IMAGE_DIR=\\\"$$PWD/images\\\"

SOURCES += \
    main.cpp \
    ../../src/ofsurfaceraster.cpp

HEADERS += \
    ../../src/ofsurfaceraster.h
