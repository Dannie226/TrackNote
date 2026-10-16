#include "./FileUtils.hpp"
#include <cstring>
#include <fstream>
#include <stdexcept>

void write_u8(std::ostream& f, uint8_t v) {
    f.write(reinterpret_cast<char*>(&v), 1);
}

void write_u16(std::ostream& f, uint16_t v) {
    uint8_t buf[2] = {0};

    buf[0] = ((v >> 0x00) & 0xFF);
    buf[1] = ((v >> 0x08) & 0xFF);

    f.write(reinterpret_cast<char*>(buf), 2);
}

void write_u32(std::ostream& f, uint32_t v) {
    uint8_t buf[4] = {0};
    buf[0] = ((v >> 0x00) & 0xFF);
    buf[1] = ((v >> 0x08) & 0xFF);
    buf[2] = ((v >> 0x10) & 0xFF);
    buf[3] = ((v >> 0x18) & 0xFF);

    f.write(reinterpret_cast<char*>(buf), 4);
}

void write_u64(std::ostream& f, uint64_t v) {
    uint8_t buf[8] = {0};
    buf[0] = ((v >> 0x00) & 0xFF);
    buf[1] = ((v >> 0x08) & 0xFF);
    buf[2] = ((v >> 0x10) & 0xFF);
    buf[3] = ((v >> 0x18) & 0xFF);
    buf[4] = ((v >> 0x20) & 0xFF);
    buf[5] = ((v >> 0x28) & 0xFF);
    buf[6] = ((v >> 0x30) & 0xFF);
    buf[7] = ((v >> 0x38) & 0xFF);

    f.write(reinterpret_cast<char*>(buf), 8);
}

void write_f64(std::ostream& f, double v) {
    uint64_t u = 0;
    std::memcpy(&u, &v, 8);
    write_u64(f, u);
}

void write_vec2(std::ostream& f, Vector2 v) {
    write_f64(f, v.x);
    write_f64(f, v.y);
}

void write_color(std::ostream& f, Color v) {
    write_u8(f, v.r);
    write_u8(f, v.g);
    write_u8(f, v.b);
    write_u8(f, v.a);
}

void write_buffer(std::ostream& f, const void* p, uint64_t length) {
    f.write(reinterpret_cast<const char*>(p), length);
}

#define OFFSET(t, v, a) (((t)(v)) << a)

void read_u8(std::istream& f, uint8_t& v) {
    f.read(reinterpret_cast<char*>(&v), 1);

    if (f.gcount() != 1) {
        throw std::runtime_error("Failed to read u8 from file");
    }
}

void read_u16(std::istream& f, uint16_t& v) {
    uint8_t buf[2] = {0};

    f.read(reinterpret_cast<char*>(buf), 2);

    if (f.gcount() != 2) {
        throw std::runtime_error("Failed to read u16 from file");
    }

    v = OFFSET(uint16_t, buf[0], 0x00) | OFFSET(uint16_t, buf[1], 0x08);
}

void read_u32(std::istream& f, uint32_t& v) {
    uint8_t buf[4] = {0};

    f.read(reinterpret_cast<char*>(buf), 4);

    if (f.gcount() != 4) {
        throw std::runtime_error("Failed to read u32 from file");
    }

    v = OFFSET(uint32_t, buf[0], 0x00) | OFFSET(uint32_t, buf[1], 0x08) |
        OFFSET(uint32_t, buf[2], 0x10) | OFFSET(uint32_t, buf[3], 0x18);
}

void read_u64(std::istream& f, uint64_t& v) {
    uint8_t buf[8] = {0};

    f.read(reinterpret_cast<char*>(buf), 8);

    if (f.gcount() != 8) {
        throw std::runtime_error("Failed to read u64 from file");
    }

    v = OFFSET(uint64_t, buf[0], 0x00) | OFFSET(uint64_t, buf[1], 0x08) |
        OFFSET(uint64_t, buf[2], 0x10) | OFFSET(uint64_t, buf[3], 0x18) |
        OFFSET(uint64_t, buf[4], 0x20) | OFFSET(uint64_t, buf[5], 0x28) |
        OFFSET(uint64_t, buf[6], 0x30) | OFFSET(uint64_t, buf[7], 0x38);
}

void read_f64(std::istream& f, double& v) {
    uint64_t u = 0;
    read_u64(f, u);

    memcpy(&v, &u, 8);
}

void read_vec2(std::istream& f, Vector2& v) {
    read_f64(f, v.x);
    read_f64(f, v.y);
}

void read_color(std::istream& f, Color& v) {
    read_u8(f, v.r);
    read_u8(f, v.g);
    read_u8(f, v.b);
    read_u8(f, v.a);
}

void read_buffer(std::istream& f, void* p, uint64_t length) {
    f.read(reinterpret_cast<char*>(p), length);
}

void stream_copy_n(std::istream& input, std::ostream& output, uint64_t count) {
    constexpr size_t MAX_BUFFER_SIZE = 64 * 1024 * 1024;
    constexpr size_t START_SIZE = 1 * 1024;

    std::vector<char> buf;
    buf.reserve(START_SIZE);

    size_t cap;
    while ((cap = buf.capacity()) < count) {
        input.read(buf.data(), cap);
        output.write(buf.data(), cap);

        if (input.gcount() < cap) {
            throw std::runtime_error("Read stopped early");
        }

        count -= cap;

        if (count > buf.capacity() && cap < MAX_BUFFER_SIZE) {
            buf.reserve(cap * 2);
        }
    }

    input.read(buf.data(), count);
    output.write(buf.data(), count);
}
