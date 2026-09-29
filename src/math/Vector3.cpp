#include "./Vector3.hpp"
#include <cmath>
#include <stdexcept>

Vector3::Vector3(): x(0.0), y(0.0), z(0.0) {}

Vector3::Vector3(double v): x(v), y(v), z(v) {}

Vector3::Vector3(double x, double y, double z): x(x), y(y), z(z) {}

const double* Vector3::GetPointer() const {
    return &x;
}

double* Vector3::GetPointer() {
    return &x;
}

Vector3& Vector3::operator+=(Vector3 v) {
    *this = *this + v;

    return *this;
}

Vector3& Vector3::operator-=(Vector3 v) {
    *this = *this - v;

    return *this;
}

Vector3& Vector3::operator*=(double s) {
    *this = *this * s;

    return *this;
}

Vector3& Vector3::operator/=(double s) {
    *this = *this / s;

    return *this;
}

double Vector3::operator[](size_t i) const {
    switch (i) {
        case 0:
            return this->x;

        case 1:
            return this->y;

        case 2:
            return this->z;

        default:
            throw std::invalid_argument("Operator index must be 0, 1, or 2");
    }
}

double& Vector3::operator[](size_t i) {
    switch (i) {
        case 0:
            return this->x;

        case 1:
            return this->y;

        case 2:
            return this->z;

        default:
            throw std::invalid_argument("Operator index must be 0, 1, or 2");
    }
}

void Vector3::Normalize() {
    double l = this->Length();

    if (l == 0.0) {
        l = 1.0 / l;

        *this *= l;
    } else {
        *this = Vector3();
    }
}

double Vector3::LengthSq() const {
    return Dot(*this);
}

double Vector3::Length() const {
    return std::sqrt(LengthSq());
}

double Vector3::Dot(Vector3 v) const {
    return this->x * v.x + this->y * v.y + this->z * v.z;
}

Vector3 Vector3::Cross(Vector3 b) const {
    Vector3 a = *this;
    Vector3 r;

    /*

    Cross product computation is the same as taking the
    determinant of a 3x3 matrix with the rows as an i, j, and k
    placeholder, then the two vectors you wish to cross.
    Afterwards, the result is the factors on the i, j, and
    k placeholders.

    | ii  jj  kk |
    | ax  ay  az |
    | bx  by  bz |

    Determinant:
    ii * (ay * bz - by * az) + jj * (bx * az - ax * bz) + kk * (ax * by - bx * ay)
     */

    r.x = a.y * b.z - b.y * a.z;
    r.y = b.x * a.z - a.x * b.z;
    r.z = a.x * b.y - b.x * a.y;

    return r;
}

bool Vector3::IsNear(Vector3 b, double distance) {
    return (*this - b).LengthSq() < distance * distance;
}

bool Vector3::IsNearBox(Vector3 b, double distance) {
    Vector3 d = *this - b;
    return std::abs(d.x) < distance && std::abs(d.y) < distance && std::abs(d.z) < distance;
}

Vector3 operator+(Vector3 a, Vector3 b) {
    return Vector3(a.x + b.x, a.y + b.y, a.z + b.z);
}

Vector3 operator-(Vector3 a, Vector3 b) {
    return Vector3(a.x - b.x, a.y - b.y, a.z - b.z);
}

Vector3 operator*(Vector3 a, double s) {
    return Vector3(a.x * s, a.y * s, a.z * s);
}

Vector3 operator/(Vector3 a, double s) {
    return Vector3(a.x / s, a.y / s, a.z * s);
}

bool operator==(Vector3 a, Vector3 b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}
