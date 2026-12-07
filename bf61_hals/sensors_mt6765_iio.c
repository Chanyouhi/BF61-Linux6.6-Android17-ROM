/*
 * BF61 Linux 6.6 IIO Accelerometer HAL (sensors.mt6765.so)
 * Reads MiraMEMS MSA311-13 via /sys/bus/iio/devices/iio:device0
 * Pure Bionic C (libc + liblog only) - loaded by stock
 * android.hardware.sensors@2.X-subhal-mediatek.so via hw_get_module("sensors").
 * Preserves 100% original Sensors MultiHAL 2.0/2.1 interface & VINTF manifest
 * for universal Android 14/15/16/17 GSI compatibility.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

extern int __android_log_print(int prio, const char *tag, const char *fmt, ...);
#define LOG_TAG "sensors.bf61_iio"
#define ALOGI(...) __android_log_print(4, LOG_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(5, LOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(6, LOG_TAG, __VA_ARGS__)

#define MAKE_TAG_CONSTANT(A, B, C, D) \
    (((A) << 24) | ((B) << 16) | ((C) << 8) | (D))
#define HARDWARE_MODULE_TAG MAKE_TAG_CONSTANT('H', 'W', 'M', 'T')
#define HARDWARE_DEVICE_TAG MAKE_TAG_CONSTANT('H', 'W', 'D', 'T')

#define SENSORS_HARDWARE_MODULE_ID     "sensors"
#define SENSORS_MODULE_API_VERSION_0_1 0x0001
#define SENSORS_DEVICE_API_VERSION_1_3 0x01030001U

#define SENSOR_TYPE_META_DATA       0
#define SENSOR_TYPE_ACCELEROMETER   1
#define META_DATA_VERSION           1
#define META_DATA_FLUSH_COMPLETE    1
#define SENSOR_STATUS_ACCURACY_HIGH 3

#define HANDLE_ACCEL 1
#define IIO_FALLBACK "/sys/bus/iio/devices/iio:device0"

static int find_msa311_iio_base(char *out, size_t sz) {
    char path[128], name[64];
    for (int i = 0; i < 16; i++) {
        snprintf(path, sizeof(path), "/sys/bus/iio/devices/iio:device%d/name", i);
        int fd = open(path, O_RDONLY);
        if (fd >= 0) {
            ssize_t n = read(fd, name, sizeof(name) - 1);
            close(fd);
            if (n > 0) {
                name[n] = '\0';
                if (strncmp(name, "msa311", 6) == 0) {
                    snprintf(out, sz, "/sys/bus/iio/devices/iio:device%d", i);
                    return 0;
                }
            }
        }
    }
    for (int i = 0; i < 16; i++) {
        snprintf(path, sizeof(path), "/sys/bus/iio/devices/iio:device%d/in_accel_x_raw", i);
        if (access(path, R_OK) == 0) {
            snprintf(out, sz, "/sys/bus/iio/devices/iio:device%d", i);
            return 0;
        }
    }
    snprintf(out, sz, "%s", IIO_FALLBACK);
    return -1;
}

struct hw_module_t;
struct hw_device_t;

struct hw_module_methods_t {
    int (*open)(const struct hw_module_t *module, const char *id,
                struct hw_device_t **device);
};

struct hw_module_t {
    uint32_t tag;
    uint16_t module_api_version;
    uint16_t hal_api_version;
    const char *id;
    const char *name;
    const char *author;
    struct hw_module_methods_t *methods;
    void *dso;
    uint64_t reserved[32 - 7];
};

struct hw_device_t {
    uint32_t tag;
    uint32_t version;
    struct hw_module_t *module;
    uint64_t reserved[12];
    int (*close)(struct hw_device_t *device);
};

struct sensor_t {
    const char *name;
    const char *vendor;
    int version;
    int handle;
    int type;
    float maxRange;
    float resolution;
    float power;
    int32_t minDelay;
    uint32_t fifoReservedEventCount;
    uint32_t fifoMaxEventCount;
    const char *stringType;
    const char *requiredPermission;
    int32_t maxDelay;
    uint32_t flags;
    void *reserved[2];
};

typedef struct {
    union {
        float v[3];
        struct {
            float x;
            float y;
            float z;
        };
    };
    int8_t status;
    uint8_t reserved[3];
} sensors_vec_t;

typedef struct {
    int32_t what;
    int32_t sensor;
} meta_data_event_t;

typedef struct sensors_event_t {
    int32_t version;
    int32_t sensor;
    int32_t type;
    int32_t reserved0;
    int64_t timestamp;
    union {
        union {
            float data[16];
            sensors_vec_t acceleration;
        };
        uint64_t u64_data[8];
        meta_data_event_t meta_data;
    };
    uint32_t flags;
    uint32_t reserved1[3];
} sensors_event_t;

struct sensors_direct_mem_t;
struct sensors_direct_cfg_t;

struct sensors_poll_device_t {
    struct hw_device_t common;
    int (*activate)(struct sensors_poll_device_t *dev, int sensor_handle, int enabled);
    int (*setDelay)(struct sensors_poll_device_t *dev, int sensor_handle, int64_t sampling_period_ns);
    int (*poll)(struct sensors_poll_device_t *dev, sensors_event_t *data, int count);
};

struct sensors_poll_device_1 {
    struct sensors_poll_device_t v0;
    int (*batch)(struct sensors_poll_device_1 *dev, int sensor_handle, int flags,
                 int64_t sampling_period_ns, int64_t max_report_latency_ns);
    int (*flush)(struct sensors_poll_device_1 *dev, int sensor_handle);
    int (*inject_sensor_data)(struct sensors_poll_device_1 *dev, const sensors_event_t *data);
    int (*register_direct_channel)(struct sensors_poll_device_1 *dev,
                                   const struct sensors_direct_mem_t *mem, int channel_handle);
    int (*config_direct_report)(struct sensors_poll_device_1 *dev, int sensor_handle,
                                int channel_handle, const struct sensors_direct_cfg_t *config);
    void (*reserved_procs[5])(void);
};

struct sensors_module_t {
    struct hw_module_t common;
    int (*get_sensors_list)(struct sensors_module_t *module, struct sensor_t const **list);
    int (*set_operation_mode)(unsigned int mode);
};

typedef char check_sensors_event_size[(sizeof(sensors_event_t) == 104) ? 1 : -1];
typedef char check_sensor_t_size[(sizeof(struct sensor_t) == 96) ? 1 : -1];
typedef char check_hw_device_size[(sizeof(struct hw_device_t) == 120) ? 1 : -1];

static int parse_int_simple(const char *s, int *out) {
    int neg = 0, val = 0, any = 0;
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    if (*s == '-') { neg = 1; s++; }
    else if (*s == '+') { s++; }
    while (*s >= '0' && *s <= '9') {
        val = val * 10 + (*s - '0');
        any = 1;
        s++;
    }
    if (!any) return -1;
    *out = neg ? -val : val;
    return 0;
}

static int parse_float_simple(const char *s, float *out) {
    int neg = 0, any = 0;
    double val = 0.0, frac = 0.1;
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    if (*s == '-') { neg = 1; s++; }
    else if (*s == '+') { s++; }
    while (*s >= '0' && *s <= '9') {
        val = val * 10.0 + (double)(*s - '0');
        any = 1;
        s++;
    }
    if (*s == '.') {
        s++;
        while (*s >= '0' && *s <= '9') {
            val += (double)(*s - '0') * frac;
            frac *= 0.1;
            any = 1;
            s++;
        }
    }
    if (!any) return -1;
    *out = (float)(neg ? -val : val);
    return 0;
}

static int read_sysfs_str(const char *path, char *buf, size_t sz) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    ssize_t n = read(fd, buf, sz - 1);
    close(fd);
    if (n <= 0) return -1;
    buf[n] = '\0';
    return 0;
}

static int read_sysfs_int(const char *path, int *out) {
    char buf[64];
    if (read_sysfs_str(path, buf, sizeof(buf)) < 0) return -1;
    return parse_int_simple(buf, out);
}

static int64_t now_boottime_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_BOOTTIME, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
}

struct bf61_sensors_dev {
    struct sensors_poll_device_1 dev;
    pthread_mutex_t lock;
    pthread_cond_t cond;
    bool accel_enabled;
    int pending_flushes;
    int64_t delay_ns;
    float scale;
    char iio_base[96];
    bool closed;
};

static const struct sensor_t g_sensor_list[] = {
    {
        .name = "MSA311 Accelerometer",
        .vendor = "MiraMEMS",
        .version = 1,
        .handle = HANDLE_ACCEL,
        .type = SENSOR_TYPE_ACCELEROMETER,
        .maxRange = 156.9064f,
        .resolution = 0.00958f,
        .power = 0.15f,
        .minDelay = 10000,
        .fifoReservedEventCount = 0,
        .fifoMaxEventCount = 0,
        .stringType = "android.sensor.accelerometer",
        .requiredPermission = "",
        .maxDelay = 200000,
        .flags = 0,
        .reserved = { 0, 0 },
    },
};

static int bf61_activate(struct sensors_poll_device_t *dev, int handle, int enabled) {
    struct bf61_sensors_dev *s = (struct bf61_sensors_dev *)dev;
    if (handle != HANDLE_ACCEL) return -EINVAL;

    pthread_mutex_lock(&s->lock);
    s->accel_enabled = (enabled != 0);
    if (s->accel_enabled) {
        char path[160], buf[64];
        float sc = 0.0f;
        find_msa311_iio_base(s->iio_base, sizeof(s->iio_base));
        snprintf(path, sizeof(path), "%s/in_accel_scale", s->iio_base);
        if (read_sysfs_str(path, buf, sizeof(buf)) == 0 &&
            parse_float_simple(buf, &sc) == 0 && sc > 0.0f) {
            s->scale = sc;
        }
    }
    pthread_cond_broadcast(&s->cond);
    pthread_mutex_unlock(&s->lock);
    ALOGI("activate(handle=%d, enabled=%d) base=%s scale=%.6f", handle, enabled, s->iio_base, (double)s->scale);
    return 0;
}

static int bf61_set_delay(struct sensors_poll_device_t *dev, int handle, int64_t ns) {
    struct bf61_sensors_dev *s = (struct bf61_sensors_dev *)dev;
    if (handle != HANDLE_ACCEL) return -EINVAL;
    if (ns < 10000000LL) ns = 10000000LL;
    if (ns > 200000000LL) ns = 200000000LL;

    pthread_mutex_lock(&s->lock);
    s->delay_ns = ns;
    pthread_cond_broadcast(&s->cond);
    pthread_mutex_unlock(&s->lock);
    return 0;
}

static int bf61_batch(struct sensors_poll_device_1 *dev, int handle, int flags,
                      int64_t sampling_period_ns, int64_t max_report_latency_ns) {
    (void)flags;
    (void)max_report_latency_ns;
    return bf61_set_delay(&dev->v0, handle, sampling_period_ns);
}

static int bf61_flush(struct sensors_poll_device_1 *dev, int handle) {
    struct bf61_sensors_dev *s = (struct bf61_sensors_dev *)dev;
    if (handle != HANDLE_ACCEL) return -EINVAL;

    pthread_mutex_lock(&s->lock);
    if (!s->accel_enabled) {
        pthread_mutex_unlock(&s->lock);
        return -EINVAL;
    }
    s->pending_flushes++;
    pthread_cond_broadcast(&s->cond);
    pthread_mutex_unlock(&s->lock);
    return 0;
}

static int bf61_poll(struct sensors_poll_device_t *dev, sensors_event_t *data, int count) {
    struct bf61_sensors_dev *s = (struct bf61_sensors_dev *)dev;
    int produced = 0;

    if (!data || count <= 0) return -EINVAL;

    pthread_mutex_lock(&s->lock);
    while (!s->closed && !s->accel_enabled && s->pending_flushes == 0) {
        pthread_cond_wait(&s->cond, &s->lock);
    }
    if (s->closed) {
        pthread_mutex_unlock(&s->lock);
        return 0;
    }

    if (s->pending_flushes > 0) {
        s->pending_flushes--;
        memset(&data[0], 0, sizeof(sensors_event_t));
        data[0].version = META_DATA_VERSION;
        data[0].sensor = 0;
        data[0].type = SENSOR_TYPE_META_DATA;
        data[0].timestamp = 0;
        data[0].meta_data.what = META_DATA_FLUSH_COMPLETE;
        data[0].meta_data.sensor = HANDLE_ACCEL;
        pthread_mutex_unlock(&s->lock);
        return 1;
    }

    int64_t delay_ns = s->delay_ns;
    float scale = s->scale;
    pthread_mutex_unlock(&s->lock);

    usleep((useconds_t)(delay_ns / 1000LL));

    pthread_mutex_lock(&s->lock);
    bool still_enabled = s->accel_enabled && !s->closed;
    pthread_mutex_unlock(&s->lock);
    if (!still_enabled) return 0;

    char px[160], py[160], pz[160];
    snprintf(px, sizeof(px), "%s/in_accel_x_raw", s->iio_base);
    snprintf(py, sizeof(py), "%s/in_accel_y_raw", s->iio_base);
    snprintf(pz, sizeof(pz), "%s/in_accel_z_raw", s->iio_base);
    int rx = 0, ry = 0, rz = 0;
    if (read_sysfs_int(px, &rx) == 0 &&
        read_sysfs_int(py, &ry) == 0 &&
        read_sysfs_int(pz, &rz) == 0) {
        /*
         * Calibrated live on BF61 MSA311-13 (mounted on PCB back):
         *   upright:       raw_y < 0  -> android_y = -raw_y * scale (+1g)
         *   landscape L/R: android_x  = +raw_x * scale
         *   face-up flat:  raw_z > 0  -> android_z = +raw_z * scale (+1g)
         */
        float ax =  (float)rx * scale;
        float ay = -(float)ry * scale;
        float az =  (float)rz * scale;

        memset(&data[0], 0, sizeof(sensors_event_t));
        data[0].version = sizeof(sensors_event_t);
        data[0].sensor = HANDLE_ACCEL;
        data[0].type = SENSOR_TYPE_ACCELEROMETER;
        data[0].timestamp = now_boottime_ns();
        data[0].acceleration.x = ax;
        data[0].acceleration.y = ay;
        data[0].acceleration.z = az;
        data[0].acceleration.status = SENSOR_STATUS_ACCURACY_HIGH;
        produced = 1;
    }
    return produced;
}

static int bf61_close(struct hw_device_t *dev) {
    struct bf61_sensors_dev *s = (struct bf61_sensors_dev *)dev;
    pthread_mutex_lock(&s->lock);
    s->closed = true;
    pthread_cond_broadcast(&s->cond);
    pthread_mutex_unlock(&s->lock);
    pthread_cond_destroy(&s->cond);
    pthread_mutex_destroy(&s->lock);
    free(s);
    return 0;
}

static int bf61_open_sensors(const struct hw_module_t *module, const char *id,
                             struct hw_device_t **device) {
    (void)id;
    struct bf61_sensors_dev *s = calloc(1, sizeof(*s));
    if (!s) return -ENOMEM;

    pthread_mutex_init(&s->lock, NULL);
    pthread_cond_init(&s->cond, NULL);
    s->delay_ns = 20000000LL;
    s->scale = 0.076641f;

    char path[160], buf[64];
    float sc = 0.0f;
    find_msa311_iio_base(s->iio_base, sizeof(s->iio_base));
    snprintf(path, sizeof(path), "%s/in_accel_scale", s->iio_base);
    if (read_sysfs_str(path, buf, sizeof(buf)) == 0 &&
        parse_float_simple(buf, &sc) == 0 && sc > 0.0f) {
        s->scale = sc;
    }

    s->dev.v0.common.tag = HARDWARE_DEVICE_TAG;
    s->dev.v0.common.version = SENSORS_DEVICE_API_VERSION_1_3;
    s->dev.v0.common.module = (struct hw_module_t *)module;
    s->dev.v0.common.close = bf61_close;
    s->dev.v0.activate = bf61_activate;
    s->dev.v0.setDelay = bf61_set_delay;
    s->dev.v0.poll = bf61_poll;
    s->dev.batch = bf61_batch;
    s->dev.flush = bf61_flush;

    *device = &s->dev.v0.common;
    ALOGI("Opened BF61 MSA311 IIO sensors HAL (v1.3, base=%s, scale=%.6f)", s->iio_base, (double)s->scale);
    return 0;
}

static int bf61_get_sensors_list(struct sensors_module_t *module,
                                 struct sensor_t const **list) {
    (void)module;
    *list = g_sensor_list;
    return (int)(sizeof(g_sensor_list) / sizeof(g_sensor_list[0]));
}

static int bf61_set_operation_mode(unsigned int mode) {
    return (mode == 0) ? 0 : -EINVAL;
}

static struct hw_module_methods_t bf61_sensors_methods = {
    .open = bf61_open_sensors,
};

struct sensors_module_t HMI = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = SENSORS_MODULE_API_VERSION_0_1,
        .hal_api_version = 0,
        .id = SENSORS_HARDWARE_MODULE_ID,
        .name = "BF61 MSA311 IIO Sensors HAL",
        .author = "BF61 Linux 6.6 Port",
        .methods = &bf61_sensors_methods,
    },
    .get_sensors_list = bf61_get_sensors_list,
    .set_operation_mode = bf61_set_operation_mode,
};
