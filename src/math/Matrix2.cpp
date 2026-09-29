#include "./Matrix2.hpp"

Matrix2::Matrix2(): elements {
    1.0, 0.0,
    0.0, 1.0
} { }

Matrix2::Matrix2(double v): elements {
    v, 0.0,
    0.0, v
} { }

Matrix2::Matrix2(
        double m00, double m01,
        double m10, double m11
): elements {
    m00, m10,
    m01, m11
} {}

const double* Matrix2::GetPointer() const {
    return elements;
}

double* Matrix2::GetPointer() {
    return elements;
}

Matrix2& Matrix2::operator+=(const Matrix2& m) {
    for (size_t i = 0; i < 4; i++) {
        elements[i] += m.elements[i];
    }

    return *this;
}

Matrix2& Matrix2::operator-=(const Matrix2& m) {
    for (size_t i = 0; i < 4; i++) {
        elements[i] -= m.elements[i];
    }

    return *this;
}

Matrix2& Matrix2::operator*=(double s) {
    for (size_t i = 0; i < 4; i++) {
        elements[i] *= s;
    }

    return *this;
}

Matrix2& Matrix2::operator*=(const Matrix2& m) {
    double a00 = elements[0], a01 = elements[2],
           a10 = elements[1], a11 = elements[3];

    double b00 = m.elements[0], b01 = m.elements[2],
           b10 = m.elements[1], b11 = m.elements[3];

    elements[0] = a00 * b00 + a01 * b10;
    elements[2] = a00 * b01 + a01 * b11;

    elements[1] = a10 * b00 + a11 * b10;
    elements[2] = a10 * b01 + a11 * b11;

    return *this;
}

Vector2 Matrix2::GetRow(size_t i) {
    switch (i) {
        case 0:
            return Vector2(elements[0], elements[2]);

        case 1:
            return Vector2(elements[1], elements[3]);

        default:
            return Vector2();
    }
}

Vector2 Matrix2::GetColumn(size_t i) {
    switch (i) {
        case 0:
            return Vector2(elements[0], elements[1]);

        case 1:
            return Vector2(elements[2], elements[3]);

        default:
            return Vector2();
    }
}

double Matrix2::Determinant() {
    double a00 = elements[0], a01 = elements[2],
           a10 = elements[1], a11 = elements[3];

    return a00 * a11 - a10 * a01;
}

void Matrix2::Invert() {
    double a00 = elements[0], a01 = elements[2],
           a10 = elements[1], a11 = elements[3];

    double det = a00 * a11 - a10 * a01;

    if (det == 0.0) {
        return;
    }

    det = 1.0 / det;

    elements[0] = a11 * det;
    elements[1] = a10 * det;
    elements[2] = a01 * det;
    elements[3] = a00 * det;

    return;
}

Matrix2 operator+(const Matrix2& a, const Matrix2& b) {
    Matrix2 c = a;
    c += b;

    return c;
}

Matrix2 operator-(const Matrix2& a, const Matrix2& b) {
    Matrix2 c = a;
    c -= b;

    return c;
}

Matrix2 operator*(const Matrix2& a, const Matrix2& b) {
    Matrix2 c = a;
    c *= b;
    return c;
}

Matrix2 operator*(const Matrix2& m, double s) {
    Matrix2 c = m;
    c *= s;
    return c;
}

Vector2 operator*(const Matrix2& m, Vector2 v) {
    return Vector2(
        m.elements[0] * v.x + m.elements[2] * v.y,
        m.elements[1] * v.x + m.elements[3] * v.y
    );
}
