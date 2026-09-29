#include "./Camera.hpp"

Camera::Camera(Vector2 position, Vector2 size): position(position), size(size) { }

Vector2 Camera::GetSize() const {
    return size;
}

void Camera::SetSize(Vector2 size) {
    this->size = size;
}

Vector2 Camera::GetPosition() const {
    return position;
}

void Camera::SetPosition(Vector2 pos) {
    position = pos;
}

void Camera::MoveCamera(Vector2 offset) {
    position += offset;
}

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
