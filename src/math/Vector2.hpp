#pragma once

#include <cstddef>
struct Vector2 {
    double x;
    double y;

    Vector2();
    Vector2(double v);
    Vector2(double x, double y);

    /*
     * Gets a pointer to the first element of the vector.
     * Can be treated as a two element array of doubles
     */
    const double* GetPointer() const;

    /*
     * Gets a pointer to the first element of the vector.
     * Can be treated as a two element array of doubles
     */
    double* GetPointer();

    Vector2& operator+=(Vector2 v);
    Vector2& operator-=(Vector2 v);
    Vector2& operator*=(double s);
    Vector2& operator/=(double s);
    double& operator[](size_t i);

    /*
     * Returns a normalized version of the given
     * vector
     */
    Vector2 Normalized() const;

    /*
     * Normalizes the vector
     */
    void Normalize();

    /*
     * Computes the squared length of the
     * vector.
     * Is less expensive to compute if the actual
     * length of the vector is not needed
     */
    double LengthSq() const;

    /*
     * Computes the length of the vector
     */
    double Length() const;

    /*
     * Computes the dot product of the
     * two vectors
     */
    double Dot(Vector2 v) const;

    /*
     * Computes the cross product of
     * the two vectors
     */
    double Cross(Vector2 v) const;
};

Vector2 operator+(Vector2 a, Vector2 b);
Vector2 operator-(Vector2 a, Vector2 b);
Vector2 operator*(Vector2 a, double s);
Vector2 operator/(Vector2 a, double s);
bool operator==(Vector2 a, Vector2 b);
