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
    double operator[](size_t i) const;
    double& operator[](size_t i);

    /*
     * Normalizes the vector
     */
    void Normalize();

    /*
     * Sets the vector to its perpendicular
     * vector in the counter-clockwise direction
     */
    void Perp();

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

    /*
     * Returns whether the two vectors are
     * within distance of eachother (spherical.
     * exclusive)
     */
    bool IsNear(Vector2 b, double distance);

    /*
     * Returns whether the two vectors have all
     * components different by at most distance
     * (exclusive)
     */
    bool IsNearBox(Vector2 b, double distance);
};

Vector2 operator+(Vector2 a, Vector2 b);
Vector2 operator-(Vector2 a, Vector2 b);
Vector2 operator*(Vector2 a, double s);
Vector2 operator/(Vector2 a, double s);
bool operator==(Vector2 a, Vector2 b);
