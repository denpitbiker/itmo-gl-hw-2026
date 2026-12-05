#include "scene.h"

#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#include "third_party/tinygltf/tiny_gltf.h"

#include <QFile>
#include <QMatrix4x4>
#include <QQuaternion>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace {

struct Attribute {
    const unsigned char *data;
    size_t stride;
    size_t count;
    int component;
};

Attribute attribute(const tinygltf::Model &model, int index, int type)
{
    const auto &a = model.accessors.at(index);
    const auto &view = model.bufferViews.at(a.bufferView);
    const auto &buffer = model.buffers.at(view.buffer).data;
    const int stride = a.ByteStride(view);
    const size_t element = tinygltf::GetComponentSizeInBytes(a.componentType)
                         * tinygltf::GetNumComponentsInType(type);
    if (a.type != type || stride <= 0 || !element || !a.count ||
        view.byteOffset > buffer.size() || view.byteLength > buffer.size() - view.byteOffset ||
        a.byteOffset > view.byteLength || element > view.byteLength - a.byteOffset ||
        a.count - 1 > (view.byteLength - a.byteOffset - element) / size_t(stride))
        throw std::runtime_error("Invalid glTF accessor");
    return {buffer.data() + view.byteOffset + a.byteOffset, size_t(stride), a.count, a.componentType};
}

QVector3D vectorAt(const Attribute &attribute, size_t i)
{
    float xyz[3];
    std::memcpy(xyz, attribute.data + i * attribute.stride, sizeof(xyz));
    return {xyz[0], xyz[1], xyz[2]};
}

void appendPrimitive(Scene &scene, const tinygltf::Model &model,
                     const tinygltf::Primitive &primitive, const QMatrix4x4 &world)
{
    const auto positions = attribute(model, primitive.attributes.at("POSITION"), TINYGLTF_TYPE_VEC3);
    const auto normals = attribute(model, primitive.attributes.at("NORMAL"), TINYGLTF_TYPE_VEC3);
    const auto indices = attribute(model, primitive.indices, TINYGLTF_TYPE_SCALAR);
    if (primitive.mode != TINYGLTF_MODE_TRIANGLES || positions.count != normals.count ||
        positions.component != TINYGLTF_COMPONENT_TYPE_FLOAT || normals.component != positions.component)
        throw std::runtime_error("Expected indexed triangles with float positions and normals");

    const auto base = static_cast<std::uint32_t>(scene.vertices.size());
    const QMatrix4x4 normalMatrix = world.inverted().transposed();
    for (size_t i = 0; i < positions.count; ++i)
        scene.vertices.push_back({world.map(vectorAt(positions, i)),
                                  normalMatrix.mapVector(vectorAt(normals, i)).normalized()});
    for (size_t i = 0; i < indices.count; ++i) {
        const auto *p = indices.data + i * indices.stride;
        std::uint32_t index;
        switch (indices.component) {
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: index = *p; break;
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: index = qFromLittleEndian<quint16>(p); break;
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT: index = qFromLittleEndian<quint32>(p); break;
        default: throw std::runtime_error("Unsupported glTF index type");
        }
        if (index >= positions.count)
            throw std::runtime_error("Invalid glTF vertex index");
        scene.indices.push_back(base + index);
    }
}

void appendNode(Scene &scene, const tinygltf::Model &model, int index, QMatrix4x4 world)
{
    const auto &node = model.nodes.at(index);
    if (node.matrix.size() == 16) {
        QMatrix4x4 local;
        std::copy(node.matrix.begin(), node.matrix.end(), local.data());
        world *= local;
    } else {
        if (node.translation.size() == 3)
            world.translate(node.translation[0], node.translation[1], node.translation[2]);
        if (node.rotation.size() == 4)
            world.rotate(QQuaternion(node.rotation[3], node.rotation[0], node.rotation[1], node.rotation[2]));
        if (node.scale.size() == 3)
            world.scale(node.scale[0], node.scale[1], node.scale[2]);
    }
    if (node.mesh >= 0) {
        for (const auto &primitive : model.meshes.at(node.mesh).primitives)
            appendPrimitive(scene, model, primitive, world);
    }
    for (int child : node.children)
        appendNode(scene, model, child, world);
}

// atan2 jumps from +pi to -pi behind the arena. Cut the triangles that
// straddle that ray so the two ends can open without a triangle between them.
void cutOpeningSeam(Scene &scene)
{
    constexpr float pi = 3.14159265f;
    for (auto &v : scene.vertices)
        v.angle = std::atan2(v.position.x(), -v.position.z());

    std::vector<std::uint32_t> indices;
    indices.reserve(scene.indices.size());
    for (size_t i = 0; i < scene.indices.size(); i += 3) {
        const auto a = scene.indices[i], b = scene.indices[i+1], c = scene.indices[i+2];
        const std::array<Vertex, 3> triangle{scene.vertices[a], scene.vertices[b], scene.vertices[c]};
        const auto angles = {triangle[0].angle, triangle[1].angle, triangle[2].angle};
        if (std::max(angles) - std::min(angles) <= pi) {
            indices.insert(indices.end(), {a, b, c});
            continue;
        }

        for (float side : {-1.f, 1.f}) {
            std::array<Vertex, 4> polygon;
            size_t count = 0;
            for (size_t j = 0; j < 3; ++j) {
                Vertex from = triangle[j];
                const Vertex &to = triangle[(j + 1) % 3];
                float x = from.position.x(), nextX = to.position.x();
                if (side * x >= 0.f) {
                    if (x == 0.f && from.position.z() > 0.f) from.angle = side * pi;
                    polygon[count++] = from;
                }
                if (x * nextX < 0.f) {
                    float t = x / (x - nextX);
                    Vertex cut{from.position + t * (to.position - from.position),
                               from.normal + t * (to.normal - from.normal)};
                    cut.position.setX(0.f);
                    cut.angle = cut.position.z() > 0.f ? side * pi : 0.f;
                    polygon[count++] = cut;
                }
            }
            if (count < 3) continue;
            const auto base = static_cast<std::uint32_t>(scene.vertices.size());
            scene.vertices.insert(scene.vertices.end(), polygon.begin(), polygon.begin() + count);
            indices.insert(indices.end(), {base, base + 1, base + 2});
            if (count == 4) indices.insert(indices.end(), {base, base + 2, base + 3});
        }
    }
    scene.indices.swap(indices);
}
}

Scene loadColiseum()
{
    QFile file(":/models/coliseum.glb");
    if (!file.open(QIODevice::ReadOnly))
        throw std::runtime_error("Cannot open the bundled Colosseum model");
    const QByteArray bytes = file.readAll();
    tinygltf::Model model;
    tinygltf::TinyGLTF loader;
    std::string error, warning;
    if (!loader.LoadBinaryFromMemory(&model, &error, &warning,
            reinterpret_cast<const unsigned char *>(bytes.constData()), unsigned(bytes.size())))
        throw std::runtime_error("Cannot read glTF: " + error);

    Scene scene;
    for (int root : model.scenes.at(std::max(0, model.defaultScene)).nodes)
        appendNode(scene, model, root, QMatrix4x4());
    if (scene.vertices.empty() || scene.indices.empty())
        throw std::runtime_error("Empty glTF scene");

    QVector3D low = scene.vertices.front().position, high = low;
    for (const auto &vertex : scene.vertices) {
        for (int axis = 0; axis < 3; ++axis) {
            low[axis] = std::min(low[axis], vertex.position[axis]);
            high[axis] = std::max(high[axis], vertex.position[axis]);
        }
    }
    const QVector3D origin((low.x() + high.x()) / 2, low.y(), (low.z() + high.z()) / 2);
    const float scale = 4.f / std::max(high.x() - low.x(), high.z() - low.z());
    scene.modelSize = (high - low) * scale;
    for (auto &vertex : scene.vertices)
        vertex.position = (vertex.position - origin) * scale;
    cutOpeningSeam(scene);
    return scene;
}
