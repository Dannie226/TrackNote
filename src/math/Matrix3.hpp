#pragma once

#include <cstddef>

#include "Vector2.hpp"
#include "Vector3.hpp"

struct Matrix3 {
    double elements[9];

    Matrix3();
    Matrix3(double v);

    /*
     * Initializes the matrix with the
     * given values.
     * Matrix values are in row major
     * order, stored internally in column
     * major order
     */
    Matrix3(
        double m00, double m01, double m02,
        double m10, double m11, double m12,
        double m20, double m21, double m22
    );

    /*
     * Gets the pointer to the first element in the matrix.
     * This can be used as an array of 9 elements.
     * Elements are stored in column major order
     */
    const double* GetPointer() const;

    /*
     * Gets the pointer to the first element in the matrix.
     * This can be used as an array of 9 elements.
     * Elements are stored in column major order
     */
    double* GetPointer();

    Matrix3& operator+=(const Matrix3& m);
    Matrix3& operator-=(const Matrix3& m);
    Matrix3& operator*=(double s);
    Matrix3& operator*=(const Matrix3& m);

    /*
     * Gets row i of the matrix.
     * If i >= 3 (0 is the first row),
     * then the zero vector will be
     * returned
     */
    Vector3 GetRow(size_t i);

    /*
     * Gets column i of the matrix.
     * If i >= 3 (0 is the first row),
     * then the zero vector will be
     * returned
     */
    Vector3 GetColumn(size_t i);

    /*
     * Computes the determinant of the matrix
     */
    double Determinant();

    /*
     * Computes the inverse of the matrix.
     * If the matrix is non-invertible, then
     * the matrix is unchanged
     */
    void Invert();

    /*
     * Turns this matrix into a translation matrix
     */
    void MakeTranslation(Vector2 p);

    /*
     * Turns this matrix into a scale matrix
     */
    void MakeScale(Vector2 s);

    /*
     * Turns this matrix into a rotation matrix
     */
    void MakeRotation(double a);

    /*
     * Turn this matrix into an orthographic
     * projection matrix
     */
    void MakeOrthographic(double top, double bottom, double left, double right);
};

Matrix3 operator+(const Matrix3& a, const Matrix3& b);
Matrix3 operator-(const Matrix3& a, const Matrix3& b);
Matrix3 operator*(const Matrix3& a, const Matrix3& b);
Matrix3 operator*(const Matrix3& m, double s);

Vector3 operator*(const Matrix3& m, Vector3 v);
