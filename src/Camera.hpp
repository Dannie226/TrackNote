#include "math/Matrix3.hpp"
#include "math/Vector2.hpp"
#pragma

class Camera {
public:
    Camera(Vector2 position, Vector2 size);

    Vector2 GetSize() const;
    void SetSize(Vector2 pos);

    double GetRotation() const;
    void SetRotation(double rotation);

    Vector2 GetPosition() const;
    void SetPosition(Vector2 pos);
    void MoveCamera(Vector2 offset);

    Matrix3 GetViewProjectionMatrix() const;

    /*
     * Takes a point with values on either axis from
     * -1.0 to 1.0 and transforms it to a position
     * in the world
     */
    Vector2 LocalToWorldSpace(Vector2 local) const;

    Vector2 WorldSpaceToLocal(Vector2 world) const;

    /*
     * Takes a point with values on either axis from
     * -1.0 to 1.0 and zooms around that point in the
     *  camera's view
     *  (-1.0 on x is left, 1.0 on x is right, -1.0 on y is bottom,
     *  1.0 on y is top)
     *  The main point is that if you call LocalToWorldSpace with
     *  x and y, then call this function, then call LocalToWorldSpace
     *  again, you will get the same number
     */
    void ZoomAroundPoint(Vector2 local, double widthDelta);

private:
    Vector2 position;
    Vector2 size;
    double rotation;
};
