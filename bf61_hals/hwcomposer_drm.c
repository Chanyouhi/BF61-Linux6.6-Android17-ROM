/*
 * BF61 Linux 6.6 Mainline DRM HWC2 HAL (hwcomposer.drm.so)
 * Zero-copy PowerVR GE8320 (gralloc.rogue.so ION DMA-BUF) -> mediatek-drm OVL0/DSI0
 * Pure Bionic C (libc + liblog only) - universal across Android 12/13/14/15/16/17!
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

/* Android liblog */
extern int __android_log_print(int prio, const char *tag, const char *fmt, ...);
#define LOG_TAG "hwcomposer.drm"
#define ALOGI(...) __android_log_print(4, LOG_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(5, LOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(6, LOG_TAG, __VA_ARGS__)

/* ---- Minimal self-contained Linux DRM UAPI (arm64 ABI exact) ---- */
struct drm_version {
    int version_major;
    int version_minor;
    int version_patchlevel;
    size_t name_len;
    char *name;
    size_t date_len;
    char *date;
    size_t desc_len;
    char *desc;
};

struct drm_mode_card_res {
    uint64_t fb_id_ptr;
    uint64_t crtc_id_ptr;
    uint64_t connector_id_ptr;
    uint64_t encoder_id_ptr;
    uint32_t count_fbs;
    uint32_t count_crtcs;
    uint32_t count_connectors;
    uint32_t count_encoders;
    uint32_t min_width;
    uint32_t max_width;
    uint32_t min_height;
    uint32_t max_height;
};

struct drm_mode_modeinfo {
    uint32_t clock;
    uint16_t hdisplay, hsync_start, hsync_end, htotal, hskew;
    uint16_t vdisplay, vsync_start, vsync_end, vtotal, vscan;
    uint32_t vrefresh;
    uint32_t flags;
    uint32_t type;
    char name[32];
};

struct drm_mode_get_connector {
    uint64_t encoders_ptr;
    uint64_t modes_ptr;
    uint64_t props_ptr;
    uint64_t prop_values_ptr;
    uint32_t count_modes;
    uint32_t count_props;
    uint32_t count_encoders;
    uint32_t encoder_id;
    uint32_t connector_id;
    uint32_t connector_type;
    uint32_t connector_type_id;
    uint32_t connection;
    uint32_t mm_width;
    uint32_t mm_height;
    uint32_t subpixel;
    uint32_t pad;
};

struct drm_mode_get_encoder {
    uint32_t encoder_id;
    uint32_t encoder_type;
    uint32_t crtc_id;
    uint32_t possible_crtcs;
    uint32_t possible_clones;
};

struct drm_mode_crtc {
    uint64_t set_connectors_ptr;
    uint32_t count_connectors;
    uint32_t crtc_id;
    uint32_t fb_id;
    uint32_t x;
    uint32_t y;
    uint32_t gamma_size;
    uint32_t mode_valid;
    struct drm_mode_modeinfo mode;
};

struct drm_mode_fb_cmd2 {
    uint32_t fb_id;
    uint32_t width;
    uint32_t height;
    uint32_t pixel_format;
    uint32_t flags;
    uint32_t handles[4];
    uint32_t pitches[4];
    uint32_t offsets[4];
    uint64_t modifier[4];
};

struct drm_mode_crtc_page_flip {
    uint32_t crtc_id;
    uint32_t fb_id;
    uint32_t flags;
    uint32_t reserved;
    uint64_t user_data;
};

struct drm_prime_handle {
    uint32_t handle;
    uint32_t flags;
    int32_t fd;
};

struct drm_gem_close {
    uint32_t handle;
    uint32_t pad;
};

struct drm_wait_vblank_request {
    uint32_t type;
    uint32_t sequence;
    unsigned long signal;
};

struct drm_wait_vblank_reply {
    uint32_t type;
    uint32_t sequence;
    long tval_sec;
    long tval_usec;
};

union drm_wait_vblank {
    struct drm_wait_vblank_request request;
    struct drm_wait_vblank_reply reply;
};

struct drm_event {
    uint32_t type;
    uint32_t length;
};

struct drm_event_vblank {
    struct drm_event base;
    uint64_t user_data;
    uint32_t tv_sec;
    uint32_t tv_usec;
    uint32_t sequence;
    uint32_t crtc_id;
};

#define DRM_IOCTL_BASE                  'd'
#define DRM_IO(nr)                      _IO(DRM_IOCTL_BASE, nr)
#define DRM_IOW(nr, type)               _IOW(DRM_IOCTL_BASE, nr, type)
#define DRM_IOWR(nr, type)              _IOWR(DRM_IOCTL_BASE, nr, type)

#define DRM_IOCTL_VERSION               DRM_IOWR(0x00, struct drm_version)
#define DRM_IOCTL_GEM_CLOSE             DRM_IOW(0x09, struct drm_gem_close)
#define DRM_IOCTL_SET_MASTER            DRM_IO(0x1e)
#define DRM_IOCTL_PRIME_FD_TO_HANDLE    DRM_IOWR(0x2e, struct drm_prime_handle)
#define DRM_IOCTL_WAIT_VBLANK           DRM_IOWR(0x3a, union drm_wait_vblank)
#define DRM_IOCTL_MODE_GETRESOURCES     DRM_IOWR(0xa0, struct drm_mode_card_res)
#define DRM_IOCTL_MODE_SETCRTC          DRM_IOWR(0xa2, struct drm_mode_crtc)
#define DRM_IOCTL_MODE_GETENCODER       DRM_IOWR(0xa6, struct drm_mode_get_encoder)
#define DRM_IOCTL_MODE_GETCONNECTOR     DRM_IOWR(0xa7, struct drm_mode_get_connector)
#define DRM_IOCTL_MODE_RMFB             DRM_IOWR(0xaf, unsigned int)
#define DRM_IOCTL_MODE_PAGE_FLIP        DRM_IOWR(0xb0, struct drm_mode_crtc_page_flip)
#define DRM_IOCTL_MODE_ADDFB2           DRM_IOWR(0xb8, struct drm_mode_fb_cmd2)

#define DRM_MODE_CONNECTED              1
#define DRM_MODE_TYPE_PREFERRED         (1 << 3)
#define DRM_MODE_PAGE_FLIP_EVENT        0x01
#define DRM_VBLANK_RELATIVE             0x01

#define FOURCC(a,b,c,d) ((uint32_t)(a) | ((uint32_t)(b)<<8) | ((uint32_t)(c)<<16) | ((uint32_t)(d)<<24))
#define DRM_FORMAT_XRGB8888             FOURCC('X','R','2','4')
#define DRM_FORMAT_XBGR8888             FOURCC('X','B','2','4')
#define DRM_FORMAT_ARGB8888             FOURCC('A','R','2','4')
#define DRM_FORMAT_ABGR8888             FOURCC('A','B','2','4')
#define DRM_FORMAT_RGB565               FOURCC('R','G','1','6')

/* ---- Android hardware/hardware.h & hwcomposer2.h ABI ---- */
#define HARDWARE_MODULE_TAG             0x48574d54
#define HARDWARE_DEVICE_TAG             0x48574454
#define HARDWARE_HAL_API_VERSION        0x0000
#define HWC_MODULE_API_VERSION_0_1      0x0001
#define HWC_DEVICE_API_VERSION_2_0      0x02000000

struct hw_module_t;
struct hw_device_t;

struct hw_module_methods_t {
    int (*open)(const struct hw_module_t *module, const char *id, struct hw_device_t **device);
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

typedef uint64_t hwc2_display_t;
typedef uint64_t hwc2_layer_t;
typedef uint32_t hwc2_config_t;
typedef void *hwc2_callback_data_t;
typedef void (*hwc2_function_pointer_t)(void);

typedef struct native_handle {
    int version;
    int numFds;
    int numInts;
    int data[0];
} native_handle_t;
typedef const native_handle_t *buffer_handle_t;

typedef struct hwc_rect { int left, top, right, bottom; } hwc_rect_t;
typedef struct hwc_frect { float left, top, right, bottom; } hwc_frect_t;
typedef struct hwc_region { size_t numRects; const hwc_rect_t *rects; } hwc_region_t;
typedef struct hwc_color { uint8_t r, g, b, a; } hwc_color_t;

typedef struct hwc2_device {
    struct hw_device_t common;
    void (*getCapabilities)(struct hwc2_device *device, uint32_t *outCount, int32_t *outCapabilities);
    hwc2_function_pointer_t (*getFunction)(struct hwc2_device *device, int32_t descriptor);
} hwc2_device_t;

/* HWC2 Error codes */
enum {
    HWC2_ERROR_NONE = 0,
    HWC2_ERROR_BAD_CONFIG = 1,
    HWC2_ERROR_BAD_DISPLAY = 2,
    HWC2_ERROR_BAD_LAYER = 3,
    HWC2_ERROR_BAD_PARAMETER = 4,
    HWC2_ERROR_HAS_CHANGES = 5,
    HWC2_ERROR_NO_RESOURCES = 6,
    HWC2_ERROR_NOT_VALIDATED = 7,
    HWC2_ERROR_UNSUPPORTED = 8,
};

/* HWC2 Attributes */
enum {
    HWC2_ATTRIBUTE_WIDTH = 1,
    HWC2_ATTRIBUTE_HEIGHT = 2,
    HWC2_ATTRIBUTE_VSYNC_PERIOD = 3,
    HWC2_ATTRIBUTE_DPI_X = 4,
    HWC2_ATTRIBUTE_DPI_Y = 5,
};

/* HWC2 Callbacks (AOSP hwcomposer2.h: INVALID=0, HOTPLUG=1, REFRESH=2, VSYNC=3) */
enum {
    HWC2_CALLBACK_INVALID = 0,
    HWC2_CALLBACK_HOTPLUG = 1,
    HWC2_CALLBACK_REFRESH = 2,
    HWC2_CALLBACK_VSYNC = 3,
};

/* HWC2 Composition */
enum {
    HWC2_COMPOSITION_INVALID = 0,
    HWC2_COMPOSITION_CLIENT = 1,
    HWC2_COMPOSITION_DEVICE = 2,
    HWC2_COMPOSITION_SOLID_COLOR = 3,
    HWC2_COMPOSITION_CURSOR = 4,
    HWC2_COMPOSITION_SIDEBAND = 5,
};

/* HWC2 Connection / Power / VSync */
enum { HWC2_CONNECTION_INVALID = 0, HWC2_CONNECTION_CONNECTED = 1, HWC2_CONNECTION_DISCONNECTED = 2 };
enum { HWC2_POWER_MODE_OFF = 0, HWC2_POWER_MODE_DOZE = 1, HWC2_POWER_MODE_ON = 2, HWC2_POWER_MODE_DOZE_SUSPEND = 3 };
enum { HWC2_VSYNC_INVALID = 0, HWC2_VSYNC_ENABLE = 1, HWC2_VSYNC_DISABLE = 2 };
enum { HWC2_DISPLAY_TYPE_INVALID = 0, HWC2_DISPLAY_TYPE_PHYSICAL = 1, HWC2_DISPLAY_TYPE_VIRTUAL = 2 };

/* HWC2 Function descriptors (AOSP hardware/libhardware/include/hardware/hwcomposer2.h) */
enum {
    HWC2_FUNCTION_INVALID = 0,
    HWC2_FUNCTION_ACCEPT_DISPLAY_CHANGES = 1,
    HWC2_FUNCTION_CREATE_LAYER = 2,
    HWC2_FUNCTION_CREATE_VIRTUAL_DISPLAY = 3,
    HWC2_FUNCTION_DESTROY_LAYER = 4,
    HWC2_FUNCTION_DESTROY_VIRTUAL_DISPLAY = 5,
    HWC2_FUNCTION_DUMP = 6,
    HWC2_FUNCTION_GET_ACTIVE_CONFIG = 7,
    HWC2_FUNCTION_GET_CHANGED_COMPOSITION_TYPES = 8,
    HWC2_FUNCTION_GET_CLIENT_TARGET_SUPPORT = 9,
    HWC2_FUNCTION_GET_COLOR_MODES = 10,
    HWC2_FUNCTION_GET_DISPLAY_ATTRIBUTE = 11,
    HWC2_FUNCTION_GET_DISPLAY_CONFIGS = 12,
    HWC2_FUNCTION_GET_DISPLAY_NAME = 13,
    HWC2_FUNCTION_GET_DISPLAY_REQUESTS = 14,
    HWC2_FUNCTION_GET_DISPLAY_TYPE = 15,
    HWC2_FUNCTION_GET_DOZE_SUPPORT = 16,
    HWC2_FUNCTION_GET_HDR_CAPABILITIES = 17,
    HWC2_FUNCTION_GET_MAX_VIRTUAL_DISPLAY_COUNT = 18,
    HWC2_FUNCTION_GET_RELEASE_FENCES = 19,
    HWC2_FUNCTION_PRESENT_DISPLAY = 20,
    HWC2_FUNCTION_REGISTER_CALLBACK = 21,
    HWC2_FUNCTION_SET_ACTIVE_CONFIG = 22,
    HWC2_FUNCTION_SET_CLIENT_TARGET = 23,
    HWC2_FUNCTION_SET_COLOR_MODE = 24,
    HWC2_FUNCTION_SET_COLOR_TRANSFORM = 25,
    HWC2_FUNCTION_SET_CURSOR_POSITION = 26,
    HWC2_FUNCTION_SET_LAYER_BLEND_MODE = 27,
    HWC2_FUNCTION_SET_LAYER_BUFFER = 28,
    HWC2_FUNCTION_SET_LAYER_COLOR = 29,
    HWC2_FUNCTION_SET_LAYER_COMPOSITION_TYPE = 30,
    HWC2_FUNCTION_SET_LAYER_DATASPACE = 31,
    HWC2_FUNCTION_SET_LAYER_DISPLAY_FRAME = 32,
    HWC2_FUNCTION_SET_LAYER_PLANE_ALPHA = 33,
    HWC2_FUNCTION_SET_LAYER_SIDEBAND_STREAM = 34,
    HWC2_FUNCTION_SET_LAYER_SOURCE_CROP = 35,
    HWC2_FUNCTION_SET_LAYER_SURFACE_DAMAGE = 36,
    HWC2_FUNCTION_SET_LAYER_TRANSFORM = 37,
    HWC2_FUNCTION_SET_LAYER_VISIBLE_REGION = 38,
    HWC2_FUNCTION_SET_LAYER_Z_ORDER = 39,
    HWC2_FUNCTION_SET_OUTPUT_BUFFER = 40,
    HWC2_FUNCTION_SET_POWER_MODE = 41,
    HWC2_FUNCTION_SET_VSYNC_ENABLED = 42,
    HWC2_FUNCTION_VALIDATE_DISPLAY = 43,
};

typedef void (*HWC2_PFN_HOTPLUG)(hwc2_callback_data_t, hwc2_display_t, int32_t);
typedef void (*HWC2_PFN_REFRESH)(hwc2_callback_data_t, hwc2_display_t);
typedef void (*HWC2_PFN_VSYNC)(hwc2_callback_data_t, hwc2_display_t, int64_t);

#define MAX_LAYERS 128

struct bf61_layer {
    bool in_use;
    hwc2_layer_t id;
    int32_t comp_type;
    bool changed;
};

struct bf61_hwc_dev {
    hwc2_device_t base;

    int drm_fd;
    uint32_t crtc_id;
    uint32_t connector_id;
    struct drm_mode_modeinfo mode;
    uint32_t disp_w;
    uint32_t disp_h;
    int32_t vsync_period_ns;

    pthread_mutex_t lock;
    pthread_mutex_t vsync_lock;
    pthread_cond_t vsync_cond;
    pthread_t vsync_thread;
    bool vsync_running;
    bool vsync_enabled;
    bool power_on;
    bool need_modeset;

    HWC2_PFN_HOTPLUG hotplug_cb;
    hwc2_callback_data_t hotplug_data;
    HWC2_PFN_REFRESH refresh_cb;
    hwc2_callback_data_t refresh_data;
    HWC2_PFN_VSYNC vsync_cb;
    hwc2_callback_data_t vsync_data;

    struct bf61_layer layers[MAX_LAYERS];
    uint64_t next_layer_id;

    buffer_handle_t client_target;
    int client_acquire_fence;

    uint32_t cur_fb;
    uint32_t cur_gem;
    uint64_t frame_count;
};

static inline struct bf61_hwc_dev *to_ctx(hwc2_device_t *dev) {
    return (struct bf61_hwc_dev *)dev;
}

static int wait_and_close_fence(int fd, int timeout_ms) {
    if (fd < 0) return 0;
    struct pollfd pfd = { .fd = fd, .events = POLLIN };
    int ret;
    do {
        ret = poll(&pfd, 1, timeout_ms);
    } while (ret < 0 && errno == EINTR);
    close(fd);
    return ret > 0 ? 0 : -1;
}

static int64_t monotonic_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
}

static int drm_open_mediatek(struct bf61_hwc_dev *ctx) {
    char path[64];
    char name[64];
    for (int i = 0; i < 4; i++) {
        snprintf(path, sizeof(path), "/dev/dri/card%d", i);
        int fd = open(path, O_RDWR | O_CLOEXEC);
        if (fd < 0) continue;
        memset(name, 0, sizeof(name));
        struct drm_version ver;
        memset(&ver, 0, sizeof(ver));
        ver.name = name;
        ver.name_len = sizeof(name) - 1;
        if (ioctl(fd, DRM_IOCTL_VERSION, &ver) == 0) {
            ALOGI("Probed %s: driver='%s'", path, name);
            if (strncmp(name, "mediatek", 8) == 0) {
                ioctl(fd, DRM_IOCTL_SET_MASTER, 0);
                ctx->drm_fd = fd;
                return 0;
            }
        }
        close(fd);
    }
    ALOGE("Could not find mediatek DRM device in /dev/dri/card0..3");
    return -ENODEV;
}

static int drm_init_display(struct bf61_hwc_dev *ctx) {
    struct drm_mode_card_res res;
    memset(&res, 0, sizeof(res));
    if (ioctl(ctx->drm_fd, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0) {
        ALOGE("DRM_IOCTL_MODE_GETRESOURCES failed: %d", errno);
        return -errno;
    }

    uint32_t crtcs[16] = {0}, conns[16] = {0}, encs[16] = {0}, fbs[16] = {0};
    res.crtc_id_ptr = (uint64_t)(uintptr_t)crtcs;
    res.connector_id_ptr = (uint64_t)(uintptr_t)conns;
    res.encoder_id_ptr = (uint64_t)(uintptr_t)encs;
    res.fb_id_ptr = (uint64_t)(uintptr_t)fbs;
    if (res.count_crtcs > 16) res.count_crtcs = 16;
    if (res.count_connectors > 16) res.count_connectors = 16;
    if (res.count_encoders > 16) res.count_encoders = 16;
    if (res.count_fbs > 16) res.count_fbs = 16;

    if (ioctl(ctx->drm_fd, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0) {
        ALOGE("DRM_IOCTL_MODE_GETRESOURCES(2) failed: %d", errno);
        return -errno;
    }

    for (uint32_t i = 0; i < res.count_connectors; i++) {
        struct drm_mode_get_connector conn;
        memset(&conn, 0, sizeof(conn));
        conn.connector_id = conns[i];
        if (ioctl(ctx->drm_fd, DRM_IOCTL_MODE_GETCONNECTOR, &conn) < 0) continue;

        struct drm_mode_modeinfo modes[16];
        uint32_t c_encs[16] = {0};
        uint32_t props[32] = {0};
        uint64_t prop_vals[32] = {0};
        if (conn.count_modes > 16) conn.count_modes = 16;
        if (conn.count_encoders > 16) conn.count_encoders = 16;
        if (conn.count_props > 32) conn.count_props = 32;
        conn.modes_ptr = (uint64_t)(uintptr_t)modes;
        conn.encoders_ptr = (uint64_t)(uintptr_t)c_encs;
        conn.props_ptr = (uint64_t)(uintptr_t)props;
        conn.prop_values_ptr = (uint64_t)(uintptr_t)prop_vals;
        if (ioctl(ctx->drm_fd, DRM_IOCTL_MODE_GETCONNECTOR, &conn) < 0) continue;

        if (conn.connection == DRM_MODE_CONNECTED && conn.count_modes > 0) {
            ctx->connector_id = conn.connector_id;
            ctx->mode = modes[0];
            for (uint32_t m = 0; m < conn.count_modes; m++) {
                if (modes[m].type & DRM_MODE_TYPE_PREFERRED) {
                    ctx->mode = modes[m];
                    break;
                }
            }
            ctx->disp_w = ctx->mode.hdisplay;
            ctx->disp_h = ctx->mode.vdisplay;
            uint32_t vref = ctx->mode.vrefresh ? ctx->mode.vrefresh : 60;
            ctx->vsync_period_ns = (int32_t)(1000000000ULL / vref);

            /* Find CRTC via encoder or fallback to crtcs[0] */
            ctx->crtc_id = res.count_crtcs ? crtcs[0] : 0;
            uint32_t enc_id = conn.encoder_id ? conn.encoder_id : (conn.count_encoders ? c_encs[0] : 0);
            if (enc_id) {
                struct drm_mode_get_encoder enc;
                memset(&enc, 0, sizeof(enc));
                enc.encoder_id = enc_id;
                if (ioctl(ctx->drm_fd, DRM_IOCTL_MODE_GETENCODER, &enc) == 0) {
                    if (enc.crtc_id) {
                        ctx->crtc_id = enc.crtc_id;
                    } else {
                        for (uint32_t c = 0; c < res.count_crtcs; c++) {
                            if (enc.possible_crtcs & (1u << c)) {
                                ctx->crtc_id = crtcs[c];
                                break;
                            }
                        }
                    }
                }
            }
            ALOGI("Selected DRM display: conn=%u crtc=%u mode=%ux%u@%uHz (clock=%u kHz, period=%d ns)",
                  ctx->connector_id, ctx->crtc_id, ctx->disp_w, ctx->disp_h,
                  vref, ctx->mode.clock, ctx->vsync_period_ns);
            return 0;
        }
    }

    ALOGE("No connected DRM display found!");
    return -ENODEV;
}

static void *vsync_thread_fn(void *arg) {
    struct bf61_hwc_dev *ctx = (struct bf61_hwc_dev *)arg;
    while (ctx->vsync_running) {
        pthread_mutex_lock(&ctx->vsync_lock);
        while (ctx->vsync_running && (!ctx->vsync_enabled || !ctx->power_on)) {
            pthread_cond_wait(&ctx->vsync_cond, &ctx->vsync_lock);
        }
        bool run = ctx->vsync_running;
        pthread_mutex_unlock(&ctx->vsync_lock);
        if (!run) break;

        union drm_wait_vblank vbl;
        memset(&vbl, 0, sizeof(vbl));
        vbl.request.type = DRM_VBLANK_RELATIVE;
        vbl.request.sequence = 1;

        int64_t ts_ns;
        if (ioctl(ctx->drm_fd, DRM_IOCTL_WAIT_VBLANK, &vbl) == 0) {
            ts_ns = (int64_t)vbl.reply.tval_sec * 1000000000LL +
                    (int64_t)vbl.reply.tval_usec * 1000LL;
            if (ts_ns <= 0) ts_ns = monotonic_ns();
        } else {
            usleep(16667);
            ts_ns = monotonic_ns();
        }

        pthread_mutex_lock(&ctx->vsync_lock);
        HWC2_PFN_VSYNC cb = ctx->vsync_cb;
        hwc2_callback_data_t data = ctx->vsync_data;
        bool en = ctx->vsync_enabled && ctx->power_on;
        pthread_mutex_unlock(&ctx->vsync_lock);

        if (en && cb) {
            cb(data, 0, ts_ns);
        }
    }
    return NULL;
}

/* ---- HWC2 API implementation ---- */
static void hwc2_get_capabilities(hwc2_device_t *dev, uint32_t *outCount, int32_t *outCaps) {
    (void)dev;
    (void)outCaps;
    if (outCount) *outCount = 0;
}

static int32_t hwc2_accept_display_changes(hwc2_device_t *dev, hwc2_display_t disp) {
    struct bf61_hwc_dev *ctx = to_ctx(dev);
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    pthread_mutex_lock(&ctx->lock);
    for (int i = 0; i < MAX_LAYERS; i++) {
        if (ctx->layers[i].in_use && ctx->layers[i].changed) {
            ctx->layers[i].comp_type = HWC2_COMPOSITION_CLIENT;
            ctx->layers[i].changed = false;
        }
    }
    pthread_mutex_unlock(&ctx->lock);
    return HWC2_ERROR_NONE;
}

static int32_t hwc2_create_layer(hwc2_device_t *dev, hwc2_display_t disp, hwc2_layer_t *outLayer) {
    struct bf61_hwc_dev *ctx = to_ctx(dev);
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    if (!outLayer) return HWC2_ERROR_BAD_PARAMETER;
    pthread_mutex_lock(&ctx->lock);
    for (int i = 0; i < MAX_LAYERS; i++) {
        if (!ctx->layers[i].in_use) {
            ctx->layers[i].in_use = true;
            ctx->layers[i].id = ++ctx->next_layer_id;
            ctx->layers[i].comp_type = HWC2_COMPOSITION_DEVICE;
            ctx->layers[i].changed = false;
            *outLayer = ctx->layers[i].id;
            pthread_mutex_unlock(&ctx->lock);
            return HWC2_ERROR_NONE;
        }
    }
    pthread_mutex_unlock(&ctx->lock);
    return HWC2_ERROR_NO_RESOURCES;
}

static int32_t hwc2_destroy_layer(hwc2_device_t *dev, hwc2_display_t disp, hwc2_layer_t layer) {
    struct bf61_hwc_dev *ctx = to_ctx(dev);
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    pthread_mutex_lock(&ctx->lock);
    for (int i = 0; i < MAX_LAYERS; i++) {
        if (ctx->layers[i].in_use && ctx->layers[i].id == layer) {
            ctx->layers[i].in_use = false;
            pthread_mutex_unlock(&ctx->lock);
            return HWC2_ERROR_NONE;
        }
    }
    pthread_mutex_unlock(&ctx->lock);
    return HWC2_ERROR_BAD_LAYER;
}

static int32_t hwc2_create_virtual_display(hwc2_device_t *dev, uint32_t w, uint32_t h, int32_t *fmt, hwc2_display_t *outDisp) {
    (void)dev; (void)w; (void)h; (void)fmt; (void)outDisp;
    return HWC2_ERROR_NO_RESOURCES;
}

static int32_t hwc2_destroy_virtual_display(hwc2_device_t *dev, hwc2_display_t disp) {
    (void)dev; (void)disp;
    return HWC2_ERROR_BAD_DISPLAY;
}

static void hwc2_dump(hwc2_device_t *dev, uint32_t *outSize, char *outBuffer) {
    struct bf61_hwc_dev *ctx = to_ctx(dev);
    char tmp[256];
    int len = snprintf(tmp, sizeof(tmp),
                       "BF61 DRM HWC2: %ux%u crtc=%u conn=%u cur_fb=%u frames=%" PRIu64 "\n",
                       ctx->disp_w, ctx->disp_h, ctx->crtc_id, ctx->connector_id,
                       ctx->cur_fb, ctx->frame_count);
    if (!outBuffer) {
        if (outSize) *outSize = (uint32_t)len;
        return;
    }
    if (outSize && *outSize > 0) {
        uint32_t n = (uint32_t)len < *outSize ? (uint32_t)len : *outSize;
        memcpy(outBuffer, tmp, n);
        *outSize = n;
    }
}

static int32_t hwc2_get_active_config(hwc2_device_t *dev, hwc2_display_t disp, hwc2_config_t *outConfig) {
    (void)dev;
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    if (!outConfig) return HWC2_ERROR_BAD_PARAMETER;
    *outConfig = 0;
    return HWC2_ERROR_NONE;
}

static int32_t hwc2_get_changed_composition_types(hwc2_device_t *dev, hwc2_display_t disp,
                                                  uint32_t *outNum, hwc2_layer_t *outLayers, int32_t *outTypes) {
    struct bf61_hwc_dev *ctx = to_ctx(dev);
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    if (!outNum) return HWC2_ERROR_BAD_PARAMETER;
    pthread_mutex_lock(&ctx->lock);
    uint32_t count = 0;
    for (int i = 0; i < MAX_LAYERS; i++) {
        if (ctx->layers[i].in_use && ctx->layers[i].changed) {
            if (outLayers && outTypes && count < *outNum) {
                outLayers[count] = ctx->layers[i].id;
                outTypes[count] = HWC2_COMPOSITION_CLIENT;
            }
            count++;
        }
    }
    *outNum = count;
    pthread_mutex_unlock(&ctx->lock);
    return HWC2_ERROR_NONE;
}

static int32_t hwc2_get_client_target_support(hwc2_device_t *dev, hwc2_display_t disp,
                                              uint32_t w, uint32_t h, int32_t fmt, int32_t ds) {
    struct bf61_hwc_dev *ctx = to_ctx(dev);
    (void)ds;
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    if (w == ctx->disp_w && h == ctx->disp_h && (fmt == 1 || fmt == 2 || fmt == 4 || fmt == 5))
        return HWC2_ERROR_NONE;
    return HWC2_ERROR_UNSUPPORTED;
}

static int32_t hwc2_get_color_modes(hwc2_device_t *dev, hwc2_display_t disp, uint32_t *outNum, int32_t *outModes) {
    (void)dev;
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    if (!outNum) return HWC2_ERROR_BAD_PARAMETER;
    if (!outModes) {
        *outNum = 1;
        return HWC2_ERROR_NONE;
    }
    if (*outNum >= 1) outModes[0] = 0; /* HAL_COLOR_MODE_NATIVE */
    *outNum = 1;
    return HWC2_ERROR_NONE;
}

static int32_t hwc2_get_display_attribute(hwc2_device_t *dev, hwc2_display_t disp,
                                          hwc2_config_t cfg, int32_t attr, int32_t *outVal) {
    struct bf61_hwc_dev *ctx = to_ctx(dev);
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    if (cfg != 0) return HWC2_ERROR_BAD_CONFIG;
    if (!outVal) return HWC2_ERROR_BAD_PARAMETER;
    switch (attr) {
    case HWC2_ATTRIBUTE_WIDTH:        *outVal = (int32_t)ctx->disp_w; return HWC2_ERROR_NONE;
    case HWC2_ATTRIBUTE_HEIGHT:       *outVal = (int32_t)ctx->disp_h; return HWC2_ERROR_NONE;
    case HWC2_ATTRIBUTE_VSYNC_PERIOD: *outVal = ctx->vsync_period_ns; return HWC2_ERROR_NONE;
    case HWC2_ATTRIBUTE_DPI_X:        *outVal = 210000; return HWC2_ERROR_NONE;
    case HWC2_ATTRIBUTE_DPI_Y:        *outVal = 210000; return HWC2_ERROR_NONE;
    default:                          return HWC2_ERROR_BAD_PARAMETER;
    }
}

static int32_t hwc2_get_display_configs(hwc2_device_t *dev, hwc2_display_t disp, uint32_t *outNum, hwc2_config_t *outCfgs) {
    (void)dev;
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    if (!outNum) return HWC2_ERROR_BAD_PARAMETER;
    if (!outCfgs) {
        *outNum = 1;
        return HWC2_ERROR_NONE;
    }
    if (*outNum >= 1) outCfgs[0] = 0;
    *outNum = 1;
    return HWC2_ERROR_NONE;
}

static int32_t hwc2_get_display_name(hwc2_device_t *dev, hwc2_display_t disp, uint32_t *outSize, char *outName) {
    (void)dev;
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    static const char name[] = "BF61-DSI-1";
    uint32_t len = (uint32_t)(sizeof(name) - 1);
    if (!outName) {
        if (outSize) *outSize = len;
        return HWC2_ERROR_NONE;
    }
    if (outSize) {
        uint32_t n = len < *outSize ? len : *outSize;
        memcpy(outName, name, n);
        *outSize = n;
    }
    return HWC2_ERROR_NONE;
}

static int32_t hwc2_get_display_requests(hwc2_device_t *dev, hwc2_display_t disp, int32_t *outDispReqs,
                                         uint32_t *outNum, hwc2_layer_t *outLayers, int32_t *outLayerReqs) {
    (void)dev; (void)outLayers; (void)outLayerReqs;
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    if (outDispReqs) *outDispReqs = 0;
    if (outNum) *outNum = 0;
    return HWC2_ERROR_NONE;
}

static int32_t hwc2_get_display_type(hwc2_device_t *dev, hwc2_display_t disp, int32_t *outType) {
    (void)dev;
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    if (outType) *outType = HWC2_DISPLAY_TYPE_PHYSICAL;
    return HWC2_ERROR_NONE;
}

static int32_t hwc2_get_doze_support(hwc2_device_t *dev, hwc2_display_t disp, int32_t *outSupport) {
    (void)dev;
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    if (outSupport) *outSupport = 0;
    return HWC2_ERROR_NONE;
}

static int32_t hwc2_get_hdr_capabilities(hwc2_device_t *dev, hwc2_display_t disp, uint32_t *outNum,
                                         int32_t *outTypes, float *outMaxLum, float *outMaxAvg, float *outMinLum) {
    (void)dev; (void)outTypes;
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    if (outNum) *outNum = 0;
    if (outMaxLum) *outMaxLum = 0.0f;
    if (outMaxAvg) *outMaxAvg = 0.0f;
    if (outMinLum) *outMinLum = 0.0f;
    return HWC2_ERROR_NONE;
}

static uint32_t hwc2_get_max_virtual_display_count(hwc2_device_t *dev) {
    (void)dev;
    return 0;
}

static int32_t hwc2_get_release_fences(hwc2_device_t *dev, hwc2_display_t disp,
                                       uint32_t *outNum, hwc2_layer_t *outLayers, int32_t *outFences) {
    (void)dev; (void)outLayers; (void)outFences;
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    if (outNum) *outNum = 0;
    return HWC2_ERROR_NONE;
}

static int32_t hwc2_set_client_target(hwc2_device_t *dev, hwc2_display_t disp,
                                      buffer_handle_t target, int32_t acquireFence,
                                      int32_t dataspace, hwc_region_t damage) {
    struct bf61_hwc_dev *ctx = to_ctx(dev);
    (void)dataspace; (void)damage;
    if (disp != 0) {
        if (acquireFence >= 0) close(acquireFence);
        return HWC2_ERROR_BAD_DISPLAY;
    }
    pthread_mutex_lock(&ctx->lock);
    if (ctx->client_acquire_fence >= 0) {
        close(ctx->client_acquire_fence);
        ctx->client_acquire_fence = -1;
    }
    ctx->client_target = target;
    ctx->client_acquire_fence = acquireFence;
    pthread_mutex_unlock(&ctx->lock);
    return HWC2_ERROR_NONE;
}

/* Extract IMG_native_handle_t fields verified from BF61 libgralloc_extra.so:
 * +0x00 version(12), +0x04 numFds, +0x08 numInts,
 * +0x0c data[0]=ge_fd, +0x10 data[1]=ion_fd,
 * +0x1c width, +0x20 height, +0x24 format, +0x28 stride_px
 */
static int import_client_target_fb(struct bf61_hwc_dev *ctx, buffer_handle_t h,
                                   uint32_t *out_fb, uint32_t *out_gem) {
    if (!h || h->numFds < 1) return -EINVAL;

    const uint8_t *raw = (const uint8_t *)h;
    int32_t w = (int32_t)ctx->disp_w;
    int32_t ht = (int32_t)ctx->disp_h;
    int32_t fmt = 1;
    int32_t stride_px = (int32_t)ctx->disp_w;

    /* Validate IMG_native_handle_t size (numFds + numInts >= 21 in libgralloc_extra.so) */
    if (h->version == (int)sizeof(native_handle_t) && (h->numFds + h->numInts) >= 21) {
        int32_t hw_w, hw_h, hw_fmt, hw_stride;
        memcpy(&hw_w, raw + 0x1c, 4);
        memcpy(&hw_h, raw + 0x20, 4);
        memcpy(&hw_fmt, raw + 0x24, 4);
        memcpy(&hw_stride, raw + 0x28, 4);
        if (hw_w > 0 && hw_w <= 4096 && hw_h > 0 && hw_h <= 4096) {
            w = hw_w;
            ht = hw_h;
            fmt = hw_fmt;
            if (hw_stride >= hw_w && hw_stride <= 8192)
                stride_px = hw_stride;
            else
                stride_px = hw_w;
        }
    }

    /* Try ION DMA-BUF fd: data[1] for MTK IMG_native_handle_t (numFds >= 2), fallback data[0] */
    struct drm_prime_handle prime;
    memset(&prime, 0, sizeof(prime));
    int cand_fds[2];
    int ncands = 0;
    if (h->numFds >= 2 && h->data[1] >= 0) cand_fds[ncands++] = h->data[1];
    if (h->data[0] >= 0) cand_fds[ncands++] = h->data[0];

    int prime_ok = 0;
    int used_fd = -1;
    for (int i = 0; i < ncands; i++) {
        memset(&prime, 0, sizeof(prime));
        prime.fd = cand_fds[i];
        if (ioctl(ctx->drm_fd, DRM_IOCTL_PRIME_FD_TO_HANDLE, &prime) == 0 && prime.handle != 0) {
            prime_ok = 1;
            used_fd = cand_fds[i];
            break;
        }
    }
    if (!prime_ok) {
        if (ctx->frame_count < 10) {
            ALOGE("PRIME_FD_TO_HANDLE failed (errno=%d, numFds=%d, d0=%d, d1=%d, %dx%d stride=%d fmt=%d)",
                  errno, h->numFds, h->data[0], h->numFds >= 2 ? h->data[1] : -1, w, ht, stride_px, fmt);
        }
        return -errno;
    }

    uint32_t bpp = (fmt == 4) ? 2 : 4;
    uint32_t fourccs[3];
    if (fmt == 4) {
        fourccs[0] = DRM_FORMAT_RGB565;
        fourccs[1] = DRM_FORMAT_XBGR8888;
        fourccs[2] = DRM_FORMAT_XRGB8888;
    } else if (fmt == 5) {
        fourccs[0] = DRM_FORMAT_XRGB8888;
        fourccs[1] = DRM_FORMAT_ARGB8888;
        fourccs[2] = DRM_FORMAT_XBGR8888;
    } else {
        fourccs[0] = DRM_FORMAT_XBGR8888;
        fourccs[1] = DRM_FORMAT_ABGR8888;
        fourccs[2] = DRM_FORMAT_XRGB8888;
    }

    struct drm_mode_fb_cmd2 fb;
    int fb_ok = 0;
    for (int f = 0; f < 3; f++) {
        memset(&fb, 0, sizeof(fb));
        fb.width = (uint32_t)w;
        fb.height = (uint32_t)ht;
        fb.pixel_format = fourccs[f];
        fb.handles[0] = prime.handle;
        fb.pitches[0] = (uint32_t)stride_px * bpp;
        fb.offsets[0] = 0;
        if (ioctl(ctx->drm_fd, DRM_IOCTL_MODE_ADDFB2, &fb) == 0 && fb.fb_id != 0) {
            fb_ok = 1;
            if (ctx->frame_count == 0) {
                ALOGI("First frame imported OK! fd=%d gem=%u fb=%u %dx%d pitch=%u fourcc=0x%08x (hal_fmt=%d)",
                      used_fd, prime.handle, fb.fb_id, w, ht, fb.pitches[0], fb.pixel_format, fmt);
            }
            break;
        }
    }
    if (!fb_ok) {
        ALOGE("DRM_IOCTL_MODE_ADDFB2 failed (errno=%d, gem=%u, %dx%d pitch=%u fmt=%d)",
              errno, prime.handle, w, ht, (uint32_t)stride_px * bpp, fmt);
        struct drm_gem_close gc = { .handle = prime.handle, .pad = 0 };
        ioctl(ctx->drm_fd, DRM_IOCTL_GEM_CLOSE, &gc);
        return -errno;
    }

    *out_fb = fb.fb_id;
    *out_gem = prime.handle;
    return 0;
}

static void free_drm_fb(int drm_fd, uint32_t fb_id, uint32_t gem_handle) {
    if (fb_id) ioctl(drm_fd, DRM_IOCTL_MODE_RMFB, &fb_id);
    if (gem_handle) {
        struct drm_gem_close gc = { .handle = gem_handle, .pad = 0 };
        ioctl(drm_fd, DRM_IOCTL_GEM_CLOSE, &gc);
    }
}

static int32_t hwc2_present_display(hwc2_device_t *dev, hwc2_display_t disp, int32_t *outPresentFence) {
    struct bf61_hwc_dev *ctx = to_ctx(dev);
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    if (outPresentFence) *outPresentFence = -1;

    pthread_mutex_lock(&ctx->lock);
    int acq = ctx->client_acquire_fence;
    ctx->client_acquire_fence = -1;
    buffer_handle_t target = ctx->client_target;
    bool on = ctx->power_on;
    pthread_mutex_unlock(&ctx->lock);

    wait_and_close_fence(acq, 1000);

    if (!on || !target) return HWC2_ERROR_NONE;

    pthread_mutex_lock(&ctx->lock);
    uint32_t new_fb = 0, new_gem = 0;
    if (import_client_target_fb(ctx, target, &new_fb, &new_gem) != 0) {
        pthread_mutex_unlock(&ctx->lock);
        return HWC2_ERROR_NONE;
    }

    int ret = -1;
    if (!ctx->need_modeset && ctx->cur_fb != 0) {
        struct drm_mode_crtc_page_flip pf;
        memset(&pf, 0, sizeof(pf));
        pf.crtc_id = ctx->crtc_id;
        pf.fb_id = new_fb;
        pf.flags = DRM_MODE_PAGE_FLIP_EVENT;
        pf.user_data = ctx->frame_count;
        ret = ioctl(ctx->drm_fd, DRM_IOCTL_MODE_PAGE_FLIP, &pf);
        if (ret == 0) {
            struct pollfd pfd = { .fd = ctx->drm_fd, .events = POLLIN };
            int pr;
            do {
                pr = poll(&pfd, 1, 100);
            } while (pr < 0 && errno == EINTR);
            if (pr > 0) {
                uint8_t evbuf[256];
                (void)read(ctx->drm_fd, evbuf, sizeof(evbuf));
            }
        }
    }

    if (ret != 0) {
        struct drm_mode_crtc crtc;
        memset(&crtc, 0, sizeof(crtc));
        crtc.crtc_id = ctx->crtc_id;
        crtc.fb_id = new_fb;
        crtc.set_connectors_ptr = (uint64_t)(uintptr_t)&ctx->connector_id;
        crtc.count_connectors = 1;
        crtc.mode_valid = 1;
        crtc.mode = ctx->mode;
        ret = ioctl(ctx->drm_fd, DRM_IOCTL_MODE_SETCRTC, &crtc);
        if (ret == 0) {
            ctx->need_modeset = false;
        } else if (ctx->frame_count < 10) {
            ALOGE("DRM_IOCTL_MODE_SETCRTC failed: errno=%d fb=%u", errno, new_fb);
        }
    }

    if (ret == 0) {
        uint32_t old_fb = ctx->cur_fb;
        uint32_t old_gem = ctx->cur_gem;
        ctx->cur_fb = new_fb;
        ctx->cur_gem = new_gem;
        ctx->frame_count++;
        if (old_fb || old_gem) free_drm_fb(ctx->drm_fd, old_fb, old_gem);
    } else {
        free_drm_fb(ctx->drm_fd, new_fb, new_gem);
    }

    pthread_mutex_unlock(&ctx->lock);
    return HWC2_ERROR_NONE;
}

static int32_t hwc2_register_callback(hwc2_device_t *dev, int32_t desc,
                                      hwc2_callback_data_t data, hwc2_function_pointer_t fn) {
    struct bf61_hwc_dev *ctx = to_ctx(dev);
    pthread_mutex_lock(&ctx->vsync_lock);
    switch (desc) {
    case HWC2_CALLBACK_HOTPLUG:
        ctx->hotplug_cb = (HWC2_PFN_HOTPLUG)fn;
        ctx->hotplug_data = data;
        pthread_mutex_unlock(&ctx->vsync_lock);
        if (fn) {
            ALOGI("Delivering initial HOTPLUG_CONNECTED for primary display 0");
            ((HWC2_PFN_HOTPLUG)fn)(data, 0, HWC2_CONNECTION_CONNECTED);
        }
        return HWC2_ERROR_NONE;
    case HWC2_CALLBACK_REFRESH:
        ctx->refresh_cb = (HWC2_PFN_REFRESH)fn;
        ctx->refresh_data = data;
        pthread_mutex_unlock(&ctx->vsync_lock);
        return HWC2_ERROR_NONE;
    case HWC2_CALLBACK_VSYNC:
        ctx->vsync_cb = (HWC2_PFN_VSYNC)fn;
        ctx->vsync_data = data;
        pthread_cond_signal(&ctx->vsync_cond);
        pthread_mutex_unlock(&ctx->vsync_lock);
        return HWC2_ERROR_NONE;
    default:
        pthread_mutex_unlock(&ctx->vsync_lock);
        return HWC2_ERROR_BAD_PARAMETER;
    }
}

static int32_t hwc2_set_active_config(hwc2_device_t *dev, hwc2_display_t disp, hwc2_config_t cfg) {
    (void)dev;
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    if (cfg != 0) return HWC2_ERROR_BAD_CONFIG;
    return HWC2_ERROR_NONE;
}

static int32_t hwc2_set_color_mode(hwc2_device_t *dev, hwc2_display_t disp, int32_t mode) {
    (void)dev; (void)mode;
    return disp == 0 ? HWC2_ERROR_NONE : HWC2_ERROR_BAD_DISPLAY;
}

static int32_t hwc2_set_color_transform(hwc2_device_t *dev, hwc2_display_t disp, const float *mat, int32_t hint) {
    (void)dev; (void)mat; (void)hint;
    return disp == 0 ? HWC2_ERROR_NONE : HWC2_ERROR_BAD_DISPLAY;
}

static int32_t hwc2_set_cursor_position(hwc2_device_t *dev, hwc2_display_t disp, hwc2_layer_t layer, int32_t x, int32_t y) {
    (void)dev; (void)disp; (void)layer; (void)x; (void)y;
    return HWC2_ERROR_NONE;
}

static int32_t hwc2_set_layer_blend_mode(hwc2_device_t *dev, hwc2_display_t d, hwc2_layer_t l, int32_t m) {
    (void)dev; (void)d; (void)l; (void)m; return HWC2_ERROR_NONE;
}
static int32_t hwc2_set_layer_buffer(hwc2_device_t *dev, hwc2_display_t d, hwc2_layer_t l, buffer_handle_t b, int32_t f) {
    (void)dev; (void)d; (void)l; (void)b;
    if (f >= 0) close(f);
    return HWC2_ERROR_NONE;
}
static int32_t hwc2_set_layer_color(hwc2_device_t *dev, hwc2_display_t d, hwc2_layer_t l, hwc_color_t c) {
    (void)dev; (void)d; (void)l; (void)c; return HWC2_ERROR_NONE;
}
static int32_t hwc2_set_layer_composition_type(hwc2_device_t *dev, hwc2_display_t d, hwc2_layer_t l, int32_t type) {
    struct bf61_hwc_dev *ctx = to_ctx(dev);
    if (d != 0) return HWC2_ERROR_BAD_DISPLAY;
    pthread_mutex_lock(&ctx->lock);
    for (int i = 0; i < MAX_LAYERS; i++) {
        if (ctx->layers[i].in_use && ctx->layers[i].id == l) {
            ctx->layers[i].comp_type = type;
            pthread_mutex_unlock(&ctx->lock);
            return HWC2_ERROR_NONE;
        }
    }
    pthread_mutex_unlock(&ctx->lock);
    return HWC2_ERROR_BAD_LAYER;
}
static int32_t hwc2_set_layer_dataspace(hwc2_device_t *dev, hwc2_display_t d, hwc2_layer_t l, int32_t ds) {
    (void)dev; (void)d; (void)l; (void)ds; return HWC2_ERROR_NONE;
}
static int32_t hwc2_set_layer_display_frame(hwc2_device_t *dev, hwc2_display_t d, hwc2_layer_t l, hwc_rect_t r) {
    (void)dev; (void)d; (void)l; (void)r; return HWC2_ERROR_NONE;
}
static int32_t hwc2_set_layer_plane_alpha(hwc2_device_t *dev, hwc2_display_t d, hwc2_layer_t l, float a) {
    (void)dev; (void)d; (void)l; (void)a; return HWC2_ERROR_NONE;
}
static int32_t hwc2_set_layer_sideband_stream(hwc2_device_t *dev, hwc2_display_t d, hwc2_layer_t l, const native_handle_t *s) {
    (void)dev; (void)d; (void)l; (void)s; return HWC2_ERROR_UNSUPPORTED;
}
static int32_t hwc2_set_layer_source_crop(hwc2_device_t *dev, hwc2_display_t d, hwc2_layer_t l, hwc_frect_t r) {
    (void)dev; (void)d; (void)l; (void)r; return HWC2_ERROR_NONE;
}
static int32_t hwc2_set_layer_surface_damage(hwc2_device_t *dev, hwc2_display_t d, hwc2_layer_t l, hwc_region_t r) {
    (void)dev; (void)d; (void)l; (void)r; return HWC2_ERROR_NONE;
}
static int32_t hwc2_set_layer_transform(hwc2_device_t *dev, hwc2_display_t d, hwc2_layer_t l, int32_t t) {
    (void)dev; (void)d; (void)l; (void)t; return HWC2_ERROR_NONE;
}
static int32_t hwc2_set_layer_visible_region(hwc2_device_t *dev, hwc2_display_t d, hwc2_layer_t l, hwc_region_t r) {
    (void)dev; (void)d; (void)l; (void)r; return HWC2_ERROR_NONE;
}
static int32_t hwc2_set_layer_z_order(hwc2_device_t *dev, hwc2_display_t d, hwc2_layer_t l, uint32_t z) {
    (void)dev; (void)d; (void)l; (void)z; return HWC2_ERROR_NONE;
}
static int32_t hwc2_set_output_buffer(hwc2_device_t *dev, hwc2_display_t d, buffer_handle_t b, int32_t f) {
    (void)dev; (void)d; (void)b;
    if (f >= 0) close(f);
    return HWC2_ERROR_UNSUPPORTED;
}

static int32_t hwc2_set_power_mode(hwc2_device_t *dev, hwc2_display_t disp, int32_t mode) {
    struct bf61_hwc_dev *ctx = to_ctx(dev);
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;

    bool new_on = (mode != HWC2_POWER_MODE_OFF);
    ALOGI("setPowerMode(mode=%d) -> power_on=%d", mode, new_on ? 1 : 0);

    pthread_mutex_lock(&ctx->lock);
    pthread_mutex_lock(&ctx->vsync_lock);
    ctx->power_on = new_on;
    pthread_cond_signal(&ctx->vsync_cond);
    pthread_mutex_unlock(&ctx->vsync_lock);

    if (!new_on) {
        struct drm_mode_crtc crtc;
        memset(&crtc, 0, sizeof(crtc));
        crtc.crtc_id = ctx->crtc_id;
        crtc.fb_id = 0;
        crtc.count_connectors = 0;
        crtc.mode_valid = 0;
        ioctl(ctx->drm_fd, DRM_IOCTL_MODE_SETCRTC, &crtc);
        ctx->need_modeset = true;
    } else {
        ctx->need_modeset = true;
        if (ctx->cur_fb != 0) {
            struct drm_mode_crtc crtc;
            memset(&crtc, 0, sizeof(crtc));
            crtc.crtc_id = ctx->crtc_id;
            crtc.fb_id = ctx->cur_fb;
            crtc.set_connectors_ptr = (uint64_t)(uintptr_t)&ctx->connector_id;
            crtc.count_connectors = 1;
            crtc.mode_valid = 1;
            crtc.mode = ctx->mode;
            if (ioctl(ctx->drm_fd, DRM_IOCTL_MODE_SETCRTC, &crtc) == 0)
                ctx->need_modeset = false;
        }
    }
    pthread_mutex_unlock(&ctx->lock);
    return HWC2_ERROR_NONE;
}

static int32_t hwc2_set_vsync_enabled(hwc2_device_t *dev, hwc2_display_t disp, int32_t enabled) {
    struct bf61_hwc_dev *ctx = to_ctx(dev);
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    if (enabled != HWC2_VSYNC_ENABLE && enabled != HWC2_VSYNC_DISABLE)
        return HWC2_ERROR_BAD_PARAMETER;

    pthread_mutex_lock(&ctx->vsync_lock);
    ctx->vsync_enabled = (enabled == HWC2_VSYNC_ENABLE);
    pthread_cond_signal(&ctx->vsync_cond);
    pthread_mutex_unlock(&ctx->vsync_lock);
    return HWC2_ERROR_NONE;
}

static int32_t hwc2_validate_display(hwc2_device_t *dev, hwc2_display_t disp,
                                     uint32_t *outNumTypes, uint32_t *outNumRequests) {
    struct bf61_hwc_dev *ctx = to_ctx(dev);
    if (disp != 0) return HWC2_ERROR_BAD_DISPLAY;
    uint32_t changed = 0;
    pthread_mutex_lock(&ctx->lock);
    for (int i = 0; i < MAX_LAYERS; i++) {
        if (ctx->layers[i].in_use) {
            if (ctx->layers[i].comp_type != HWC2_COMPOSITION_CLIENT) {
                ctx->layers[i].changed = true;
                changed++;
            } else {
                ctx->layers[i].changed = false;
            }
        }
    }
    pthread_mutex_unlock(&ctx->lock);
    if (outNumTypes) *outNumTypes = changed;
    if (outNumRequests) *outNumRequests = 0;
    return changed ? HWC2_ERROR_HAS_CHANGES : HWC2_ERROR_NONE;
}

static hwc2_function_pointer_t hwc2_get_function(hwc2_device_t *dev, int32_t descriptor) {
    (void)dev;
    switch (descriptor) {
    case HWC2_FUNCTION_ACCEPT_DISPLAY_CHANGES:      return (hwc2_function_pointer_t)hwc2_accept_display_changes;
    case HWC2_FUNCTION_CREATE_LAYER:                return (hwc2_function_pointer_t)hwc2_create_layer;
    case HWC2_FUNCTION_CREATE_VIRTUAL_DISPLAY:      return (hwc2_function_pointer_t)hwc2_create_virtual_display;
    case HWC2_FUNCTION_DESTROY_LAYER:               return (hwc2_function_pointer_t)hwc2_destroy_layer;
    case HWC2_FUNCTION_DESTROY_VIRTUAL_DISPLAY:     return (hwc2_function_pointer_t)hwc2_destroy_virtual_display;
    case HWC2_FUNCTION_DUMP:                        return (hwc2_function_pointer_t)hwc2_dump;
    case HWC2_FUNCTION_GET_ACTIVE_CONFIG:           return (hwc2_function_pointer_t)hwc2_get_active_config;
    case HWC2_FUNCTION_GET_CHANGED_COMPOSITION_TYPES: return (hwc2_function_pointer_t)hwc2_get_changed_composition_types;
    case HWC2_FUNCTION_GET_CLIENT_TARGET_SUPPORT:   return (hwc2_function_pointer_t)hwc2_get_client_target_support;
    case HWC2_FUNCTION_GET_COLOR_MODES:             return (hwc2_function_pointer_t)hwc2_get_color_modes;
    case HWC2_FUNCTION_GET_DISPLAY_ATTRIBUTE:       return (hwc2_function_pointer_t)hwc2_get_display_attribute;
    case HWC2_FUNCTION_GET_DISPLAY_CONFIGS:         return (hwc2_function_pointer_t)hwc2_get_display_configs;
    case HWC2_FUNCTION_GET_DISPLAY_NAME:            return (hwc2_function_pointer_t)hwc2_get_display_name;
    case HWC2_FUNCTION_GET_DISPLAY_REQUESTS:        return (hwc2_function_pointer_t)hwc2_get_display_requests;
    case HWC2_FUNCTION_GET_DISPLAY_TYPE:            return (hwc2_function_pointer_t)hwc2_get_display_type;
    case HWC2_FUNCTION_GET_DOZE_SUPPORT:            return (hwc2_function_pointer_t)hwc2_get_doze_support;
    case HWC2_FUNCTION_GET_HDR_CAPABILITIES:        return (hwc2_function_pointer_t)hwc2_get_hdr_capabilities;
    case HWC2_FUNCTION_GET_MAX_VIRTUAL_DISPLAY_COUNT: return (hwc2_function_pointer_t)hwc2_get_max_virtual_display_count;
    case HWC2_FUNCTION_GET_RELEASE_FENCES:          return (hwc2_function_pointer_t)hwc2_get_release_fences;
    case HWC2_FUNCTION_PRESENT_DISPLAY:             return (hwc2_function_pointer_t)hwc2_present_display;
    case HWC2_FUNCTION_REGISTER_CALLBACK:           return (hwc2_function_pointer_t)hwc2_register_callback;
    case HWC2_FUNCTION_SET_ACTIVE_CONFIG:           return (hwc2_function_pointer_t)hwc2_set_active_config;
    case HWC2_FUNCTION_SET_CLIENT_TARGET:           return (hwc2_function_pointer_t)hwc2_set_client_target;
    case HWC2_FUNCTION_SET_COLOR_MODE:              return (hwc2_function_pointer_t)hwc2_set_color_mode;
    case HWC2_FUNCTION_SET_COLOR_TRANSFORM:         return (hwc2_function_pointer_t)hwc2_set_color_transform;
    case HWC2_FUNCTION_SET_CURSOR_POSITION:         return (hwc2_function_pointer_t)hwc2_set_cursor_position;
    case HWC2_FUNCTION_SET_LAYER_BLEND_MODE:        return (hwc2_function_pointer_t)hwc2_set_layer_blend_mode;
    case HWC2_FUNCTION_SET_LAYER_BUFFER:            return (hwc2_function_pointer_t)hwc2_set_layer_buffer;
    case HWC2_FUNCTION_SET_LAYER_COLOR:             return (hwc2_function_pointer_t)hwc2_set_layer_color;
    case HWC2_FUNCTION_SET_LAYER_COMPOSITION_TYPE:  return (hwc2_function_pointer_t)hwc2_set_layer_composition_type;
    case HWC2_FUNCTION_SET_LAYER_DATASPACE:         return (hwc2_function_pointer_t)hwc2_set_layer_dataspace;
    case HWC2_FUNCTION_SET_LAYER_DISPLAY_FRAME:     return (hwc2_function_pointer_t)hwc2_set_layer_display_frame;
    case HWC2_FUNCTION_SET_LAYER_PLANE_ALPHA:       return (hwc2_function_pointer_t)hwc2_set_layer_plane_alpha;
    case HWC2_FUNCTION_SET_LAYER_SIDEBAND_STREAM:   return (hwc2_function_pointer_t)hwc2_set_layer_sideband_stream;
    case HWC2_FUNCTION_SET_LAYER_SOURCE_CROP:       return (hwc2_function_pointer_t)hwc2_set_layer_source_crop;
    case HWC2_FUNCTION_SET_LAYER_SURFACE_DAMAGE:    return (hwc2_function_pointer_t)hwc2_set_layer_surface_damage;
    case HWC2_FUNCTION_SET_LAYER_TRANSFORM:         return (hwc2_function_pointer_t)hwc2_set_layer_transform;
    case HWC2_FUNCTION_SET_LAYER_VISIBLE_REGION:    return (hwc2_function_pointer_t)hwc2_set_layer_visible_region;
    case HWC2_FUNCTION_SET_LAYER_Z_ORDER:           return (hwc2_function_pointer_t)hwc2_set_layer_z_order;
    case HWC2_FUNCTION_SET_OUTPUT_BUFFER:           return (hwc2_function_pointer_t)hwc2_set_output_buffer;
    case HWC2_FUNCTION_SET_POWER_MODE:              return (hwc2_function_pointer_t)hwc2_set_power_mode;
    case HWC2_FUNCTION_SET_VSYNC_ENABLED:           return (hwc2_function_pointer_t)hwc2_set_vsync_enabled;
    case HWC2_FUNCTION_VALIDATE_DISPLAY:            return (hwc2_function_pointer_t)hwc2_validate_display;
    default:                                        return NULL;
    }
}

static int hwc2_close(struct hw_device_t *device) {
    struct bf61_hwc_dev *ctx = (struct bf61_hwc_dev *)device;
    if (!ctx) return 0;
    pthread_mutex_lock(&ctx->vsync_lock);
    ctx->vsync_running = false;
    pthread_cond_signal(&ctx->vsync_cond);
    pthread_mutex_unlock(&ctx->vsync_lock);
    pthread_join(ctx->vsync_thread, NULL);
    if (ctx->client_acquire_fence >= 0) close(ctx->client_acquire_fence);
    if (ctx->cur_fb || ctx->cur_gem) free_drm_fb(ctx->drm_fd, ctx->cur_fb, ctx->cur_gem);
    if (ctx->drm_fd >= 0) close(ctx->drm_fd);
    pthread_mutex_destroy(&ctx->lock);
    pthread_mutex_destroy(&ctx->vsync_lock);
    pthread_cond_destroy(&ctx->vsync_cond);
    free(ctx);
    return 0;
}

static int hwc2_open(const struct hw_module_t *module, const char *name, struct hw_device_t **device) {
    if (!name || strcmp(name, "composer") != 0) return -EINVAL;

    struct bf61_hwc_dev *ctx = calloc(1, sizeof(*ctx));
    if (!ctx) return -ENOMEM;

    ctx->drm_fd = -1;
    ctx->client_acquire_fence = -1;
    ctx->power_on = true;
    ctx->need_modeset = true;
    pthread_mutex_init(&ctx->lock, NULL);
    pthread_mutex_init(&ctx->vsync_lock, NULL);
    pthread_cond_init(&ctx->vsync_cond, NULL);

    if (drm_open_mediatek(ctx) != 0 || drm_init_display(ctx) != 0) {
        if (ctx->drm_fd >= 0) close(ctx->drm_fd);
        free(ctx);
        return -ENODEV;
    }

    ctx->base.common.tag = HARDWARE_DEVICE_TAG;
    ctx->base.common.version = HWC_DEVICE_API_VERSION_2_0;
    ctx->base.common.module = (struct hw_module_t *)module;
    ctx->base.common.close = hwc2_close;
    ctx->base.getCapabilities = hwc2_get_capabilities;
    ctx->base.getFunction = hwc2_get_function;

    ctx->vsync_running = true;
    pthread_create(&ctx->vsync_thread, NULL, vsync_thread_fn, ctx);

    *device = &ctx->base.common;
    ALOGI("BF61 Linux 6.6 DRM HWC2 opened cleanly!");
    return 0;
}

static struct hw_module_methods_t hwc_module_methods = {
    .open = hwc2_open,
};

struct hw_module_t HMI __attribute__((visibility("default"))) = {
    .tag = HARDWARE_MODULE_TAG,
    .module_api_version = HWC_MODULE_API_VERSION_0_1,
    .hal_api_version = HARDWARE_HAL_API_VERSION,
    .id = "hwcomposer",
    .name = "BF61 Linux 6.6 mediatek-drm HWC2",
    .author = "BF61 Linux 6.6 Port",
    .methods = &hwc_module_methods,
};
