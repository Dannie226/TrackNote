#include "./Camera.hpp"
#include <cmath>

Camera::Camera(Vector2 position, Vector2 size)
    : position(position), size(size) {}

Vector2 Camera::GetSize() const { return size; }

void Camera::SetSize(Vector2 size) { this->size = size; }

double Camera::GetRotation() const { return rotation; }

void Camera::SetRotation(double rotation) { this->rotation = rotation; }

Vector2 Camera::GetPosition() const { return position; }

void Camera::SetPosition(Vector2 pos) { position = pos; }

void Camera::MoveCamera(Vector2 offset) { position += offset; }

Matrix3 Camera::GetViewProjectionMatrix() const {
    double top = position.y - size.y / 2;
    double bottom = position.y + size.y / 2;

    double left = position.x - size.x / 2;
    double right = position.x + size.x / 2;

    Matrix3 m;

    m.MakeOrthographic(top, bottom, left, right);

    return m;
}

Vector2 Camera::LocalToWorldSpace(Vector2 local) const {
    local.x *= size.x / 2;
    local.y *= size.y / 2;

    double c = std::cos(rotation), s = std::sin(rotation);

    Vector2 rotated;
    rotated.x = local.x * c + local.y * s;
    rotated.y = local.x * -s + local.y * c;

    return rotated + position;
}

Vector2 Camera::WorldSpaceToLocal(Vector2 world) const {
    world -= position;

    double c = std::cos(rotation), s = std::sin(rotation);

    Vector2 rotated;
    rotated.x = world.x * c + world.y * -s;
    rotated.y = world.x * s + world.y * c;

    rotated.x /= size.x / 2;
    rotated.y /= size.y / 2;

    return rotated;
}

void Camera::ZoomAroundPoint(Vector2 local, double widthDelta) {
    double width = size.x;
    double height = size.y;
    double invAspect = height / width;

    local *= 0.5;

    position.x -= widthDelta * 0.5 * local.x;
    position.y += widthDelta * 0.5 * invAspect * local.y;

    size.x += widthDelta;
    size.y += widthDelta * invAspect;
}

void Camera::PanLocal(Vector2 local) {
    // The point under the finger moves with it, so the camera goes the
    // other way, turned into world axes
    local.x *= size.x / 2;
    local.y *= size.y / 2;

    double c = std::cos(rotation), s = std::sin(rotation);
    position.x -= local.x * c + local.y * s;
    position.y -= local.x * -s + local.y * c;
}

void Camera::ZoomAbout(Vector2 local, double factor) {
    if (factor <= 0.0) {
        return;
    }
    Vector2 before = LocalToWorldSpace(local);
    size /= factor;
    position += before - LocalToWorldSpace(local);
}

void Camera::RotateAbout(Vector2 local, double radians) {
    Vector2 before = LocalToWorldSpace(local);
    rotation += radians;
    position += before - LocalToWorldSpace(local);
}
