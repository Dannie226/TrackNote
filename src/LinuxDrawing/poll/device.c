#include "device.h"

#include <linux/input-event-codes.h>
#include <linux/input.h>

#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "write.h"

#ifndef INPUT_DIR
#define INPUT_DIR "/dev/input/"
#endif

#define LONG_BITS (sizeof(long) * 8)
#define LONG_COUNT(x) (((x) - 1) / LONG_BITS + 1)
#define test_bit(a, b) ((((a)[(b) / LONG_BITS]) >> ((b) % LONG_BITS)) & 1)

int scan_for_devices(device **devices, size_t *num_devices) {
  assert(devices);
  assert(num_devices);

  if (*devices != NULL) {
    device *d = *devices;
    for (size_t i = 0; i < *num_devices; i++) {
      // A rescan after a device is unplugged must not leak its descriptor
      close(d[i].fd);
      free(d[i].name);
      free(d[i].slots);
    }

    free(d);
    *devices = NULL;
    *num_devices = 0;
  }

  DIR *ev = opendir(INPUT_DIR);

  if (ev == NULL) {
    perror("Failed to open " INPUT_DIR);
    return 0;
  }

  struct dirent *ent;
  // Nodes that couldn't be opened. One unreadable node must not hide the
  // others, but if nothing at all could be read that is the reason
  size_t open_failures = 0;

  size_t num_devs = 0;
  size_t dev_cap = 3;
  device *devs = calloc(3, sizeof(device));
  assert(devs);

  while (errno = 0, (ent = readdir(ev)) != NULL) {
    if (ent->d_type == DT_DIR) {
      continue;
    }

    char s[12 + NAME_MAX] = {0};

    sprintf(s, INPUT_DIR "%s", ent->d_name);

    int fd = open(s, O_RDONLY);

    if (fd == -1) {
      fprintf(stderr, "Failed to open %s: %s\n", s, strerror(errno));
      open_failures++;
      continue;
    }

    int ret = 0;

    unsigned long events[LONG_COUNT(EV_MAX)];

    ret = ioctl(fd, EVIOCGBIT(0, sizeof(events)), events);

    if (ret == -1) {
      close(fd);
      errno = 0;
      continue;
    }

    unsigned long props[LONG_COUNT(INPUT_PROP_MAX)];

    ret = ioctl(fd, EVIOCGPROP(sizeof(props)), props);

    if (ret == -1) {
      fprintf(stderr, "Failed to get properties of %s: %s\n", s,
              strerror(errno));
      close(fd);
      continue;
    }

    char name[257] = {0};

    ret = ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);

    if (ret == -1) {
      fprintf(stderr, "Failed to get name of %s: %s\n", s, strerror(errno));
      close(fd);
      continue;
    }

    if (!test_bit(events, EV_ABS)) {
      close(fd);
      continue;
    }

    if (test_bit(props, INPUT_PROP_SEMI_MT)) {
      close(fd);
      continue;
    }

    unsigned long abs_events[LONG_COUNT(ABS_MAX)];

    ret = ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs_events)), abs_events);

    if (ret == -1) {
      fprintf(stderr, "Failed to get axes of %s: %s\n", s, strerror(errno));
      close(fd);
      continue;
    }

    // Multitouch device
    int has_mt = test_bit(abs_events, ABS_MT_POSITION_X) &&
                 test_bit(abs_events, ABS_MT_POSITION_Y) &&
                 test_bit(abs_events, ABS_MT_SLOT) &&
                 test_bit(abs_events, ABS_MT_TRACKING_ID);

    // Drawing tablets report ABS_X/ABS_Y and BTN_TOUCH for the tip
    int is_pen = 0;

    if (!has_mt) {
      // Tablet pens have multiple keys to match the input type 
      unsigned long keys[LONG_COUNT(KEY_MAX)];
      memset(keys, 0, sizeof(keys));

      if (test_bit(events, EV_KEY) &&
          ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) != -1 &&
          test_bit(abs_events, ABS_X) && test_bit(abs_events, ABS_Y) &&
          test_bit(keys, BTN_TOUCH) &&
          (test_bit(keys, BTN_TOOL_PEN) || test_bit(keys, BTN_STYLUS))) {
        is_pen = 1;
      } else {
        close(fd);
        errno = 0;
        continue;
      }
    }

    struct input_absinfo slots = {0};

    if (!is_pen) {
      ret = ioctl(fd, EVIOCGABS(ABS_MT_SLOT), &slots);

      if (ret == -1) {
        fprintf(stderr, "Failed to get slots of %s: %s\n", s, strerror(errno));
        close(fd);
        continue;
      }
    }

    uint64_t dev_props = 0;

    if (test_bit(props, INPUT_PROP_DIRECT)) {
      dev_props |= Direct;
    }

    if (test_bit(props, INPUT_PROP_POINTER)) {
      dev_props |= Pointer;
    }

    if (num_devs == dev_cap) {
      device *new_devs = calloc(dev_cap + 2, sizeof(device));
      assert(new_devs);

      memcpy(new_devs, devs, num_devs * sizeof(device));
      free(devs);

      devs = new_devs;
      dev_cap += 2;
    }

    uint64_t name_length = strlen(name);

    char *heap_name = calloc(name_length + 1, sizeof(char));
    assert(heap_name);

    memcpy(heap_name, name, name_length);

    mt_slot *slot_buf = calloc(slots.maximum + 1, sizeof(mt_slot));
    assert(slot_buf);

    for (size_t i = 0; i <= slots.maximum; i++) {
      slot_buf[i].tracking_id = -1;
    }

    device i = {
        .name_len = name_length,
        .props = dev_props,
        .name = heap_name,
        .fd = fd,
        .slot_count = slots.maximum + 1,
        .slots = slot_buf,
        .is_pen = is_pen,
    };

    devs[num_devs] = i;

    num_devs++;
  }

  int read_errno = errno;
  closedir(ev);

  if (read_errno != 0) {
    fprintf(stderr, "Failed to read " INPUT_DIR ": %s\n", strerror(read_errno));
    return 0;
  }

  if (num_devs == 0 && open_failures > 0) {
    fprintf(stderr,
            "Could not open any input device. linux_poll needs to be setgid "
            "input: sudo chown :input <path>/linux_poll && sudo chmod g+s "
            "<path>/linux_poll (and the filesystem can't be mounted nosuid)\n");
    return 0;
  }

  // Put drawing tablets ahead of touchpads
  if (num_devs > 1) {
    device *ordered = calloc(num_devs, sizeof(device));
    assert(ordered);

    size_t n = 0;
    for (size_t i = 0; i < num_devs; i++) {
      if (devs[i].is_pen) {
        ordered[n++] = devs[i];
      }
    }
    for (size_t i = 0; i < num_devs; i++) {
      if (!devs[i].is_pen) {
        ordered[n++] = devs[i];
      }
    }

    free(devs);
    devs = ordered;
  }

  *devices = devs;
  *num_devices = num_devs;

  return 1;
}

static int cmp_time(struct timespec a, struct timespec b) {
  if (a.tv_sec < b.tv_sec) {
    return -1;
  } else if (a.tv_sec > b.tv_sec) {
    return 1;
  } else if (a.tv_nsec < b.tv_nsec) {
    return -1;
  } else if (a.tv_nsec > b.tv_nsec) {
    return 1;
  } else {
    return 0;
  }
}

int read_absolute_input(device *device, struct timespec select_time) {
  struct input_event ev;

  struct timespec action_time;

  while (1) {
    int ret = read(device->fd, &ev, sizeof(ev));

    if (ret != 24) {
      return 0;
    }

    action_time.tv_sec = ev.input_event_sec;
    action_time.tv_nsec = ev.input_event_usec * 1000;

    if (cmp_time(action_time, select_time) < 0) {
      continue;
    }

    if (ev.type == EV_SYN) {
      if (ev.code == SYN_REPORT) {
        return 1;
      }
    }

    if (device->is_pen) {
      mt_slot *p = &device->slots[0];

      if (ev.type == EV_KEY && ev.code == BTN_TOUCH) {
        // Only the tip touching draws, hovering in range doesn't
        int32_t id = ev.value ? 0 : -1;
        if (id != p->tracking_id) {
          p->tracking_id = id;
          p->needs_update = 1;
        }
      } else if (ev.type == EV_ABS && ev.code == ABS_X) {
        if (ev.value != p->x) {
          p->x = ev.value;
          p->needs_update = 1;
        }
      } else if (ev.type == EV_ABS && ev.code == ABS_Y) {
        if (ev.value != p->y) {
          p->y = ev.value;
          p->needs_update = 1;
        }
      }

      continue;
    }

    if (ev.type != EV_ABS) {
      continue;
    }

    if (ev.code == ABS_MT_SLOT) {
      device->current_slot = ev.value;
      continue;
    }

    mt_slot *s = &device->slots[device->current_slot];

    if (ev.code == ABS_MT_TRACKING_ID) {
      if (ev.value != s->tracking_id) {
        s->tracking_id = ev.value;
        s->needs_update = 1;
      }

      continue;
    }

    if (ev.code == ABS_MT_POSITION_X) {
      if (ev.value != s->x) {
        s->x = ev.value;
        s->needs_update = 1;
      }

      continue;
    }

    if (ev.code == ABS_MT_POSITION_Y) {
      if (ev.value != s->y) {
        s->y = ev.value;
        s->needs_update = 1;
      }

      continue;
    }
  }
}

void write_device_updates(header_func write_header, const device *device) {
  uint64_t num_updated_slots = 0;

  for (int32_t i = 0; i < device->slot_count; i++) {
    if (device->slots[i].needs_update) {
      num_updated_slots++;
    }
  }

  if (num_updated_slots == 0) {
    return;
  }

  write_header();
  write_uint64(num_updated_slots);

  for (int32_t i = 0; i < device->slot_count; i++) {
    mt_slot *s = &device->slots[i];

    if (s->needs_update) {
      write_int32(i);
      write_int32(s->tracking_id);
      write_int32(s->x);
      write_int32(s->y);
      s->needs_update = 0;
    }
  }
}

void write_device_info(device *d) {
  write_string(d->name, d->name_len);
  write_int32(d->slot_count);
}
