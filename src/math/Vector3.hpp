#pragma once

#include <cstddef>
struct Vector3 {
    double x;
    double y;
    double z;

    Vector3();
    Vector3(double v);
    Vector3(double x, double y, double z);

    /*
     * Gets a pointer to the first element of the vector.
     * Can be treated as a three element array of doubles
     */
    const double* GetPointer() const;

    /*
     * Gets a pointer to the first element of the vector.
     * Can be treated as a three element array of doubles
     */
    double* GetPointer();

    Vector3& operator+=(Vector3 v);
    Vector3& operator-=(Vector3 v);
    Vector3& operator*=(double s);
    Vector3& operator/=(double s);
    double operator[](size_t i) const;
    double& operator[](size_t i);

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
    double Dot(Vector3 v) const;

    /*
     * Computes the cross product of
     * the two vectors
     */
    Vector3 Cross(Vector3 v) const;

    /*
     * Returns whether the two vectors are
     * within distance of eachother (spherical.
     * exclusive)
     */
    bool IsNear(Vector3 b, double distance);

    /*
     * Returns whether the two vectors have all
     * components different by at most distance
     * (exclusive)
     */
    bool IsNearBox(Vector3 b, double distance);
};

Vector3 operator+(Vector3 a, Vector3 b);
Vector3 operator-(Vector3 a, Vector3 b);
Vector3 operator*(Vector3 a, double s);
Vector3 operator/(Vector3 a, double s);
bool operator==(Vector3 a, Vector3 b);
