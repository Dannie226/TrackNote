#include <linux/input.h>

#include "device.h"
#include "write.h"

#include <poll.h>
#include <stdio.h>
#include <unistd.h>

typedef enum {
    Scan = 0,
    List = 1,
    SetDevice = 2,
    GetDevice = 3,
    GetDeviceProps = 4,
    GetDeviceBounds = 5,
    TouchUpdate = 6,
} stdin_action;

typedef struct {
    device* devices;
    size_t num_devices;
    size_t selected_device;
    struct timespec selected_time;
} state;

#define OK (0)
#define ERR (1)

#define WRITE_ERR(s)                                                           \
    do {                                                                       \
        write_uint8(ERR);                                                      \
        write_c_string(s);                                                     \
    } while (0)

static int handle_stdin(state* s) {
    uint8_t action = 0;

    int ret = fread(&action, 1, 1, stdin);

    if (ret == 0) {
        return 0;
    }

    switch (action) {
    case Scan: {
        if (!scan_for_devices(&s->devices, &s->num_devices)) {
            WRITE_ERR("Failed to scan devices");
            return 1;
        }

        write_uint8(OK);
        write_uint8(Scan);
        write_uint64(s->num_devices);
        for (size_t i = 0; i < s->num_devices; i++) {
            write_device_info(&s->devices[i]);
        }

        break;
    }

    case List: {
        write_uint8(OK);
        write_uint8(List);
        write_uint64(s->num_devices);
        for (size_t i = 0; i < s->num_devices; i++) {
            write_device_info(&s->devices[i]);
        }
        break;
    }

    case SetDevice: {
        uint64_t sel;
        ret = fread(&sel, sizeof(uint64_t), 1, stdin);
        if (ret == 0) {
            return 0;
        }

        if (sel > s->num_devices) {
            WRITE_ERR("Given device is not valid");
            break;
        }

        struct timespec now;

        clock_gettime(CLOCK_MONOTONIC, &now);

        s->selected_device = sel;
        write_uint8(OK);
        write_uint8(SetDevice);

        break;
    }

    case GetDevice: {
        write_uint8(OK);
        write_uint8(GetDevice);
        write_uint64(s->selected_device);
        break;
    }

    case GetDeviceProps: {
        uint64_t sel = s->selected_device;
        if (sel == 0) {
            WRITE_ERR("No device selected");
            break;
        }

        sel--;

        write_uint8(OK);
        write_uint8(GetDeviceProps);
        write_uint64(s->devices[sel].props);
        break;
    }

    case GetDeviceBounds: {
        uint64_t sel = s->selected_device;
        if (sel == 0) {
            WRITE_ERR("No device selected");
            break;
        }

        device* i = &s->devices[sel - 1];

        int ret = 0;

        struct input_absinfo x_bounds;
        struct input_absinfo y_bounds;

        ret = ioctl(i->fd, EVIOCGABS(i->is_pen ? ABS_X : ABS_MT_POSITION_X),
                    &x_bounds);

        if (ret == -1) {
            WRITE_ERR("Failed to get bounds");
            return 1;
        }

        ret = ioctl(i->fd, EVIOCGABS(i->is_pen ? ABS_Y : ABS_MT_POSITION_Y),
                    &y_bounds);

        if (ret == -1) {
            WRITE_ERR("Failed to get bounds");
            return 1;
        }

        write_uint8(OK);
        write_uint8(GetDeviceBounds);
        write_int32(i->slot_count);
        write_int32(x_bounds.minimum);
        write_int32(x_bounds.maximum);
        write_int32(y_bounds.minimum);
        write_int32(y_bounds.maximum);

        break;
    }
    default: {
        WRITE_ERR("Unknown action");
        break;
    }
    }

    return 1;
}

void write_absolute_update_header() {
    write_uint8(OK);
    write_uint8(TouchUpdate);
}

int main() {

    if ((setvbuf(stdin, NULL, _IONBF, 0) | setvbuf(stdout, NULL, _IONBF, 0)) !=
        0) {

        printf("setting stdin/stdout to unbuffered failed");
        return -1;
    }
    state s = {0};

    while (1) {
        if (feof(stdin)) {
            break;
        }

        struct pollfd polls[] = {
            {.fd = STDIN_FILENO, .events = POLLIN, .revents = 0},
            {.fd = 0, .events = POLLIN, .revents = 0},
        };

        nfds_t num_fds = 1;

        if (s.selected_device != 0) {
            polls[1].fd = s.devices[s.selected_device - 1].fd;
            num_fds++;
        }

        int ret = poll(polls, num_fds, -1);

        if (ret == -1) {
            perror("Failed to poll inputs");
            return -1;
        }

        if (polls[0].revents != 0) {
            if (!handle_stdin(&s)) {
                // The app closing its end of the pipe is how it says it is
                // done, not an error
                if (feof(stdin)) {
                    return 0;
                }
                fprintf(stderr, "Failed to handle stdin action\n");
                return -1;
            }
        }

        if (polls[1].revents != 0) {
            device* d = &s.devices[s.selected_device - 1];
            if (!read_absolute_input(d, s.selected_time)) {
                fprintf(stderr, "Failed to handle absolute input reading");
                return -1;
            }

            write_device_updates(write_absolute_update_header, d);
        }
    }
}
