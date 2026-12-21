/*
 * MeeDS for Nokia N9 (Harmattan) - browse the files on a Synology NAS.
 * Copyright (c) 2026 smyhu. MIT License (see LICENSE).
 * Designed and written by Claude (Anthropic) together with smyhu.
 */
#include <QtGui/QApplication>
#include <QtCore/QEventLoop>
#include <QtCore/QTimer>
#include <QtDeclarative/QDeclarativeView>
#include <QtDeclarative/QDeclarativeContext>
#include <QtDeclarative/QDeclarativeEngine>
#include <QtDeclarative/qdeclarative.h>
#include "nas.h"
#include "filemodel.h"

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName(APP_NAME);
    QString base = "/opt/" APP_NAME "/qml/";
    QByteArray dir = qgetenv("APP_QML");
    if (!dir.isEmpty())
        base = QString::fromLatin1(dir);

    qmlRegisterType<FileModel>("MeeDS", 1, 0, "FileModel");
    Nas nas;
    QDeclarativeView view;
    view.rootContext()->setContextProperty("nas", &nas);
    QObject::connect(view.engine(), SIGNAL(quit()), &app, SLOT(quit()));
    view.setSource(QUrl::fromLocalFile(base + "main.qml"));
    view.showFullScreen();
    int r = app.exec();

    // end the session on the NAS; wait a moment for the request to leave
    if (nas.loggedIn()) {
        nas.logout();
        QEventLoop loop;
        QTimer::singleShot(800, &loop, SLOT(quit()));
        loop.exec();
    }
    return r;
}
