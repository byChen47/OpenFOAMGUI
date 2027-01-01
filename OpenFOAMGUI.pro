QT       += core gui widgets svg svgwidgets

CONFIG += c++17 console

# Used to locate the bundled sample case when running from the source tree.
DEFINES += OFWB_SOURCE_DIR=\\\"$$PWD\\\"

# Hide console window: build normally, then flip PE subsystem
# Post-link: hide console window by flipping PE subsystem (Windows only)
win32:QMAKE_POST_LINK = $$quote(objcopy --subsystem=windows:6.0 $(DESTDIR_TARGET) $(DESTDIR_TARGET)_tmp && cmd /c move /Y $(DESTDIR_TARGET)_tmp $(DESTDIR_TARGET))

TARGET = OpenFOAMworkbench
TEMPLATE = app
VERSION = 3.0

# Windows version metadata (qmake regenerates OpenFOAMworkbench_resource.rc).
QMAKE_TARGET_PRODUCT = OpenFOAMworkbench
QMAKE_TARGET_DESCRIPTION = STAR-CCM+ inspired workbench for OpenFOAM v2606
QMAKE_TARGET_COMPANY = Chen Boyao
QMAKE_TARGET_COPYRIGHT = Copyright (C) 2027 Chen Boyao

SOURCES += \
    src/main.cpp \
    src/workbenchwindow.cpp \
    src/workbenchcommands.cpp \
    src/workbenchinspector.cpp \
    src/workbenchrun.cpp \
    src/wbtheme.cpp \
    src/wbribbon.cpp \
    src/wbsimulationtree.cpp \
    src/wbcase.cpp \
    src/wbinspector.cpp \
    src/wbrunpanel.cpp \
    src/wbconsole.cpp \
    src/wbnewcasedialog.cpp \
    src/wbruntimepanel.cpp \
    src/wbcommandpalette.cpp \
    src/wbcommandref.cpp \
    src/wbcommandreferencedialog.cpp \
    src/wbruntime.cpp \
    src/wbcatalog.cpp \
    src/wbmeshscene.cpp \
    src/codeeditor.cpp \
    src/ofhighlighter.cpp \
    src/ofintellisense.cpp \
    src/linenumberarea.cpp \
    src/languagedetector.cpp \
    src/offieldreader.cpp \
    src/ofcasesource.cpp \
    src/ofpostgeom.cpp \
    src/ofgifwriter.cpp \
    src/ofplotdialog.cpp \
    src/ofcolormap.cpp \
    src/ofcolormapdialog.cpp \
    src/offielddisplay.cpp \
    src/ofsurfaceraster.cpp \
    src/syncboundaries.cpp \
    src/ofmeshreader.cpp

HEADERS += \
    src/workbenchwindow.h \
    src/wbtheme.h \
    src/wbribbon.h \
    src/wbsimulationtree.h \
    src/wbcase.h \
    src/wbinspector.h \
    src/wbrunpanel.h \
    src/wbconsole.h \
    src/wbnewcasedialog.h \
    src/wbruntimepanel.h \
    src/wbcommandpalette.h \
    src/wbcommandref.h \
    src/wbcommandreferencedialog.h \
    src/wbruntime.h \
    src/wbcatalog.h \
    src/wbmeshscene.h \
    src/ofmeshreader.h \
    src/codeeditor.h \
    src/ofhighlighter.h \
    src/ofintellisense.h \
    src/linenumberarea.h \
    src/languagedetector.h \
    src/offieldreader.h \
    src/ofcasesource.h \
    src/ofpostgeom.h \
    src/ofgifwriter.h \
    src/ofplotdialog.h \
    src/ofcolormap.h \
    src/ofcolormapdialog.h \
    src/offielddisplay.h \
    src/ofsurfaceraster.h \
    src/syncboundaries.h

RESOURCES += \
    resources.qrc

RC_ICONS = src/bychen.ico

# Offscreen command-palette preview (documentation/test utility):
#   qmake tests/ui_preview/ui_preview.pro
