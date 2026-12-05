#include "openglwidget.h"

#include <algorithm>

OpenGLWidget::OpenGLWidget(QOpenGLWidget *parent)
    : QOpenGLWidget(parent)
{}

void OpenGLWidget::initializeGL()
{
    if (!initializeOpenGLFunctions())
        qFatal("OpenGL 3.3 core is required");
    onInit();

    fpsTimer_.start();
}

void OpenGLWidget::resizeGL(const int width, const int height)
{
    const auto scale = devicePixelRatioF();
    onResize(std::max(1, qRound(width * scale)), std::max(1, qRound(height * scale)));
}

void OpenGLWidget::paintGL()
{
    onRender();

    ++frameCount_;

    if (fpsTimer_.elapsed() >= 1000) {
        const double elapsedSeconds = fpsTimer_.restart() / 1000.0;
        fps_ = frameCount_ / elapsedSeconds;
        frameCount_ = 0;
        emit fpsUpdated(fps_);
    }
}
