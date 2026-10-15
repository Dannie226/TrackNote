#include "write.h"

#include <stdio.h>
#include <string.h>

void write_uint64(uint64_t v) { fwrite(&v, 8, 1, stdout); }
void write_int32(int32_t v) { fwrite(&v, 4, 1, stdout); }
void write_uint8(uint8_t v) { fwrite(&v, 1, 1, stdout); }
void write_string(const char *s, uint64_t len) {
  write_uint64(len);
  fwrite(s, len, 1, stdout);
}
void write_c_string(const char *s) { write_string(s, strlen(s)); }
