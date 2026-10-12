#include "./FileUtils.hpp"
#include <cstring>

void write_u8(std::ofstream &f, uint8_t v) {
  f.write(reinterpret_cast<char *>(&v), 1);
}

void write_u32(std::ofstream &f, uint32_t v) {
  uint8_t buf[4] = {0};
  buf[0] = ((v >> 0x00) & 0xFF);
  buf[1] = ((v >> 0x08) & 0xFF);
  buf[2] = ((v >> 0x10) & 0xFF);
  buf[3] = ((v >> 0x18) & 0xFF);

  f.write(reinterpret_cast<char *>(buf), 4);
}

void write_u64(std::ofstream &f, uint64_t v) {
  uint8_t buf[8] = {0};
  buf[0] = ((v >> 0x00) & 0xFF);
  buf[1] = ((v >> 0x08) & 0xFF);
  buf[2] = ((v >> 0x10) & 0xFF);
  buf[3] = ((v >> 0x18) & 0xFF);
  buf[4] = ((v >> 0x20) & 0xFF);
  buf[5] = ((v >> 0x28) & 0xFF);
  buf[6] = ((v >> 0x30) & 0xFF);
  buf[7] = ((v >> 0x38) & 0xFF);

  f.write(reinterpret_cast<char *>(buf), 8);
}

void write_f64(std::ofstream &f, double v) {
  uint64_t u = 0;
  std::memcpy(&u, &v, 8);
  write_u64(f, u);
}

void write_buffer(std::ofstream &f, void *p, uint64_t length) {
  f.write(reinterpret_cast<char *>(p), length);
}

#define OFFSET(t, v, a) (((t)(v)) << a)

void read_u8(std::ifstream &f, uint8_t &v) {
  f.read(reinterpret_cast<char *>(&v), 1);
}

void read_u32(std::ifstream &f, uint32_t &v) {
  uint8_t buf[4] = {0};

  f.read(reinterpret_cast<char *>(buf), 4);
  v = OFFSET(uint32_t, buf[0], 0x00) | OFFSET(uint32_t, buf[1], 0x08) |
      OFFSET(uint32_t, buf[2], 0x10) | OFFSET(uint32_t, buf[3], 0x18);
}

void read_u64(std::ifstream &f, uint64_t &v) {
  uint8_t buf[8] = {0};

  f.read(reinterpret_cast<char *>(buf), 8);
  v = OFFSET(uint64_t, buf[0], 0x00) | OFFSET(uint64_t, buf[1], 0x08) |
      OFFSET(uint64_t, buf[2], 0x10) | OFFSET(uint64_t, buf[3], 0x18) |
      OFFSET(uint64_t, buf[4], 0x20) | OFFSET(uint64_t, buf[5], 0x28) |
      OFFSET(uint64_t, buf[6], 0x30) | OFFSET(uint64_t, buf[7], 0x38);
}

void read_f64(std::ifstream &f, double &v) {
  uint64_t u = 0;
  read_u64(f, u);

  memcpy(&v, &u, 8);
}

void read_buffer(std::ifstream &f, void *p, uint64_t length) {
  f.read(reinterpret_cast<char *>(p), length);
}
