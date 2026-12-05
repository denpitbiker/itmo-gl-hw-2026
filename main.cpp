#include "controls.h"
#include "window.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QSurfaceFormat>

int main(int argc, char *argv[])
{
    QSurfaceFormat format;
#ifdef Q_OS_MACOS
    format.setVersion(4, 1);
#else
    format.setVersion(3, 3);
#endif
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setDepthBufferSize(24);
    format.setSwapInterval(0);
    QSurfaceFormat::setDefaultFormat(format);
    QApplication app(argc, argv);

    QWidget mainWindow;
    mainWindow.setWindowTitle("Colosseum · Morphing and SSAO");
    auto *layout = new QHBoxLayout(&mainWindow);
    layout->setSpacing(0);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *view = new Window;
    layout->addWidget(view, 1);
    layout->addWidget(makeControls(view));
    mainWindow.resize(1100, 680);
    mainWindow.setMinimumSize(700, 500);
    mainWindow.show();
    view->setFocus();
    return app.exec();
}
