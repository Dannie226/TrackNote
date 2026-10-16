#include "device.h"

#include <linux/input-event-codes.h>
#include <linux/input.h>

#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "write.h"

#define LONG_BITS (sizeof(long) * 8)
#define LONG_COUNT(x) (((x) - 1) / LONG_BITS + 1)
#define test_bit(a, b) ((((a)[(b) / LONG_BITS]) >> ((b) % LONG_BITS)) & 1)

// Note: stdout carries the binary protocol, so diagnostics go to stderr only

int scan_for_devices(device **devices, size_t *num_devices) {
  assert(devices);
  assert(num_devices);

  if (*devices != NULL) {
    device *d = *devices;
    for (size_t i = 0; i < *num_devices; i++) {
      close(d[i].fd);
      free(d[i].name);
      free(d[i].slots);
    }

    free(d);
    *devices = NULL;
    *num_devices = 0;
  }

  DIR *ev = opendir("/dev/input/");
  if (ev == NULL) {
    perror("Failed to open /dev/input");
    return 0;
  }

  errno = 0;
  struct dirent *ent;

  size_t num_devs = 0;
  size_t dev_cap = 3;
  int denied = 0; // some devices couldn't be opened because of permissions
  device *devs = calloc(3, sizeof(device));
  assert(devs);

  while ((ent = readdir(ev)) != NULL) {
    if (ent->d_type == DT_DIR) {
      continue;
    }

    char s[12 + NAME_MAX] = {0};

    sprintf(s, "/dev/input/%s", ent->d_name);

    int fd = open(s, O_RDONLY | O_CLOEXEC);

    if (fd == -1) {
      if (errno == EACCES) {
        denied = 1;
      }
      errno = 0;
      continue;
    }

    int ret = 0;

    unsigned long events[LONG_COUNT(EV_MAX)] = {0};

    ret = ioctl(fd, EVIOCGBIT(0, sizeof(events)), events);

    if (ret == -1) {
      close(fd);
      errno = 0;
      continue;
    }

    unsigned long props[LONG_COUNT(INPUT_PROP_MAX)] = {0};

    ret = ioctl(fd, EVIOCGPROP(sizeof(props)), props);

    if (ret == -1) {
      close(fd);
      errno = 0;
      continue;
    }

    char name[257] = {0};

    ret = ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);

    if (ret == -1) {
      close(fd);
      errno = 0;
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

    unsigned long abs_events[LONG_COUNT(ABS_MAX)] = {0};

    ret = ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs_events)), abs_events);

    if (ret == -1) {
      close(fd);
      errno = 0;
      continue;
    }

    if (!test_bit(abs_events, ABS_MT_POSITION_X) ||
        !test_bit(abs_events, ABS_MT_POSITION_Y) ||
        !test_bit(abs_events, ABS_MT_SLOT) ||
        !test_bit(abs_events, ABS_MT_TRACKING_ID)) {
      close(fd);
      continue;
    }

    struct input_absinfo slots = {0};

    ret = ioctl(fd, EVIOCGABS(ABS_MT_SLOT), &slots);

    if (ret == -1) {
      close(fd);
      errno = 0;
      continue;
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

    for (int32_t i = 0; i <= slots.maximum; i++) {
      slot_buf[i].tracking_id = -1;
    }

    device i = {
        .name_len = name_length,
        .props = dev_props,
        .name = heap_name,
        .fd = fd,
        .slot_count = slots.maximum + 1,
        .slots = slot_buf,
    };

    devs[num_devs] = i;

    num_devs++;
  }

  closedir(ev);

  if (errno != 0) {
    perror("Failed to read directory");
    return 0;
  }

  // Nothing usable and something was locked: report it so the app can explain the permissions
  if (num_devs == 0 && denied) {
    free(devs);
    return 0;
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
    ssize_t ret = read(device->fd, &ev, sizeof(ev));

    if (ret != (ssize_t)sizeof(ev)) {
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

    if (ev.type != EV_ABS) {
      continue;
    }

    if (ev.code == ABS_MT_SLOT) {
      device->current_slot = ev.value;
      continue;
    }

    if (device->current_slot < 0 ||
        (size_t)device->current_slot >= device->slot_count) {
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

  for (size_t i = 0; i < device->slot_count; i++) {
    if (device->slots[i].needs_update) {
      num_updated_slots++;
    }
  }

  if (num_updated_slots == 0) {
    return;
  }

  write_header();
  write_uint64(num_updated_slots);

  for (size_t i = 0; i < device->slot_count; i++) {
    mt_slot *s = &device->slots[i];

    if (s->needs_update) {
      write_int32((int32_t)i);
      write_int32(s->tracking_id);
      write_int32(s->x);
      write_int32(s->y);
      s->needs_update = 0;
    }
  }
}

void write_device_info(device *d) {
  write_string(d->name, d->name_len);
  write_int32((int32_t)d->slot_count);
}
