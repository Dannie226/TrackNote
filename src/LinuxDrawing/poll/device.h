#ifndef POLL_TRACKER_H
#define POLL_TRACKER_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

typedef enum { Direct, Pointer } device_props;

typedef struct {
    int32_t tracking_id;
    int32_t x;
    int32_t y;
    int32_t needs_update;
} mt_slot;

typedef struct {
    uint64_t props;
    char* name;
    size_t name_len;
    mt_slot* slots;
    size_t slot_count;
    int32_t current_slot;
    int fd;
    int is_pen;
    // When this device last changed something (CLOCK_MONOTONIC, ns), 0 never
    int64_t last_active;
} device;

typedef void (*header_func)();

int scan_for_devices(device** devices, size_t* num_devices);
int read_absolute_input(device* device, struct timespec select_time);

void write_device_updates(header_func write_header, const device* device);
void write_device_info(device* d);

#endif
