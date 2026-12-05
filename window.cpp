#include "window.h"
#include "scene.h"

#include <QColor>
#include <QFile>
#include <QFocusEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>

#ifdef Q_OS_MACOS
#include <Carbon/Carbon.h>
#endif

namespace {
int cameraKey(const QKeyEvent &event)
{
    if (event.key() == Qt::Key_Shift || event.key() == Qt::Key_Escape)
        return event.key();

#if defined(Q_OS_MACOS)
    // Cocoa's physical A key has code zero, also the default for synthetic events.
    if (event.spontaneous() || event.nativeVirtualKey() != 0) {
        switch (event.nativeVirtualKey()) {
        case kVK_ANSI_W: return Qt::Key_W;
        case kVK_ANSI_A: return Qt::Key_A;
        case kVK_ANSI_S: return Qt::Key_S;
        case kVK_ANSI_D: return Qt::Key_D;
        case kVK_ANSI_Q: return Qt::Key_Q;
        case kVK_ANSI_E: return Qt::Key_E;
        case kVK_ANSI_R: return Qt::Key_R;
        default: return Qt::Key_unknown;
        }
    }
#elif defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    quint32 scan = event.nativeScanCode();
#ifdef Q_OS_LINUX
    // Qt's X11 and Wayland backends use XKB keycodes (evdev code + 8).
    const auto platform = QGuiApplication::platformName();
    scan = (platform == "xcb" || platform.startsWith("wayland")) && scan >= 8 ? scan - 8 : 0;
#endif
    if (scan != 0) {
        switch (scan) {
        case 0x11: return Qt::Key_W;
        case 0x1e: return Qt::Key_A;
        case 0x1f: return Qt::Key_S;
        case 0x20: return Qt::Key_D;
        case 0x10: return Qt::Key_Q;
        case 0x12: return Qt::Key_E;
        case 0x13: return Qt::Key_R;
        default: return Qt::Key_unknown;
        }
    }
#endif
    for (const auto key : {Qt::Key_W, Qt::Key_A, Qt::Key_S, Qt::Key_D, Qt::Key_Q, Qt::Key_E, Qt::Key_R})
        if (event.key() == key) return key;
    return Qt::Key_unknown;
}

QByteArray shaderSource(const QString &name)
{
    QFile file(":/shaders/" + name);
    if (!file.open(QIODevice::ReadOnly))
        throw std::runtime_error("Cannot open shader " + name.toStdString());
    return file.readAll();
}

void buildProgram(QOpenGLShaderProgram &program, const QString &vertex, const QString &fragment)
{
    QByteArray source = shaderSource(fragment);
    source.replace("#include \"depth.glsl\"", shaderSource("depth.glsl"));
    if (!program.addShaderFromSourceCode(QOpenGLShader::Vertex, shaderSource(vertex)) ||
        !program.addShaderFromSourceCode(QOpenGLShader::Fragment, source) || !program.link())
        throw std::runtime_error(program.log().toStdString());
}

QVector3D direction(float azimuth, float elevation)
{
    const float a = qDegreesToRadians(azimuth), e = qDegreesToRadians(elevation);
    return {std::cos(a) * std::cos(e), std::sin(e), std::sin(a) * std::cos(e)};
}
}

Window::Window()
{
    setFocusPolicy(Qt::StrongFocus);
}

Window::~Window()
{
    if (!context() || !vao_) return;
    makeCurrent();
    glDeleteFramebuffers(TargetCount, targets_.data());
    glDeleteTextures(TextureCount, textures_.data());
    glDeleteBuffers(1, &ibo_);
    glDeleteBuffers(1, &vbo_);
    glDeleteVertexArrays(1, &vao_);
    doneCurrent();
}

void Window::onInit()
{
    buildProgram(geometry_, "geometry.vert", "geometry.frag");
    buildProgram(ssao_, "screen.vert", "ssao.frag");
    buildProgram(bilateral_, "screen.vert", "bilateral.frag");
    buildProgram(lighting_, "screen.vert", "lighting.frag");
    for (auto *program : {&ssao_, &bilateral_, &lighting_}) {
        program->bind();
        program->setUniformValue("depthMap", 0);
        program->setUniformValue("surfaceMap", 1);
        if (program != &ssao_) program->setUniformValue("aoMap", 2);
        program->release();
    }

    constexpr size_t maxKernelSamples = 64;
    constexpr float minDirectionZ = 0.04f;       // Keep directions above the tangent plane.
    constexpr float minRadiusFraction = 0.12f;   // Fraction of the SSAO radius.
    constexpr float goldenAngleRadians = 2.39996323f;
    // Steps based on the plastic constant spread out even the first few samples.
    constexpr double heightSequenceStep = 0.754877666;
    constexpr double radiusSequenceStep = 0.569840296;

    std::array<QVector3D, maxKernelSamples> kernel;
    for (size_t i = 0; i < kernel.size(); ++i) {
        const auto sampleNumber = i + 1;
        const double heightSample = std::fmod(sampleNumber * heightSequenceStep, 1.0);
        const float z = minDirectionZ + (1.f - minDirectionZ) * heightSample;
        const float angle = sampleNumber * goldenAngleRadians;
        const float radial = std::sqrt(1.f - z * z);
        const QVector3D direction(radial * std::cos(angle), radial * std::sin(angle), z);

        const float radiusSample = std::fmod(sampleNumber * radiusSequenceStep, 1.0);
        // Squaring the sample puts more checks close to the surface.
        const float radiusFraction = minRadiusFraction + (1.f - minRadiusFraction) * radiusSample * radiusSample;
        kernel[i] = direction * radiusFraction;
    }
    ssao_.bind();
    ssao_.setUniformValueArray("kernel", kernel.data(), int(kernel.size()));
    ssao_.release();

    Scene mesh = loadColiseum();
    if (modelSize_.isNull()) {
        modelSize_ = mesh.modelSize;
        resetCamera();
    }
    modelIndices_ = GLsizei(mesh.indices.size());
    const auto floor = static_cast<std::uint32_t>(mesh.vertices.size());
    constexpr float floorHalfSize = 30.f;
    constexpr float floorHeight = -0.005f;
    for (const QVector3D &p : {QVector3D(-floorHalfSize, floorHeight, -floorHalfSize),
                               QVector3D(-floorHalfSize, floorHeight,  floorHalfSize),
                               QVector3D( floorHalfSize, floorHeight,  floorHalfSize),
                               QVector3D( floorHalfSize, floorHeight, -floorHalfSize)})
        mesh.vertices.push_back({p, {0, 1, 0}});
    for (auto index : {0, 1, 2, 0, 2, 3}) mesh.indices.push_back(floor + index);

    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, mesh.vertices.size() * sizeof(Vertex), mesh.vertices.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &ibo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, mesh.indices.size() * sizeof(std::uint32_t), mesh.indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void *>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void *>(offsetof(Vertex, angle)));
    glBindVertexArray(0);
    glGenFramebuffers(TargetCount, targets_.data());
    glGenTextures(TextureCount, textures_.data());
}

void Window::onResize(size_t width, size_t height)
{
    createTargets(QSize(int(width), int(height)));
}

void Window::createTargets(QSize size)
{
    if (targetSize_ == size) return;
    targetSize_ = size;
    projection_.setToIdentity();
    const float aspect = float(size.width()) / size.height();
    // Keep the full arcade in the opening view even with a narrow viewport.
    const float halfFov = std::atan(std::tan(qDegreesToRadians(21.5f)) * std::max(1.f, 1.26f / aspect));
    projection_.perspective(2.f * qRadiansToDegrees(halfFov), aspect, 0.05f, 100.f);
    for (int i = 0; i < TextureCount; ++i) {
        GLenum format = GL_RED, internal = GL_R16F, type = GL_FLOAT;
        if (i == Surface) { format = GL_RGBA; internal = GL_RGBA16F; }
        if (i == Depth) { format = GL_DEPTH_COMPONENT; internal = GL_DEPTH_COMPONENT24; type = GL_UNSIGNED_INT; }
        glBindTexture(GL_TEXTURE_2D, textures_[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, internal, size.width(), size.height(), 0, format, type, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    const Texture output[] = {Surface, RawAO, HorizontalAO, FilteredAO};
    for (int i = 0; i < TargetCount; ++i) {
        glBindFramebuffer(GL_FRAMEBUFFER, targets_[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textures_[output[i]], 0);
        if (i == Geometry)
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, textures_[Depth], 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Incomplete render framebuffer");
    }
    glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
}

void Window::renderGeometry(const QMatrix4x4 &view)
{
    glBindFramebuffer(GL_FRAMEBUFFER, targets_[Geometry]);
    glEnable(GL_DEPTH_TEST);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    geometry_.bind();
    geometry_.setUniformValue("view", view);
    geometry_.setUniformValue("projection", projection_);
    geometry_.setUniformValue("morph", settings.morph / 100.f);
    geometry_.setUniformValue("material", 1.f);
    glDrawElements(GL_TRIANGLES, modelIndices_, GL_UNSIGNED_INT, nullptr);
    geometry_.setUniformValue("morph", 0.f);
    geometry_.setUniformValue("material", 0.f);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT,
                   reinterpret_cast<void *>(size_t(modelIndices_) * sizeof(std::uint32_t)));
    glDisable(GL_DEPTH_TEST);
}

void Window::bindInput(int unit, GLuint texture)
{
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, texture);
}

void Window::screenPass(GLuint framebuffer, QOpenGLShaderProgram &program)
{
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    program.setUniformValue("projection", projection_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void Window::renderOcclusion()
{
    ssao_.bind();
    ssao_.setUniformValue("sampleCount", settings.samples);
    ssao_.setUniformValue("radius", settings.radius / 100.f);
    ssao_.setUniformValue("bias", settings.bias / 1000.f);
    screenPass(targets_[Occlusion], ssao_);

    if (settings.displayMode == 2 || settings.filterRadius == 0) return;
    bilateral_.bind();
    bilateral_.setUniformValue("filterRadius", settings.filterRadius);
    bilateral_.setUniformValue("depthSigma", settings.filterDepth / 100.f);
    bindInput(2, textures_[RawAO]);
    bilateral_.setUniformValue("texelStep", QVector2D(1.f / targetSize_.width(), 0));
    screenPass(targets_[Horizontal], bilateral_);
    bindInput(2, textures_[HorizontalAO]);
    bilateral_.setUniformValue("texelStep", QVector2D(0, 1.f / targetSize_.height()));
    screenPass(targets_[Filtered], bilateral_);
}

void Window::renderLighting(const QMatrix4x4 &view)
{
    lighting_.bind();
    const auto sun = direction(settings.sunAzimuth, settings.sunElevation);
    const auto spot = direction(settings.spotAzimuth, 48.f) * 3.9f;
    const auto aim = (QVector3D(0, 0.45f, 0) - spot).normalized();
    lighting_.setUniformValue("sunDirection", view.mapVector(sun));
    lighting_.setUniformValue("spotPosition", view.map(spot));
    lighting_.setUniformValue("spotDirection", view.mapVector(aim));
    lighting_.setUniformValue("spotCosines", QVector2D(std::cos(qDegreesToRadians(settings.spotCone * .74f)),
                                                       std::cos(qDegreesToRadians(float(settings.spotCone)))));
    lighting_.setUniformValue("sunIntensity", settings.sunEnabled ? settings.sunPower / 100.f : 0.f);
    lighting_.setUniformValue("spotIntensity", settings.spotEnabled ? settings.spotPower / 100.f : 0.f);
    lighting_.setUniformValue("shininess", float(settings.shininess));
    const QColor stone = QColor::fromHsvF(settings.stoneHue / 360.f, 1.f - 0.28f / 0.72f, 0.72f);
    lighting_.setUniformValue("stoneAlbedo", QVector3D(stone.redF(), stone.greenF(), stone.blueF()));
    lighting_.setUniformValue("displayMode", settings.displayMode);
    bindInput(2, textures_[settings.displayMode == 2 || settings.filterRadius == 0 ? RawAO : FilteredAO]);
    screenPass(defaultFramebufferObject(), lighting_);
}

void Window::onRender()
{
    // Also catches a device-pixel-ratio change when moving between monitors.
    createTargets(QSize(qMax(1, qRound(width() * devicePixelRatioF())),
                        qMax(1, qRound(height() * devicePixelRatioF()))));
    glViewport(0, 0, targetSize_.width(), targetSize_.height());
    updateCamera();
    QMatrix4x4 view;
    view.lookAt(camera_, camera_ + forward(), {0, 1, 0});
    glBindVertexArray(vao_);
    renderGeometry(view);
    bindInput(0, textures_[Depth]);
    bindInput(1, textures_[Surface]);
    if (settings.displayMode != 1) renderOcclusion();
    renderLighting(view);
    glBindVertexArray(0);
    lighting_.release();
    update();
}

void Window::resetCamera()
{
    const float arenaWidth = std::max(modelSize_.x(), modelSize_.z());
    const QVector3D arenaCenter(0, modelSize_.y() / 2, 0);
    // Two arena widths back leaves room for the straight arcade.
    const QVector3D offset(0, 2 * modelSize_.y(), -2 * arenaWidth);
    camera_ = arenaCenter + offset;
    yaw_ = 90.f;  // Face along the positive Z axis.
    pitch_ = qRadiansToDegrees(std::atan2(-offset.y(), -offset.z()));
    keys_.clear();
    update();
}

QVector3D Window::forward() const { return direction(yaw_, pitch_); }

void Window::updateCamera()
{
    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - lastCameraUpdate_).count();
    lastCameraUpdate_ = now;
    if (keys_.isEmpty()) return;
    const auto ahead = forward();
    const auto right = QVector3D::crossProduct(ahead, {0, 1, 0}).normalized();
    QVector3D movement = ahead * (int(keys_.contains(Qt::Key_W)) - int(keys_.contains(Qt::Key_S)))
                       + right * (int(keys_.contains(Qt::Key_D)) - int(keys_.contains(Qt::Key_A)));
    movement.setY(movement.y() + int(keys_.contains(Qt::Key_E)) - int(keys_.contains(Qt::Key_Q)));
    camera_ += movement.normalized() * dt * (keys_.contains(Qt::Key_Shift) ? 6.f : 2.f);
}

void Window::keyPressEvent(QKeyEvent *event)
{
    const auto key = cameraKey(*event);
    if (key == Qt::Key_R) resetCamera();
    else if (key == Qt::Key_Escape) lastDragPosition_.reset();
    else if (key != Qt::Key_unknown && !event->isAutoRepeat()) {
        updateCamera();
        keys_.insert(key);
    }
}

void Window::keyReleaseEvent(QKeyEvent *event)
{
    const auto key = cameraKey(*event);
    if (!event->isAutoRepeat() && keys_.contains(key)) {
        updateCamera();
        keys_.remove(key);
    }
}

void Window::mousePressEvent(QMouseEvent *event)
{
    setFocus();
    if (event->button() == Qt::LeftButton)
        lastDragPosition_ = event->position();
}

void Window::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) lastDragPosition_.reset();
}

void Window::mouseMoveEvent(QMouseEvent *event)
{
    if (!lastDragPosition_ || !event->buttons().testFlag(Qt::LeftButton)) return;
    const QPointF delta = event->position() - *lastDragPosition_;
    lastDragPosition_ = event->position();
    constexpr float degreesPerPixel = 0.08f;
    yaw_ += float(delta.x()) * degreesPerPixel;
    pitch_ = std::clamp(pitch_ - float(delta.y()) * degreesPerPixel, -89.f, 89.f);
}

void Window::focusOutEvent(QFocusEvent *event)
{
    keys_.clear();
    lastDragPosition_.reset();
    OpenGLWidget::focusOutEvent(event);
}
