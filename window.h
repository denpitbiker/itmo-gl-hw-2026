#pragma once

#include "openglwidget.h"
#include <QMatrix4x4>
#include <QOpenGLShaderProgram>
#include <QPointF>
#include <QSet>
#include <array>
#include <chrono>
#include <optional>

class Window : public OpenGLWidget
{
public:
    struct Settings {
        int morph = 0;
        int stoneHue = 26;
        bool sunEnabled = true;
        int sunPower = 85;
        int sunAzimuth = 145;
        int sunElevation = 38;
        bool spotEnabled = true;
        int spotPower = 180;
        int spotAzimuth = 35;
        int spotCone = 26;
        int shininess = 36;
        int samples = 32;
        int radius = 23;       // hundredths of a scene unit
        int bias = 8;          // thousandths of a scene unit
        int filterRadius = 3;
        int filterDepth = 9;   // hundredths of a scene unit
        int displayMode = 0;   // lit, unoccluded, raw SSAO, filtered SSAO
    } settings;

    Window();
    ~Window() override;
    void resetCamera();

private:
    void onInit() override;
    void onResize(size_t width, size_t height) override;
    void onRender() override;
    void createTargets(QSize size);
    void renderGeometry(const QMatrix4x4 &view);
    void renderOcclusion();
    void renderLighting(const QMatrix4x4 &view);
    void bindInput(int unit, GLuint texture);
    void screenPass(GLuint framebuffer, QOpenGLShaderProgram &program);
    void updateCamera();
    QVector3D forward() const;

    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

    QOpenGLShaderProgram geometry_, ssao_, bilateral_, lighting_;
    GLuint vao_ = 0, vbo_ = 0, ibo_ = 0;
    GLsizei modelIndices_ = 0;
    enum Texture { Surface, Depth, RawAO, HorizontalAO, FilteredAO, TextureCount };
    enum Target { Geometry, Occlusion, Horizontal, Filtered, TargetCount };
    std::array<GLuint, TextureCount> textures_{};
    std::array<GLuint, TargetCount> targets_{};
    QSize targetSize_;
    QMatrix4x4 projection_;
    std::chrono::steady_clock::time_point lastCameraUpdate_ = std::chrono::steady_clock::now();
    QSet<int> keys_;
    QVector3D camera_, modelSize_;
    float yaw_ = 0.f, pitch_ = 0.f;
    std::optional<QPointF> lastDragPosition_;
};
