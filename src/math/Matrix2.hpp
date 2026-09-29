#pragma once

#include <cstddef>

#include "Vector2.hpp"

struct Matrix2 {
    double elements[4];

    Matrix2();
    Matrix2(double v);

    /*
     * Initializes the matrix with the
     * given values.
     * Matrix values are in row major
     * order, stored internally in column
     * major order
     */
    Matrix2(
        double m00, double m01,
        double m10, double m11
    );

    /*
     * Gets the pointer to the first element in the matrix.
     * This can be used as an array of 4 elements.
     * Elements are stored in column major order
     */
    const double* GetPointer() const;

    /*
     * Gets the pointer to the first element in the matrix.
     * This can be used as an array of 4 elements.
     * Elements are stored in column major order
     */
    double* GetPointer();

    Matrix2& operator*=(double s);
    Matrix2& operator+=(const Matrix2& m);
    Matrix2& operator-=(const Matrix2& m);
    Matrix2& operator*=(const Matrix2& m);

    /*
     * Gets row i of the matrix.
     * If i >= 2 (0 is the first row),
     * then the zero vector will be
     * returned
     */
    Vector2 GetRow(size_t i);

    /*
     * Gets column i of the matrix.
     * If i >= 2 (0 is the first row),
     * then the zero vector will be
     * returned
     */
    Vector2 GetColumn(size_t i);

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
};

Matrix2 operator+(const Matrix2& a, const Matrix2& b);
Matrix2 operator-(const Matrix2& a, const Matrix2& b);
Matrix2 operator*(const Matrix2& a, const Matrix2& b);
Matrix2 operator*(const Matrix2& m, double s);

Vector2 operator*(const Matrix2& m, Vector2 v);
