#pragma once

#include <cstddef>
#include <cstring>
#include <new>
#include <utility>

template <typename T>
class SharedRef;

template <typename T>
class WeakRef;

template <typename T, typename... Args>
SharedRef<T> MakeShared(Args&&... args);

template <typename T>
class SharedRef {
public:
    SharedRef() : _data(nullptr) {}
    ~SharedRef() { DecrementCount(); };

    SharedRef(const SharedRef<T>& other) : _data(other._data) {
        if (_data) {
            _data->refCount++;
        }
    }

    SharedRef(SharedRef<T>&& other) {
        _data = other._data;
        other._data = nullptr;
    }

    SharedRef& operator=(const SharedRef<T>& other) {
        DecrementCount();

        _data = other._data;

        if (_data) {
            _data->refCount++;
        }

        return *this;
    }

    SharedRef& operator=(SharedRef<T>&& other) {
        DecrementCount();

        _data = other._data;
        other._data = nullptr;

        return *this;
    }

    bool operator==(const SharedRef<T>& other) const {
        return _data == other._data;
    }

    bool Empty() const { return _data == nullptr; }
    operator bool() const { return !Empty(); }

    size_t RefCount() const {
        if (Empty()) {
            return 0;
        }

        return _data->refCount;
    }

    size_t WeakCount() const {
        if (Empty()) {
            return 0;
        }

        return _data->weakCount;
    }

    const T* Data() const {
        if (_data == nullptr) {
            return nullptr;
        }

        return &_data->data;
    }
    T* Data() {
        if (_data == nullptr) {
            return nullptr;
        }

        return &_data->data;
    }

    const T& operator*() const { return *Data(); }
    T& operator*() { return *Data(); }

    const T* operator->() const { return &_data->data; }
    T* operator->() { return &_data->data; }

private:
    struct Ref {
        size_t refCount;
        size_t weakCount;
        T data;
    };

    // Matches the aligned new[] in MakeShared
    static void Free(Ref* r) {
        ::operator delete[](reinterpret_cast<char*>(r),
                            std::align_val_t(alignof(Ref)));
    }

    template <typename Ty, typename... Args>
    friend SharedRef<Ty> MakeShared(Args&&... args);

    friend class WeakRef<T>;

    SharedRef(Ref* r) : _data(r) {}

    void DecrementCount() {
        if (_data == nullptr) {
            return;
        }

        _data->refCount--;

        if (_data->refCount == 0) {
            // The destructor can release weak refs to this block, like a
            // child node's parent ref. Holding one here stops those from
            // freeing the block while it's still being destroyed
            _data->weakCount++;
            _data->data.~T();
            _data->weakCount--;

            if (_data->weakCount == 0) {
                Free(_data);
            }
        }
        _data = nullptr;
    }

    Ref* _data;
};

template <typename T, typename... Args>
SharedRef<T> MakeShared(Args&&... args) {
    // Specifically don't want constructors or destructors
    // to run on new/delete. That will be handled separately
    char* m = new (std::align_val_t(alignof(
        typename SharedRef<T>::Ref))) char[sizeof(typename SharedRef<T>::Ref)];
    std::memset(m, 0, sizeof(typename SharedRef<T>::Ref));

    auto r = (typename SharedRef<T>::Ref*)m;

    r->refCount = 1;
    r->weakCount = 0;

    new (&r->data) T(std::forward<Args>(args)...);

    return SharedRef<T>(r);
}

template <typename T>
class WeakRef {
public:
    WeakRef() : _data(nullptr) {};
    ~WeakRef() { DecrementCount(); }

    WeakRef(const SharedRef<T>& shared) : _data(shared._data) {
        if (_data) {
            _data->weakCount++;
        }
    }

    WeakRef(const WeakRef<T>& other) : _data(other._data) {
        if (_data) {
            _data->weakCount++;
        }
    }

    WeakRef(WeakRef<T>&& other) {
        _data = other._data;
        other._data = nullptr;
    }

    WeakRef& operator=(const SharedRef<T>& shared) {
        DecrementCount();

        _data = shared._data;

        if (_data) {
            _data->weakCount++;
        }

        return *this;
    }

    WeakRef& operator=(const WeakRef<T>& other) {
        DecrementCount();

        _data = other._data;

        if (_data) {
            _data->weakCount++;
        }

        return *this;
    }

    WeakRef& operator=(WeakRef<T>&& other) {
        DecrementCount();

        _data = other._data;
        other._data = nullptr;

        return *this;
    }

    bool operator==(const WeakRef<T>& other) const {
        return _data == other._data;
    }

    bool Empty() const { return _data == nullptr || _data->refCount == 0; }
    operator bool() const { return Empty(); }

    const T* Data() const {
        if (_data == nullptr) {
            return nullptr;
        }

        return &_data->data;
    }

    size_t WeakCount() const {
        if (_data == nullptr) {
            return 0;
        }

        return _data->weakCount;
    }

    SharedRef<T> Lock() {
        if (Empty()) {
            return SharedRef<T>();
        } else {
            _data->refCount++;
            return SharedRef<T>(_data);
        }
    };

private:
    void DecrementCount() {
        if (_data == nullptr) {
            return;
        }

        _data->weakCount--;

        if (_data->weakCount == 0 && _data->refCount == 0) {
            SharedRef<T>::Free(_data);
        }
        _data = nullptr;
    }

    typename SharedRef<T>::Ref* _data;
};
