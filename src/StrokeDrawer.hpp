#pragma once

#include "math/Color.hpp"
#include "math/Vector2.hpp"
#include <cstdint>
#include <map>
#include <stdexcept>
#include <vector>

template <typename T>
class Span {
public:
    Span() : _data(nullptr), _length(0) {}
    Span(const std::vector<T>& vertices, size_t start, size_t length)
        : _data(nullptr), _length(0) {
        if (start >= vertices.size()) {
            throw std::out_of_range("Start is out of range of vector");
        }

        if (start + length > vertices.size()) {
            throw std::out_of_range("End is out of range of vector");
        }

        _data = vertices.data();
        _length = length;
    }

    const T& operator[](size_t index) const {
        if (index >= _length) {
            throw std::out_of_range("Index is out of bounds of span");
        }

        return _data[index];
    }

    const T* begin() const { return _data; };

    const T* end() const { return _data + _length; }

    const T& front() const {
        if (_length == 0) {
            throw std::out_of_range("No elements in vertex span");
        }

        return *_data;
    };

    const T& back() const {
        if (_length == 0) {
            throw std::out_of_range("No elements in vertex span");
        }

        return *(_data + (_length - 1));
    }

    const T* data() const { return _data; }

    size_t size() const { return _length; }

    size_t size_bytes() const { return _length * sizeof(T); }

    bool empty() const { return _length == 0; }

private:
    const T* _data;
    size_t _length;
};

class StrokeDrawer {
public:
    struct Vertex {
        Vector2 position;
        Color color;

        Vertex() : position(), color() {}
        Vertex(Vector2 position, Color color)
            : position(position), color(color) {}
    };

    StrokeDrawer();

    bool IsDrawing() const { return state != NotDrawing; };

    /*
     * Gets the number of points that will comprise the
     * circumference of the circle. There is one additional
     * point that get's added to a circle, right at the
     * center
     */
    static constexpr size_t GetCirclePointCount() { return 8; }

    /*
     * Starts a stroke and returns the current number
     * of vertices being tracked by the drawer
     * Throws an exception if called after a StartStroke
     * call, but before a corresponding FinishStroke call
     * Throws an exception if strokeId already exists in
     * the strokes
     */
    void StartStroke(Color color, double strokeWidth, Vector2 startPoint,
                     uint64_t strokeId);

    /*
     * Adds another point to the stroke, adding it's vertices
     * and triangles to the buffers
     * Returns the number of triangles added to the buffer
     * There are always 5 vertices added to the buffer
     */
    void AddPoint(Vector2 nextPoint);

    /*
     * Finishes a stroke and returns a span of
     * the points added to the stroke.
     * The span is valid until StartStroke, AddPoint, or
     * FinishStroke is called.
     *
     * Note:
     * If n is the length of the span...
     *
     * The number of vertices added to the stroke
     * will be
     * (n - 1) * 5 if n > 1
     * 1+GetCirclePointCount() if n = 1
     *
     * The number of triangles added to the stroke will be
     * GetCirclePointCount() if n = 1
     * 2 + 3 * (n - 2) if n >= 2
     */
    Span<Vector2> FinishStroke();

    /*
     * Returns a readonly view of the vertices from the
     * given bounds.
     * The span is valid until StartStroke, AddPoint, or
     * FinishStroke is called.
     */
    Span<Vertex> GetVertices(size_t start, size_t length) const;

    /*
     * Returns a readonly view of the triangles from the
     * given bounds.
     * Start and length are triangle indices, and it will
     * return triples of uint32_ts.
     * The span is valid until StartStroke, AddPoint, or
     * FinishStroke is called.
     */
    Span<uint32_t> GetTriangles(size_t start, size_t length) const;

    /*
     * Removes a stroke from the buffer
     * To add back the stroke, call AddStroke
     * If the strokeId isn't found in the stroke information,
     * then this function returns false and does nothing else
     * If the stroke is found, it is removed, and returns true
     * This does have to do re-indexing, so beware that if you do a
     * removal near the start of the data, it can take a while.
     * If the drawer is currently in a drawing state, then the
     * function will throw an exception
     */
    bool RemoveStroke(uint64_t strokeId);

    /*
     * Adds a pre-existing stroke back to the
     * underlying buffer
     * Will also throw an exception if the strokeId
     * is not found in the stroke information
     * Will throw an exception if the number of
     * points given is not the same as the number
     * of points that were removed
     * If the drawer is currently in a drawing state, then the
     * function will throw an exception
     */
    void ReturnStroke(uint64_t strokeId, Span<Vector2> points,
                      Color strokeColor, double strokeWidth);

private:

    struct StrokeInfo {
        size_t vertexStartIndex;
        size_t vertexCount;
        size_t triangleStartIndex;
        size_t triangleCount;
        size_t numPoints;
    };

    enum DrawingState : uint8_t { NotDrawing, Started, Drawing };

    std::vector<Vertex> points;
    std::vector<uint32_t> triangles;
    std::vector<Vector2> strokePoints;

    Vector2 prev;
    Vector2 prevDir;
    double strokeHalfWidth = 0.0;
    uint64_t currentStrokeId;
    Color strokeColor;
    DrawingState state = NotDrawing;

    std::map<uint64_t, StrokeInfo> strokes;
};
