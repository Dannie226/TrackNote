#include "./Matrix3.hpp"
#include "Vector3.hpp"
#include <cmath>

Matrix3::Matrix3(): elements {
    1.0, 0.0, 0.0,
    0.0, 1.0, 0.0,
    0.0, 0.0, 1.0
} { }

Matrix3::Matrix3(double v): elements {
    v, 0.0, 0.0,
    0.0, v, 0.0,
    0.0, 0.0, v
} { }

Matrix3::Matrix3(
        double m00, double m01, double m02,
        double m10, double m11, double m12,
        double m20, double m21, double m22
): elements {
    m00, m10, m20,
    m01, m11, m21,
    m02, m12, m22
} {}

const double* Matrix3::GetPointer() const {
    return elements;
}

double* Matrix3::GetPointer() {
    return elements;
}

Matrix3& Matrix3::operator+=(const Matrix3& m) {
    for (size_t i = 0; i < 9; i++) {
        elements[i] += m.elements[i];
    }

    return *this;
}

Matrix3& Matrix3::operator-=(const Matrix3& m) {
    for (size_t i = 0; i < 9; i++) {
        elements[i] -= m.elements[i];
    }

    return *this;
}

Matrix3& Matrix3::operator*=(double s) {
    for (size_t i = 0; i < 9; i++) {
        elements[i] *= s;
    }

    return *this;
}

Matrix3& Matrix3::operator*=(const Matrix3& m) {
    double a00 = elements[0], a01 = elements[3], a02 = elements[6],
           a10 = elements[1], a11 = elements[4], a12 = elements[7],
           a20 = elements[2], a21 = elements[5], a22 = elements[8];

    double b00 = m.elements[0], b01 = m.elements[3], b02 = m.elements[6],
           b10 = m.elements[1], b11 = m.elements[4], b12 = m.elements[7],
           b20 = m.elements[2], b21 = m.elements[5], b22 = m.elements[8];

    elements[0] = a00 * b00 + a01 * b10 + a02 * b20;
    elements[3] = a00 * b01 + a01 * b11 + a02 * b21;
    elements[6] = a00 * b02 + a01 * b12 + a02 * b22;

    elements[1] = a10 * b00 + a11 * b10 + a12 * b20;
    elements[4] = a10 * b01 + a11 * b11 + a12 * b21;
    elements[7] = a10 * b02 + a11 * b12 + a12 * b22;

    elements[2] = a20 * b00 + a21 * b10 + a22 * b20;
    elements[5] = a20 * b01 + a21 * b11 + a22 * b21;
    elements[8] = a20 * b02 + a21 * b12 + a22 * b22;

    return *this;
}

Vector3 Matrix3::GetRow(size_t i) {
    switch (i) {
        case 0:
            return Vector3(elements[0], elements[3], elements[6]);

        case 1:
            return Vector3(elements[1], elements[4], elements[7]);

        case 2:
            return Vector3(elements[2], elements[5], elements[8]);

        default:
            return Vector3();
    }
}

Vector3 Matrix3::GetColumn(size_t i) {
    switch (i) {
        case 0:
            return Vector3(elements[0], elements[1], elements[2]);

        case 1:
            return Vector3(elements[3], elements[4], elements[5]);

        case 2:
            return Vector3(elements[6], elements[7], elements[8]);

        default:
            return Vector3();
    }
}

double Matrix3::Determinant() {
    double a00 = elements[0], a01 = elements[3], a02 = elements[6],
           a10 = elements[1], a11 = elements[4], a12 = elements[7],
           a20 = elements[2], a21 = elements[5], a22 = elements[8];

    return a00 * (a11 * a22 - a21 * a12) - a01 * (a10 * a22 - a20 * a12) + a02 * (a10 * a21 - a20 * a11);
}

void Matrix3::Invert() {
    double a00 = elements[0], a01 = elements[3], a02 = elements[6],
           a10 = elements[1], a11 = elements[4], a12 = elements[7],
           a20 = elements[2], a21 = elements[5], a22 = elements[8];

    double c00 = a11 * a22 - a21 * a12;
    double c01 = a10 * a22 - a20 * a12;
    double c02 = a10 * a21 - a20 * a11;

    double det = a00 * c00 - a01 * c01 + a02 * c02;

    if (det == 0.0) {
        return;
    }

    double c10 = a01 * a22 - a21 * a02;
    double c11 = a00 * a22 - a20 * a02;
    double c12 = a00 * a21 - a20 * a01;

    double c20 = a01 * a12 - a11 * a02;
    double c21 = a00 * a12 - a10 * a02;
    double c22 = a00 * a11 - a10 * a01;

    det = 1.0 / det;

    elements[0] =  c00 * det;
    elements[1] = -c01 * det;
    elements[2] =  c02 * det;

    elements[3] = -c10 * det;
    elements[4] =  c11 * det;
    elements[5] = -c12 * det;

    elements[6] =  c20 * det;
    elements[7] = -c21 * det;
    elements[8] =  c22 * det;

    return;
}

void Matrix3::MakeTranslation(Vector2 p) {
    *this = Matrix3(
        1.0, 0.0, p.x,
        0.0, 1.0, p.y,
        0.0, 0.0, 1.0
    );
}

void Matrix3::MakeScale(Vector2 s) {
    *this = Matrix3(
        s.x, 0.0, 0.0,
        0.0, s.y, 0.0,
        0.0, 0.0, 1.0
    );
}

void Matrix3::MakeRotation(double a) {
    double c = std::cos(a), s = std::sin(a);

    *this = Matrix3(
          c,  -s, 0.0,
          s,   c, 0.0,
        0.0, 0.0, 1.0
    );
}

void Matrix3::MakeOrthographic(double top, double bottom, double left, double right) {
    double xs = 2.0 / (right - left);
    double ys = 2.0 / (top - bottom);

    double xt = -(left + right) / (right - left);
    double yt = -(top + bottom) / (top - bottom);

    *this = Matrix3(
         xs, 0.0, xt,
        0.0,  ys, yt,
        0.0, 0.0, 1.0
    );
}

Matrix3 operator+(const Matrix3& a, const Matrix3& b) {
    Matrix3 c = a;
    c += b;

    return c;
}

Matrix3 operator-(const Matrix3& a, const Matrix3& b) {
    Matrix3 c = a;
    c -= b;

    return c;
}

Matrix3 operator*(const Matrix3& a, const Matrix3& b) {
    Matrix3 c = a;
    c *= b;
    return c;
}

Matrix3 operator*(const Matrix3& m, double s) {
    Matrix3 c = m;
    c *= s;
    return c;
}

Vector3 operator*(const Matrix3& m, Vector3 v) {
    return Vector3(
        m.elements[0] * v.x + m.elements[3] * v.y + m.elements[6] * v.z,
        m.elements[1] * v.x + m.elements[4] * v.y + m.elements[7] * v.z,
        m.elements[2] * v.x + m.elements[5] * v.y + m.elements[8] * v.z
    );
}
