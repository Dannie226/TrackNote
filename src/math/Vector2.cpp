#include "./Vector2.hpp"
#include <cmath>
#include <stdexcept>

Vector2::Vector2(): x(0.0), y(0.0) {}

Vector2::Vector2(double v): x(v), y(v) {}

Vector2::Vector2(double x, double y): x(x), y(y) {}

const double* Vector2::GetPointer() const {
    return &x;
}

double* Vector2::GetPointer() {
    return &x;
}

Vector2& Vector2::operator+=(Vector2 v) {
    *this = *this + v;

    return *this;
}

Vector2& Vector2::operator-=(Vector2 v) {
    *this = *this - v;

    return *this;
}

Vector2& Vector2::operator*=(double s) {
    *this = *this * s;

    return *this;
}

Vector2& Vector2::operator/=(double s) {
    *this = *this / s;

    return *this;
}

double Vector2::operator[](size_t i) const {
    switch (i) {
        case 0:
            return this->x;

        case 1:
            return this->y;

        default:
            throw std::invalid_argument("Operator index must be 0 or 1");
    }
}

double& Vector2::operator[](size_t i) {
    switch (i) {
        case 0:
            return this->x;

        case 1:
            return this->y;

        default:
            throw std::invalid_argument("Operator index must be 0 or 1");
    }
}

void Vector2::Normalize() {
    double l = this->Length();

    if (l == 0.0) {
        l = 1.0 / l;

        *this *= l;
    } else {
        *this = Vector2();
    }
}

double Vector2::LengthSq() const {
    return Dot(*this);
}

double Vector2::Length() const {
    return std::sqrt(LengthSq());
}

double Vector2::Dot(Vector2 v) const {
    return this->x * v.x + this->y * v.y;
}

double Vector2::Cross(Vector2 v) const {
    return this->x * v.y - this->y * v.x;
}

bool Vector2::IsNear(Vector2 b, double distance) {
    return (*this - b).LengthSq() < distance * distance;
}

bool Vector2::IsNearBox(Vector2 b, double distance) {
    Vector2 d = *this - b;
    return std::abs(d.x) < distance && std::abs(d.y) < distance;
}

Vector2 operator+(Vector2 a, Vector2 b) {
    return Vector2(a.x + b.x, a.y + b.y);
}

Vector2 operator-(Vector2 a, Vector2 b) {
    return Vector2(a.x - b.x, a.y - b.y);
}

Vector2 operator*(Vector2 a, double s) {
    return Vector2(a.x * s, a.y * s);
}

Vector2 operator/(Vector2 a, double s) {
    return Vector2(a.x / s, a.y / s);
}

bool operator==(Vector2 a, Vector2 b) {
    return a.x == b.x && a.y == b.y;
}
