#include <linux/input.h>

#include "device.h"
#include "write.h"

#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <stdlib.h>
#include <time.h>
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
    SetGrab = 7,
} stdin_action;

typedef struct {
    device* devices;
    size_t num_devices;
    size_t selected_device;
    struct timespec selected_time;
    // Whether the devices are held exclusively, so the system (X11 or
    // Wayland, whichever reads /dev/input) stops moving its cursor with them.
    // The kernel lets go by itself when this process ends, so a crash can't
    // leave the pad dead
    int grabbed;
} state;

#define OK (0)
#define ERR (1)

#define WRITE_ERR(s)                                                           \
    do {                                                                       \
        write_uint8(ERR);                                                      \
        write_c_string(s);                                                     \
    } while (0)

static void apply_grab(const state* s) {
    for (size_t i = 0; i < s->num_devices; i++) {
        if (ioctl(s->devices[i].fd, EVIOCGRAB, (void*)(intptr_t)s->grabbed) ==
            -1) {
            // Busy means something else holds it exclusively; the device
            // keeps working, the system just may still move its cursor
            fprintf(stderr, "Could not %s %s: %s\n",
                    s->grabbed ? "grab" : "release", s->devices[i].name,
                    strerror(errno));
        }
    }
}

static void write_scan(const state* s) {
    write_uint8(OK);
    write_uint8(Scan);
    write_uint64(s->num_devices);
    for (size_t i = 0; i < s->num_devices; i++) {
        write_device_info(&s->devices[i]);
    }
}

// Returns 1 if the bounds were sent
static int write_bounds(const state* s) {
    uint64_t sel = s->selected_device;
    if (sel == 0) {
        WRITE_ERR("No device selected");
        return 0;
    }

    device* i = &s->devices[sel - 1];

    struct input_absinfo x_bounds;
    struct input_absinfo y_bounds;

    if (ioctl(i->fd, EVIOCGABS(i->is_pen ? ABS_X : ABS_MT_POSITION_X),
              &x_bounds) == -1 ||
        ioctl(i->fd, EVIOCGABS(i->is_pen ? ABS_Y : ABS_MT_POSITION_Y),
              &y_bounds) == -1) {
        WRITE_ERR("Failed to get bounds");
        return 0;
    }

    write_uint8(OK);
    write_uint8(GetDeviceBounds);
    write_int32(i->slot_count);
    write_int32(x_bounds.minimum);
    write_int32(x_bounds.maximum);
    write_int32(y_bounds.minimum);
    write_int32(y_bounds.maximum);
    return 1;
}

// The selected device stopped working, usually because it was unplugged.
// Scan again and move on to the first device left (tablets come first, so
// a touchpad is what's used once the tablet is gone), and tell the app what
// changed the same way it hears about a Scan and a SetDevice. With nothing
// left the app is told there are no devices and polling idles until the
// next Scan from the app
static void switch_device(state* s) {
    s->selected_device = 0;

    if (!scan_for_devices(&s->devices, &s->num_devices)) {
        // The old devices were freed by the scan; leave none
        s->devices = NULL;
        s->num_devices = 0;
        WRITE_ERR("Failed to scan devices");
        return;
    }

    apply_grab(s);
    write_scan(s);

    if (s->num_devices == 0) {
        fprintf(stderr, "No input device left\n");
        return;
    }

    s->selected_device = 1;
    write_uint8(OK);
    write_uint8(SetDevice);
    write_bounds(s);
}

// A pen that has been still this long no longer holds the input
#define PEN_IDLE_NS (3LL * 1000000000LL)

static int64_t now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000000000LL + t.tv_nsec;
}

static int has_updates(const device* d) {
    for (size_t i = 0; i < d->slot_count; i++) {
        if (d->slots[i].needs_update) {
            return 1;
        }
    }
    return 0;
}

static void set_updates(device* d, int value) {
    for (size_t i = 0; i < d->slot_count; i++) {
        d->slots[i].needs_update = value;
    }
}

// Every device is read all the time, so the one that is being used is the
// one that moves. A pen that is plugged in (or a virtual tablet from a
// driver such as OpenTabletDriver, which stays in /dev/input whether or not
// the tablet is attached) would otherwise hold the input forever. A pen
// takes over as soon as it moves. A touchpad only takes over once the
// device in use has been still for a while, so a palm on the pad doesn't
// interrupt drawing with the pen.
// Returns 1 if device `index` (0 based) now holds the input
static int claim_input(state* s, size_t index, int64_t now) {
    if (s->selected_device == index + 1) {
        return 1;
    }

    if (s->selected_device != 0) {
        const device* current = &s->devices[s->selected_device - 1];
        const device* d = &s->devices[index];
        if (!d->is_pen && now - current->last_active < PEN_IDLE_NS) {
            return 0;
        }
    }

    s->selected_device = index + 1;
    write_uint8(OK);
    write_uint8(SetDevice);
    // The app drops the old device's contacts when it gets the bounds
    write_bounds(s);
    // And is told what is already down on this one
    set_updates(&s->devices[index], 1);
    return 1;
}

static int handle_stdin(state* s) {
    uint8_t action = 0;

    int ret = fread(&action, 1, 1, stdin);

    if (ret == 0) {
        return 0;
    }

    switch (action) {
    case Scan: {
        // The old selection pointed into the old list
        s->selected_device = 0;
        if (!scan_for_devices(&s->devices, &s->num_devices)) {
            WRITE_ERR("Failed to scan devices");
            return 1;
        }

        apply_grab(s);
        write_scan(s);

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

    case SetGrab: {
        uint8_t on = 0;
        if (fread(&on, 1, 1, stdin) == 0) {
            return 0;
        }

        s->grabbed = on != 0;
        apply_grab(s);
        write_uint8(OK);
        write_uint8(SetGrab);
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
        // A failed ioctl was already reported to the app by write_bounds
        write_bounds(s);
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

    struct pollfd* polls = NULL;
    size_t polls_cap = 0;

    while (1) {
        if (feof(stdin)) {
            break;
        }

        // stdin first, then every device
        if (polls_cap < s.num_devices + 1) {
            polls_cap = s.num_devices + 1;
            polls = realloc(polls, polls_cap * sizeof(struct pollfd));
            if (polls == NULL) {
                perror("Out of memory");
                return -1;
            }
        }

        polls[0] = (struct pollfd){.fd = STDIN_FILENO, .events = POLLIN};
        for (size_t i = 0; i < s.num_devices; i++) {
            polls[i + 1] = (struct pollfd){.fd = s.devices[i].fd,
                                           .events = POLLIN};
        }

        int ret = poll(polls, s.num_devices + 1, -1);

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
            // A scan replaces the devices, so polls no longer matches them
            continue;
        }

        for (size_t i = 0; i < s.num_devices; i++) {
            if (polls[i + 1].revents == 0) {
                continue;
            }

            device* d = &s.devices[i];
            if (!read_absolute_input(d, s.selected_time)) {
                // Unplugged (the read fails with ENODEV). Fall back to
                // whatever is left rather than ending the helper
                fprintf(stderr, "Lost %s, switching device\n", d->name);
                switch_device(&s);
                break;
            }

            if (!has_updates(d)) {
                continue;
            }

            int64_t now = now_ns();
            if (claim_input(&s, i, now)) {
                d->last_active = now;
                write_device_updates(write_absolute_update_header, d);
            } else {
                // Not the device in use. Its state is still tracked, and is
                // sent in full if it takes over
                set_updates(d, 0);
            }
        }
    }

    free(polls);
    return 0;
}
