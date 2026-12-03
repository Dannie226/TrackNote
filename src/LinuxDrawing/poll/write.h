#ifndef POLL_WRITE_H
#define POLL_WRITE_H

#include <stdint.h>

void write_uint64(uint64_t v);
void write_int32(int32_t v);
void write_uint8(uint8_t v);
void write_string(char* s, uint64_t len);
void write_c_string(char* s);

#endif
