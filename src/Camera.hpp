#include "math/Matrix3.hpp"
#include "math/Vector2.hpp"
#pragma

class Camera {
  public:
    Camera(Vector2 position, Vector2 size);

    Vector2 GetSize() const;
    void SetSize(Vector2 pos);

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

  private:
    Vector2 position;
    Vector2 size;
};
