QT += quick qml serialbus network

CONFIG += c++17
DEFINES += QT_DEPRECATED_WARNINGS

# Override with: qmake "DEFINES+=HMI_APP_VERSION=\\\"2.0.0\\\"" when building ver2
!contains(DEFINES, HMI_APP_VERSION.*) {
    DEFINES += HMI_APP_VERSION=\\\"1.0.0\\\"
}

INCLUDEPATH += ../common

SOURCES += \
    main.cpp \
    canmanager.cpp \
    fotamanager.cpp

HEADERS += \
    espdata.h \
    canmanager.h \
    fotamanager.h \
    ../common/can_protocol.h

RESOURCES += qml.qrc

qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
