#pragma once

#include <QVector3D>
#include <cstdint>
#include <vector>

struct Vertex {
    QVector3D position;
    QVector3D normal;
    float angle = 0.f;
};

struct Scene {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    QVector3D modelSize;
};

// The GLB is embedded in the application so the working directory is immaterial.
Scene loadColiseum();
