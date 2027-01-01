QT = core
CONFIG += console c++17
CONFIG -= app_bundle
TEMPLATE = app

TARGET = runtime_worker_check

INCLUDEPATH += ../../src
SOURCES += main.cpp ../../src/wbruntime.cpp
HEADERS += ../../src/wbruntime.h
