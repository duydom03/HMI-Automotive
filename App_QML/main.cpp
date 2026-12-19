#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QDebug>

#include "canmanager.h"
#include "fotamanager.h"
#include "espdata.h"

int main(int argc, char *argv[])
{
    qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");
    QGuiApplication app(argc, argv);

    QQmlApplicationEngine engine;
    CanManager canManager;
    FotaManager fotaManager(&canManager);

    engine.rootContext()->setContextProperty("canManager", &canManager);
    engine.rootContext()->setContextProperty("fotaManager", &fotaManager);
    engine.rootContext()->setContextProperty("espData", canManager.espData());
    engine.rootContext()->setContextProperty("startFullScreen", qEnvironmentVariableIntValue("HMI_FULLSCREEN") == 1);

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    if (engine.rootObjects().isEmpty())
        return -1;

    return app.exec();
}
