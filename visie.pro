include(config.pri)
QMAKE_MACOSX_DEPLOYMENT_TARGET = 14.6

QT       += core gui

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++17

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    scopedresource.cpp \
    videoprocessor.cpp \
    mediareader.cpp \
    goproreader.cpp osmoreader.cpp \
    gpmf-parser/GPMF_parser.c \
    filewriter.cpp \
    heifwriter.cpp \
    exiv2wrapper/exiv2wrapper.cpp

HEADERS += \
    mainwindow.h \
    scopedresource.h \
    videoprocessor.h \
    mediareader.h \
    goproreader.h osmoreader.h \
    exiv2wrapper/exiv2wrapper.h \
    filewriter.h \
    heifwriter.h

FORMS += \
    mainwindow.ui

RESOURCES += \
    res.qrc

LIBS += \
    -lavformat \
    -lavcodec \
    -lswscale \
    -lheif \
    -lde265 \
    -lx265 \
    -lexiv2

unix:!win32: LIBS += -liconv

macx {
    LIBS += -framework AudioToolbox \
            -framework CoreMedia \
            -framework CoreVideo \
            -framework Network \
            -framework Security \
            -framework VideoToolbox
}

win32: LIBS += inireader
unix:  LIBS += -linireader

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
