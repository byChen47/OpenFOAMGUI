QT = core
CONFIG += console c++17
CONFIG -= app_bundle
TEMPLATE = app

TARGET = runtime_legacy_check

# Frozen pre-worker implementation (legacy/wbruntime.{h,cpp}) used only as the
# old-implementation benchmark / stop baseline.
DEFINES += RUNTIME_LEGACY_BUILD
INCLUDEPATH += legacy ../../src
SOURCES += main.cpp legacy/wbruntime.cpp
HEADERS += legacy/wbruntime.h
