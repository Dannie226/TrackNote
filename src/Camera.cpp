#include "./Camera.hpp"

Camera::Camera(Vector2 position, Vector2 size)
    : position(position), size(size) {}

Vector2 Camera::GetSize() const { return size; }

void Camera::SetSize(Vector2 size) { this->size = size; }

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

    return local + position;
}

Vector2 Camera::WorldSpaceToLocal(Vector2 world) const {
    world -= position;

    world.x /= size.x / 2;
    world.y /= size.y / 2;

    return world;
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
