/*
 * BF61 Standard AOSP Bluetooth Audio HAL (audio.bluetooth.default.so)
 * Bridges AudioFlinger (<module name="bluetooth">) directly to Android's
 * standard AOSP HIDL 2.1 Bluetooth Audio Session singleton:
 *   /vendor/lib[64]/libbluetooth_audio_session.so
 * (populated by android.hardware.bluetooth.audio@2.1-impl.so when Android 14-17
 *  com.android.bt APEX connects A2DP / Hearing Aid headsets).
 *
 * Pure Bionic C (libc + liblog + libdl only) - builds for BOTH 32-bit armv7a & 64-bit aarch64!
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

extern int __android_log_print(int prio, const char *tag, const char *fmt, ...);
#define LOG_TAG "audio.bluetooth.bf61"
#define ALOGI(...) __android_log_print(4, LOG_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(5, LOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(6, LOG_TAG, __VA_ARGS__)

/* ---- Android hardware/hardware.h & hardware/audio.h v2.0 ABI ---- */
#define HARDWARE_MODULE_TAG              0x48574d54
#define HARDWARE_DEVICE_TAG              0x48574454
#define HARDWARE_HAL_API_VERSION         0x0000
#define AUDIO_MODULE_API_VERSION_0_1     0x0001
#define AUDIO_DEVICE_API_VERSION_2_0     0x0200

#define AUDIO_FORMAT_PCM_16_BIT          0x1u
#define AUDIO_FORMAT_PCM_32_BIT          0x3u
#define AUDIO_FORMAT_PCM_24_BIT_PACKED   0x6u
#define AUDIO_CHANNEL_OUT_MONO           0x1u
#define AUDIO_CHANNEL_OUT_STEREO         0x3u
#define AUDIO_CHANNEL_IN_MONO            0x10u

#define AUDIO_DEVICE_OUT_BLUETOOTH_A2DP            0x80u
#define AUDIO_DEVICE_OUT_BLUETOOTH_A2DP_HEADPHONES 0x100u
#define AUDIO_DEVICE_OUT_BLUETOOTH_A2DP_SPEAKER    0x200u
#define AUDIO_DEVICE_OUT_HEARING_AID               0x8000000u
#define AUDIO_DEVICE_OUT_ALL_A2DP (AUDIO_DEVICE_OUT_BLUETOOTH_A2DP | \
                                   AUDIO_DEVICE_OUT_BLUETOOTH_A2DP_HEADPHONES | \
                                   AUDIO_DEVICE_OUT_BLUETOOTH_A2DP_SPEAKER)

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
    uintptr_t reserved[32 - 7];
};

struct hw_device_t {
    uint32_t tag;
    uint32_t version;
    struct hw_module_t *module;
    uintptr_t reserved[12];
    int (*close)(struct hw_device_t *device);
};

typedef uint32_t audio_devices_t;
typedef uint32_t audio_channel_mask_t;
typedef uint32_t audio_format_t;
typedef uint32_t audio_output_flags_t;
typedef uint32_t audio_input_flags_t;
typedef int32_t  audio_io_handle_t;
typedef int32_t  audio_mode_t;
typedef int32_t  audio_source_t;
typedef void    *effect_handle_t;

struct audio_offload_info {
    uint16_t version;
    uint16_t size;
    uint32_t sample_rate;
    audio_channel_mask_t channel_mask;
    audio_format_t format;
    int32_t stream_type;
    uint32_t bit_rate;
    int64_t duration_us;
    bool has_video;
    bool is_streaming;
    uint32_t bit_width;
    uint32_t offload_buffer_size;
    int32_t usage;
    int32_t encapsulation_mode;
    int32_t content_id;
    int32_t sync_id;
};

struct audio_config {
    uint32_t sample_rate;
    audio_channel_mask_t channel_mask;
    audio_format_t format;
    struct audio_offload_info offload_info;
    size_t frame_count;
};

struct audio_stream {
    uint32_t (*get_sample_rate)(const struct audio_stream *stream);
    int (*set_sample_rate)(struct audio_stream *stream, uint32_t rate);
    size_t (*get_buffer_size)(const struct audio_stream *stream);
    audio_channel_mask_t (*get_channels)(const struct audio_stream *stream);
    audio_format_t (*get_format)(const struct audio_stream *stream);
    int (*set_format)(struct audio_stream *stream, audio_format_t format);
    int (*standby)(struct audio_stream *stream);
    int (*dump)(const struct audio_stream *stream, int fd);
    audio_devices_t (*get_device)(const struct audio_stream *stream);
    int (*set_device)(struct audio_stream *stream, audio_devices_t device);
    int (*set_parameters)(struct audio_stream *stream, const char *kv_pairs);
    char *(*get_parameters)(const struct audio_stream *stream, const char *keys);
    int (*add_audio_effect)(const struct audio_stream *stream, effect_handle_t effect);
    int (*remove_audio_effect)(const struct audio_stream *stream, effect_handle_t effect);
};

struct audio_stream_out {
    struct audio_stream common;
    uint32_t (*get_latency)(const struct audio_stream_out *stream);
    int (*set_volume)(struct audio_stream_out *stream, float left, float right);
    ssize_t (*write)(struct audio_stream_out *stream, const void *buffer, size_t bytes);
    int (*get_render_position)(const struct audio_stream_out *stream, uint32_t *dsp_frames);
    int (*get_next_write_timestamp)(const struct audio_stream_out *stream, int64_t *timestamp);
    int (*set_callback)(struct audio_stream_out *stream, void *callback, void *cookie);
    int (*pause)(struct audio_stream_out *stream);
    int (*resume)(struct audio_stream_out *stream);
    int (*drain)(struct audio_stream_out *stream, int type);
    int (*flush)(struct audio_stream_out *stream);
    int (*get_presentation_position)(const struct audio_stream_out *stream, uint64_t *frames, struct timespec *timestamp);
    int (*start)(struct audio_stream_out *stream);
    int (*stop)(struct audio_stream_out *stream);
    void *create_mmap_buffer;
    void *get_mmap_position;
    void (*update_source_metadata)(struct audio_stream_out *stream, const void *source_metadata);
    void *update_source_metadata_v7;
    void *get_dual_mono_mode;
    void *set_dual_mono_mode;
    void *get_audio_description_mix_level;
    void *set_audio_description_mix_level;
    void *get_playback_rate_parameters;
    void *set_playback_rate_parameters;
};

struct audio_stream_in {
    struct audio_stream common;
    int (*set_gain)(struct audio_stream_in *stream, float gain);
    ssize_t (*read)(struct audio_stream_in *stream, void *buffer, size_t bytes);
    uint32_t (*get_input_frames_lost)(struct audio_stream_in *stream);
    int (*get_capture_position)(const struct audio_stream_in *stream, int64_t *frames, int64_t *time);
    int (*start)(struct audio_stream_in *stream);
    int (*stop)(struct audio_stream_in *stream);
    void *create_mmap_buffer;
    void *get_mmap_position;
    void *get_active_microphones;
    void *set_microphone_direction;
    void *set_microphone_field_dimension;
    void *update_sink_metadata;
    void *update_sink_metadata_v7;
};

struct audio_hw_device {
    struct hw_device_t common;
    uint32_t (*get_supported_devices)(const struct audio_hw_device *dev);
    int (*init_check)(const struct audio_hw_device *dev);
    int (*set_voice_volume)(struct audio_hw_device *dev, float volume);
    int (*set_master_volume)(struct audio_hw_device *dev, float volume);
    int (*get_master_volume)(struct audio_hw_device *dev, float *volume);
    int (*set_mode)(struct audio_hw_device *dev, audio_mode_t mode);
    int (*set_mic_mute)(struct audio_hw_device *dev, bool state);
    int (*get_mic_mute)(const struct audio_hw_device *dev, bool *state);
    int (*set_parameters)(struct audio_hw_device *dev, const char *kv_pairs);
    char *(*get_parameters)(const struct audio_hw_device *dev, const char *keys);
    size_t (*get_input_buffer_size)(const struct audio_hw_device *dev, const struct audio_config *config);
    int (*open_output_stream)(struct audio_hw_device *dev,
                              audio_io_handle_t handle,
                              audio_devices_t devices,
                              audio_output_flags_t flags,
                              struct audio_config *config,
                              struct audio_stream_out **stream_out,
                              const char *address);
    void (*close_output_stream)(struct audio_hw_device *dev, struct audio_stream_out *stream_out);
    int (*open_input_stream)(struct audio_hw_device *dev,
                             audio_io_handle_t handle,
                             audio_devices_t devices,
                             struct audio_config *config,
                             struct audio_stream_in **stream_in,
                             audio_input_flags_t flags,
                             const char *address,
                             audio_source_t source);
    void (*close_input_stream)(struct audio_hw_device *dev, struct audio_stream_in *stream_in);
    int (*get_microphones)(const struct audio_hw_device *dev, void *microphones, size_t *count);
    int (*dump)(const struct audio_hw_device *dev, int fd);
    int (*set_master_mute)(struct audio_hw_device *dev, bool mute);
    int (*get_master_mute)(struct audio_hw_device *dev, bool *mute);
    void *create_audio_patch;
    void *release_audio_patch;
    void *get_audio_port;
    void *set_audio_port_config;
    void *get_audio_port_v7;
    void *setup_parameters_callback;
};

/* ---- AOSP HIDL 2.1 libbluetooth_audio_session.so ABI ---- */
#define BT_SESSION_UNKNOWN                    0u
#define BT_SESSION_A2DP_SW_ENCODING           1u
#define BT_SESSION_A2DP_HW_OFFLOAD            2u
#define BT_SESSION_HEARING_AID_SW_ENCODING    3u

/* android.hardware.bluetooth.audio@2.0::Status exact enum values */
#define BT_STATUS_SUCCESS                     0u
#define BT_STATUS_UNSUPPORTED_CODEC_CONFIG    1u
#define BT_STATUS_FAILURE                     2u
#define BT_STATUS_RECONFIGURATION             3u
#define BT_STATUS_UNKNOWN                     4u

struct cpp_shared_ptr {
    void *ptr;
    void *cntrl;
};

struct bt_pcm_params_2_1 {
    uint32_t sample_rate;
    uint8_t  channel_mode;
    uint8_t  bits_per_sample;
    uint16_t pad;
    uint32_t data_interval_us;
};

struct bt_audio_config_2_1 {
    uint8_t discriminator; /* 0 = pcmConfig, 1 = codecConfig, 2 = leAudioCodecConfig */
    uint8_t pad[3];
    union {
        struct bt_pcm_params_2_1 pcm;
        uint8_t raw[124];
    } u;
};

/* libc++ std::function layout (sizeof == 24 on 32-bit, 48 on 64-bit) */
struct libcxx_func {
    uintptr_t buf[4];
    void     *f;
    uintptr_t pad;
};

struct bt_port_status_callbacks {
    struct libcxx_func control_result_cb;
    struct libcxx_func session_changed_cb;
};

/* Dynamic symbols from libbluetooth_audio_session.so */
struct bt_session_api {
    bool loaded;
    void *dl_sess;
    void *dl_hidl21;
    void *fn_get_session_inst_2_1; /* sret(shared_ptr<Session_2_1>), arg(const uint8_t*) */
    void *fn_get_audio_session;    /* sret(shared_ptr<Session>), this(Session_2_1*) */
    void *fn_get_audio_config_2_1; /* sret(AudioConfiguration), this(Session_2_1*) */
    void (*fn_audio_cfg_dtor)(void *cfg);
    bool (*fn_is_session_ready)(void *sess);
    bool (*fn_start_stream)(void *sess);
    bool (*fn_suspend_stream)(void *sess);
    void (*fn_stop_stream)(void *sess);
    size_t (*fn_out_write_pcm)(void *sess, const void *buf, size_t bytes);
    bool (*fn_get_presentation_pos)(void *sess, uint64_t *delay_ns, uint64_t *bytes_read, struct timespec *ts);
    void (*fn_update_tracks_meta)(void *sess, const void *meta);
    uint16_t (*fn_register_cback)(void *sess, const struct bt_port_status_callbacks *cb);
    void (*fn_unregister_cback)(void *sess, uint16_t cookie);
};

static struct bt_session_api g_api;
static pthread_mutex_t g_api_lock = PTHREAD_MUTEX_INITIALIZER;

/* Cached immortal shared_ptrs per SessionType (0..7) so we never race refcounts */
static struct cpp_shared_ptr g_sess21_cache[8];
static struct cpp_shared_ptr g_sess_cache[8];

static inline void call_sret1(void *fn, void *sret, const void *arg0) {
#if defined(__aarch64__)
    register void *x8_reg asm("x8") = sret;
    register const void *x0_reg asm("x0") = arg0;
    void (*f)(void) = (void (*)(void))fn;
    asm volatile("blr %2"
                 : "+r"(x0_reg), "+r"(x8_reg)
                 : "r"(f)
                 : "x1", "x2", "x3", "x4", "x5", "x6", "x7",
                   "x9", "x10", "x11", "x12", "x13", "x14", "x15",
                   "x16", "x17", "x30", "memory", "cc");
#else
    typedef void (*fn_t)(void *sret, const void *arg0);
    ((fn_t)fn)(sret, arg0);
#endif
}

static bool bt_api_init(void) {
    pthread_mutex_lock(&g_api_lock);
    if (g_api.loaded) {
        pthread_mutex_unlock(&g_api_lock);
        return true;
    }

    /* Prefer RTLD_NOLOAD so we attach to the exact singleton already loaded by @2.1-impl.so */
    void *h = dlopen("libbluetooth_audio_session.so", RTLD_NOW | RTLD_NOLOAD);
    if (!h) h = dlopen("libbluetooth_audio_session.so", RTLD_NOW | RTLD_GLOBAL);
    if (!h) {
        ALOGE("dlopen libbluetooth_audio_session.so failed: %s", dlerror());
        pthread_mutex_unlock(&g_api_lock);
        return false;
    }
    void *h21 = dlopen("android.hardware.bluetooth.audio@2.1.so", RTLD_NOW | RTLD_NOLOAD);
    if (!h21) h21 = dlopen("android.hardware.bluetooth.audio@2.1.so", RTLD_NOW | RTLD_GLOBAL);

    g_api.dl_sess = h;
    g_api.dl_hidl21 = h21;
    g_api.fn_get_session_inst_2_1 = dlsym(h, "_ZN7android9bluetooth5audio33BluetoothAudioSessionInstance_2_118GetSessionInstanceERKNS_8hardware9bluetooth5audio4V2_111SessionTypeE");
    g_api.fn_get_audio_session    = dlsym(h, "_ZN7android9bluetooth5audio25BluetoothAudioSession_2_115GetAudioSessionEv");
    g_api.fn_get_audio_config_2_1 = dlsym(h, "_ZN7android9bluetooth5audio25BluetoothAudioSession_2_114GetAudioConfigEv");
    g_api.fn_is_session_ready     = dlsym(h, "_ZN7android9bluetooth5audio21BluetoothAudioSession14IsSessionReadyEv");
    g_api.fn_start_stream         = dlsym(h, "_ZN7android9bluetooth5audio21BluetoothAudioSession11StartStreamEv");
    g_api.fn_suspend_stream       = dlsym(h, "_ZN7android9bluetooth5audio21BluetoothAudioSession13SuspendStreamEv");
    g_api.fn_stop_stream          = dlsym(h, "_ZN7android9bluetooth5audio21BluetoothAudioSession10StopStreamEv");
    g_api.fn_update_tracks_meta   = dlsym(h, "_ZN7android9bluetooth5audio21BluetoothAudioSession20UpdateTracksMetadataEPK15source_metadata");
    g_api.fn_register_cback       = dlsym(h, "_ZN7android9bluetooth5audio21BluetoothAudioSession19RegisterStatusCbackERKNS1_19PortStatusCallbacksE");
    g_api.fn_unregister_cback     = dlsym(h, "_ZN7android9bluetooth5audio21BluetoothAudioSession21UnregisterStatusCbackEt");
#if defined(__aarch64__)
    g_api.fn_out_write_pcm        = dlsym(h, "_ZN7android9bluetooth5audio21BluetoothAudioSession15OutWritePcmDataEPKvm");
    g_api.fn_get_presentation_pos = dlsym(h, "_ZN7android9bluetooth5audio21BluetoothAudioSession23GetPresentationPositionEPmS3_P8timespec");
#else
    g_api.fn_out_write_pcm        = dlsym(h, "_ZN7android9bluetooth5audio21BluetoothAudioSession15OutWritePcmDataEPKvj");
    g_api.fn_get_presentation_pos = dlsym(h, "_ZN7android9bluetooth5audio21BluetoothAudioSession23GetPresentationPositionEPyS3_P8timespec");
#endif
    if (h21) {
        g_api.fn_audio_cfg_dtor = dlsym(h21, "_ZN7android8hardware9bluetooth5audio4V2_118AudioConfigurationD1Ev");
    }

    if (!g_api.fn_get_session_inst_2_1 || !g_api.fn_get_audio_session ||
        !g_api.fn_get_audio_config_2_1 || !g_api.fn_is_session_ready ||
        !g_api.fn_start_stream || !g_api.fn_suspend_stream ||
        !g_api.fn_stop_stream || !g_api.fn_out_write_pcm ||
        !g_api.fn_register_cback || !g_api.fn_unregister_cback) {
        ALOGE("Missing required symbols in libbluetooth_audio_session.so!");
        pthread_mutex_unlock(&g_api_lock);
        return false;
    }

    g_api.loaded = true;
    ALOGI("Attached to AOSP libbluetooth_audio_session.so (HIDL 2.1) cleanly!");
    pthread_mutex_unlock(&g_api_lock);
    return true;
}

static bool bt_get_sessions(uint8_t stype, void **out_s21, void **out_s) {
    if (stype >= 8 || !bt_api_init()) return false;
    pthread_mutex_lock(&g_api_lock);
    if (!g_sess21_cache[stype].ptr) {
        uint8_t st = stype;
        call_sret1(g_api.fn_get_session_inst_2_1, &g_sess21_cache[stype], &st);
        if (g_sess21_cache[stype].ptr) {
            call_sret1(g_api.fn_get_audio_session, &g_sess_cache[stype], g_sess21_cache[stype].ptr);
        }
    }
    *out_s21 = g_sess21_cache[stype].ptr;
    *out_s   = g_sess_cache[stype].ptr;
    pthread_mutex_unlock(&g_api_lock);
    return (*out_s21 != NULL && *out_s != NULL);
}

/* ---- Stream state machine & libc++ PortStatusCallbacks bridge ---- */
enum bt_stream_state {
    BT_STATE_DISABLED = 0,
    BT_STATE_STANDBY = 1,
    BT_STATE_STARTING = 2,
    BT_STATE_STARTED = 3,
    BT_STATE_SUSPENDING = 4,
};

struct bt_stream_out {
    struct audio_stream_out base;
    pthread_mutex_t lock;
    audio_devices_t device;
    uint8_t session_type;
    void *sess21;
    void *sess;
    uint16_t cookie;
    enum bt_stream_state state;
    uint32_t sample_rate;
    audio_channel_mask_t channel_mask;
    audio_format_t format;
    uint32_t frame_size;
    uint32_t data_interval_us;
    size_t buffer_bytes;
    uint64_t frames_rendered;
    uint64_t frames_presented;
    bool a2dp_suspended;
};

static pthread_mutex_t g_cb_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_cb_cond = PTHREAD_COND_INITIALIZER;
static struct bt_stream_out *g_active_out = NULL;

/* Immortal libc++ std::function::__base vtable objects */
struct fn_obj {
    const void *const *vtable;
};

static void fn_noop(void *self) { (void)self; }
static void *fn_clone(void *self) { return self; }
static void fn_clone_into(void *self, void *dst) { memcpy(dst, self, sizeof(struct fn_obj)); }

static void cb_control_result(void *self, const uint16_t *cookie_p, const bool *start_resp_p, const uint8_t *status_p) {
    (void)self;
    uint16_t cookie = cookie_p ? *cookie_p : 0;
    bool start_resp = start_resp_p ? *start_resp_p : false;
    uint8_t status  = status_p ? *status_p : 0;

    pthread_mutex_lock(&g_cb_lock);
    struct bt_stream_out *out = g_active_out;
    if (out && out->cookie == cookie) {
        ALOGI("control_result_cb: cookie=0x%x start_resp=%d status=%u state=%d",
              cookie, (int)start_resp, (unsigned)status, (int)out->state);
        if (out->state == BT_STATE_STARTING && start_resp) {
            if (status == BT_STATUS_SUCCESS) {
                out->state = BT_STATE_STARTED;
            } else {
                out->state = BT_STATE_STANDBY;
            }
        } else if (out->state == BT_STATE_SUSPENDING && !start_resp) {
            out->state = BT_STATE_STANDBY;
        }
        pthread_cond_broadcast(&g_cb_cond);
    }
    pthread_mutex_unlock(&g_cb_lock);
}

static void cb_session_changed(void *self, const uint16_t *cookie_p) {
    (void)self;
    uint16_t cookie = cookie_p ? *cookie_p : 0;
    pthread_mutex_lock(&g_cb_lock);
    struct bt_stream_out *out = g_active_out;
    if (out && out->cookie == cookie) {
        ALOGI("session_changed_cb: cookie=0x%x (marking STANDBY)", cookie);
        out->state = BT_STATE_STANDBY;
        pthread_cond_broadcast(&g_cb_cond);
    }
    pthread_mutex_unlock(&g_cb_lock);
}

static const void *const g_ctrl_vtbl[7] = {
    (const void *)fn_noop,            /* [0] ~__base() */
    (const void *)fn_noop,            /* [1] ~__base() deleting */
    (const void *)fn_clone,           /* [2] __clone() */
    (const void *)fn_clone_into,      /* [3] __clone(__base*) */
    (const void *)fn_noop,            /* [4] destroy() */
    (const void *)fn_noop,            /* [5] destroy_deallocate() */
    (const void *)cb_control_result,  /* [6] operator() */
};

static const void *const g_sess_vtbl[7] = {
    (const void *)fn_noop,
    (const void *)fn_noop,
    (const void *)fn_clone,
    (const void *)fn_clone_into,
    (const void *)fn_noop,
    (const void *)fn_noop,
    (const void *)cb_session_changed,
};

static struct fn_obj g_ctrl_fn_obj = { g_ctrl_vtbl };
static struct fn_obj g_sess_fn_obj = { g_sess_vtbl };

static uint32_t map_bt_sample_rate(uint32_t sr) {
    switch (sr) {
        case 0x001u: return 44100u;
        case 0x002u: return 48000u;
        case 0x004u: return 88200u;
        case 0x008u: return 96000u;
        case 0x010u: return 176400u;
        case 0x020u: return 192000u;
        case 0x040u: return 16000u;
        case 0x080u: return 24000u;
        case 0x100u: return 8000u;
        case 0x200u: return 32000u;
        default:     return 44100u;
    }
}

static audio_channel_mask_t map_bt_channel_mask(uint8_t cm) {
    return (cm == 0x01u) ? AUDIO_CHANNEL_OUT_MONO : AUDIO_CHANNEL_OUT_STEREO;
}

static audio_format_t map_bt_format(uint8_t bps, uint32_t *bytes_per_sample) {
    if (bps == 0x02u) { *bytes_per_sample = 3u; return AUDIO_FORMAT_PCM_24_BIT_PACKED; }
    if (bps == 0x04u) { *bytes_per_sample = 4u; return AUDIO_FORMAT_PCM_32_BIT; }
    *bytes_per_sample = 2u;
    return AUDIO_FORMAT_PCM_16_BIT;
}

static inline uint64_t bt_bytes_to_frames(uint64_t bytes, uint32_t fs) {
    if (fs == 4u) return bytes >> 2;
    if (fs == 2u) return bytes >> 1;
    if (fs == 8u) return bytes >> 3;
    if (fs == 3u) return (bytes * 0x55555556ULL) >> 32;
    if (fs == 6u) return ((bytes >> 1) * 0x55555556ULL) >> 32;
    return bytes >> 2;
}

static inline uint32_t bt_us_per_1024_frames(uint32_t sr) {
    switch (sr) {
        case 44100u:  return 23220u;
        case 48000u:  return 21333u;
        case 88200u:  return 11610u;
        case 96000u:  return 10667u;
        case 176400u: return 5805u;
        case 192000u: return 5333u;
        case 32000u:  return 32000u;
        case 24000u:  return 42667u;
        case 16000u:  return 64000u;
        case 8000u:   return 128000u;
        default:      return 23220u;
    }
}

static bool bt_load_pcm_config(struct bt_stream_out *out) {
    struct bt_audio_config_2_1 cfg;
    memset(&cfg, 0, sizeof(cfg));
    call_sret1(g_api.fn_get_audio_config_2_1, &cfg, out->sess21);

    bool ok = false;
    if (cfg.discriminator == 0 && cfg.u.pcm.sample_rate != 0 &&
        cfg.u.pcm.channel_mode != 0 && cfg.u.pcm.bits_per_sample != 0) {
        uint32_t bps = 2;
        out->sample_rate = map_bt_sample_rate(cfg.u.pcm.sample_rate);
        out->channel_mask = map_bt_channel_mask(cfg.u.pcm.channel_mode);
        out->format = map_bt_format(cfg.u.pcm.bits_per_sample, &bps);
        uint32_t ch = (out->channel_mask == AUDIO_CHANNEL_OUT_MONO) ? 1u : 2u;
        out->frame_size = ch * bps;
        out->data_interval_us = cfg.u.pcm.data_interval_us ? cfg.u.pcm.data_interval_us : 10000u;
        /* Match AOSP BluetoothAudioPortOut buffer sizing (~20ms rounded to multiple of 16 frames) */
        uint32_t frames = (out->sample_rate * 21u) >> 10;
        frames = (frames + 15u) & ~15u;
        out->buffer_bytes = (size_t)frames * out->frame_size;
        ok = true;
        ALOGI("Loaded BT PCM config: rate=%u ch=%u fmt=0x%x frame_sz=%u buf=%zu interval=%uus",
              out->sample_rate, ch, out->format, out->frame_size, out->buffer_bytes, out->data_interval_us);
    } else {
        ALOGW("Invalid BT AudioConfiguration: disc=%u sr=0x%x cm=0x%x bps=0x%x",
              cfg.discriminator, cfg.u.pcm.sample_rate, cfg.u.pcm.channel_mode, cfg.u.pcm.bits_per_sample);
    }

    if (g_api.fn_audio_cfg_dtor) {
        g_api.fn_audio_cfg_dtor(&cfg);
    }
    return ok;
}

static bool bt_wait_state_locked(struct bt_stream_out *out, enum bt_stream_state from_state, int timeout_ms) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec  += timeout_ms / 1000;
    ts.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec += 1;
        ts.tv_nsec -= 1000000000L;
    }
    while (out->state == from_state) {
        int rc = pthread_cond_timedwait(&g_cb_cond, &g_cb_lock, &ts);
        if (rc == ETIMEDOUT) break;
    }
    return out->state != from_state;
}

static bool bt_start_stream(struct bt_stream_out *out) {
    pthread_mutex_lock(&g_cb_lock);
    if (out->state == BT_STATE_STARTED) {
        pthread_mutex_unlock(&g_cb_lock);
        return true;
    }
    if (out->state == BT_STATE_DISABLED || out->a2dp_suspended) {
        pthread_mutex_unlock(&g_cb_lock);
        return false;
    }
    out->state = BT_STATE_STARTING;
    pthread_mutex_unlock(&g_cb_lock);

    if (!g_api.fn_start_stream(out->sess)) {
        ALOGW("BluetoothAudioSession::StartStream() returned false");
        pthread_mutex_lock(&g_cb_lock);
        out->state = BT_STATE_STANDBY;
        pthread_mutex_unlock(&g_cb_lock);
        return false;
    }

    pthread_mutex_lock(&g_cb_lock);
    if (out->state == BT_STATE_STARTING) {
        bt_wait_state_locked(out, BT_STATE_STARTING, 500);
    }
    bool started = (out->state == BT_STATE_STARTED);
    if (!started && out->state == BT_STATE_STARTING) {
        ALOGW("StartStream timed out waiting for control_result_cb");
        out->state = BT_STATE_STANDBY;
    }
    pthread_mutex_unlock(&g_cb_lock);
    return started;
}

static void bt_suspend_stream(struct bt_stream_out *out) {
    pthread_mutex_lock(&g_cb_lock);
    if (out->state != BT_STATE_STARTED) {
        pthread_mutex_unlock(&g_cb_lock);
        return;
    }
    out->state = BT_STATE_SUSPENDING;
    pthread_mutex_unlock(&g_cb_lock);

    if (!g_api.fn_suspend_stream(out->sess)) {
        pthread_mutex_lock(&g_cb_lock);
        out->state = BT_STATE_STANDBY;
        pthread_mutex_unlock(&g_cb_lock);
        return;
    }

    pthread_mutex_lock(&g_cb_lock);
    if (out->state == BT_STATE_SUSPENDING) {
        bt_wait_state_locked(out, BT_STATE_SUSPENDING, 400);
    }
    if (out->state == BT_STATE_SUSPENDING) {
        out->state = BT_STATE_STANDBY;
    }
    pthread_mutex_unlock(&g_cb_lock);
}

/* ---- audio_stream_out methods ---- */
static uint32_t out_get_sample_rate(const struct audio_stream *s) {
    return ((const struct bt_stream_out *)s)->sample_rate;
}
static int out_set_sample_rate(struct audio_stream *s, uint32_t r) {
    return (r == ((const struct bt_stream_out *)s)->sample_rate) ? 0 : -ENOSYS;
}
static size_t out_get_buffer_size(const struct audio_stream *s) {
    return ((const struct bt_stream_out *)s)->buffer_bytes;
}
static audio_channel_mask_t out_get_channels(const struct audio_stream *s) {
    return ((const struct bt_stream_out *)s)->channel_mask;
}
static audio_format_t out_get_format(const struct audio_stream *s) {
    return ((const struct bt_stream_out *)s)->format;
}
static int out_set_format(struct audio_stream *s, audio_format_t f) {
    return (f == ((const struct bt_stream_out *)s)->format) ? 0 : -ENOSYS;
}

static int out_standby(struct audio_stream *s) {
    struct bt_stream_out *out = (struct bt_stream_out *)s;
    pthread_mutex_lock(&out->lock);
    bt_suspend_stream(out);
    pthread_mutex_unlock(&out->lock);
    return 0;
}

static int out_dump(const struct audio_stream *s, int fd) { (void)s; (void)fd; return 0; }
static audio_devices_t out_get_device(const struct audio_stream *s) {
    return ((const struct bt_stream_out *)s)->device;
}
static int out_set_device(struct audio_stream *s, audio_devices_t d) {
    ((struct bt_stream_out *)s)->device = d;
    return 0;
}

static int out_set_parameters(struct audio_stream *s, const char *kv) {
    struct bt_stream_out *out = (struct bt_stream_out *)s;
    if (!kv) return 0;
    pthread_mutex_lock(&out->lock);
    if (strstr(kv, "A2dpSuspended=true")) {
        out->a2dp_suspended = true;
        bt_suspend_stream(out);
    } else if (strstr(kv, "A2dpSuspended=false")) {
        out->a2dp_suspended = false;
    }
    if (strstr(kv, "closing=true") || strstr(kv, "exiting=1")) {
        if (out->sess && out->state == BT_STATE_STARTED) {
            g_api.fn_stop_stream(out->sess);
            pthread_mutex_lock(&g_cb_lock);
            out->state = BT_STATE_STANDBY;
            pthread_mutex_unlock(&g_cb_lock);
        }
    }
    pthread_mutex_unlock(&out->lock);
    return 0;
}

static char *out_get_parameters(const struct audio_stream *s, const char *keys) {
    const struct bt_stream_out *out = (const struct bt_stream_out *)s;
    if (!keys) return strdup("");

    char buf[256];
    size_t pos = 0;
    buf[0] = '\0';

    if (strstr(keys, "sup_sampling_rates")) {
        int n = snprintf(buf + pos, sizeof(buf) - pos, "%ssup_sampling_rates=%u",
                         pos ? ";" : "", out->sample_rate ? out->sample_rate : 44100u);
        if (n > 0 && (size_t)n < sizeof(buf) - pos) pos += (size_t)n;
    }
    if (strstr(keys, "sup_channels")) {
        const char *ch_str = (out->channel_mask == AUDIO_CHANNEL_OUT_MONO)
                             ? "AUDIO_CHANNEL_OUT_MONO" : "AUDIO_CHANNEL_OUT_STEREO";
        int n = snprintf(buf + pos, sizeof(buf) - pos, "%ssup_channels=%s",
                         pos ? ";" : "", ch_str);
        if (n > 0 && (size_t)n < sizeof(buf) - pos) pos += (size_t)n;
    }
    if (strstr(keys, "sup_formats")) {
        const char *fmt_str = "AUDIO_FORMAT_PCM_16_BIT";
        if (out->format == AUDIO_FORMAT_PCM_24_BIT_PACKED) fmt_str = "AUDIO_FORMAT_PCM_24_BIT_PACKED";
        else if (out->format == AUDIO_FORMAT_PCM_32_BIT)   fmt_str = "AUDIO_FORMAT_PCM_32_BIT";
        int n = snprintf(buf + pos, sizeof(buf) - pos, "%ssup_formats=%s",
                         pos ? ";" : "", fmt_str);
        if (n > 0 && (size_t)n < sizeof(buf) - pos) pos += (size_t)n;
    }

    ALOGI("out_get_parameters('%s') -> '%s'", keys, buf);
    return strdup(buf);
}
static int out_add_effect(const struct audio_stream *s, effect_handle_t e) { (void)s; (void)e; return 0; }
static int out_remove_effect(const struct audio_stream *s, effect_handle_t e) { (void)s; (void)e; return 0; }

static uint32_t out_get_latency(const struct audio_stream_out *s) {
    (void)s;
    return 200u; /* Standard A2DP latency estimate in ms */
}

static int out_set_volume(struct audio_stream_out *s, float l, float r) {
    (void)s; (void)l; (void)r;
    return -ENOSYS;
}

static ssize_t out_write(struct audio_stream_out *s, const void *buffer, size_t bytes) {
    struct bt_stream_out *out = (struct bt_stream_out *)s;
    if (!buffer || bytes == 0) return 0;

    pthread_mutex_lock(&out->lock);
    uint64_t frames = bt_bytes_to_frames((uint64_t)bytes, out->frame_size);
    uint32_t pace_us = (uint32_t)((frames * (uint64_t)bt_us_per_1024_frames(out->sample_rate)) >> 10);

    if (out->a2dp_suspended || !g_api.fn_is_session_ready(out->sess)) {
        pthread_mutex_unlock(&out->lock);
        usleep(pace_us);
        return (ssize_t)bytes;
    }

    if (out->state != BT_STATE_STARTED) {
        if (!bt_start_stream(out)) {
            pthread_mutex_unlock(&out->lock);
            usleep(pace_us);
            return (ssize_t)bytes;
        }
    }

    const uint8_t *ptr = (const uint8_t *)buffer;
    size_t rem = bytes;
    int zero_retries = 0;
    while (rem > 0 && out->state == BT_STATE_STARTED && !out->a2dp_suspended) {
        size_t wrote = g_api.fn_out_write_pcm(out->sess, ptr, rem);
        if (wrote > 0) {
            ptr += wrote;
            rem -= wrote;
            zero_retries = 0;
        } else {
            if (!g_api.fn_is_session_ready(out->sess) || ++zero_retries > 25) {
                break;
            }
            usleep(2000u);
        }
    }

    out->frames_rendered += frames;
    pthread_mutex_unlock(&out->lock);
    return (ssize_t)bytes;
}

static int out_get_render_position(const struct audio_stream_out *s, uint32_t *dsp_frames) {
    const struct bt_stream_out *out = (const struct bt_stream_out *)s;
    if (dsp_frames) *dsp_frames = (uint32_t)out->frames_rendered;
    return 0;
}

static int out_get_presentation_position(const struct audio_stream_out *s, uint64_t *frames, struct timespec *ts) {
    struct bt_stream_out *out = (struct bt_stream_out *)s;
    pthread_mutex_lock(&out->lock);
    uint64_t delay_ns = 0, total_bytes = 0;
    struct timespec data_pos;
    memset(&data_pos, 0, sizeof(data_pos));
    bool ok = false;
    if (out->sess && g_api.fn_get_presentation_pos &&
        g_api.fn_get_presentation_pos(out->sess, &delay_ns, &total_bytes, &data_pos)) {
        uint64_t f = bt_bytes_to_frames(total_bytes, out->frame_size);
        if (f > out->frames_presented) out->frames_presented = f;
        if (frames) *frames = out->frames_presented;
        if (ts) *ts = data_pos;
        ok = true;
    } else {
        if (frames) *frames = out->frames_rendered;
        if (ts) clock_gettime(CLOCK_MONOTONIC, ts);
    }
    pthread_mutex_unlock(&out->lock);
    return ok ? 0 : -EWOULDBLOCK;
}

static void out_update_source_metadata(struct audio_stream_out *s, const void *meta) {
    struct bt_stream_out *out = (struct bt_stream_out *)s;
    if (out->sess && meta && g_api.fn_update_tracks_meta) {
        g_api.fn_update_tracks_meta(out->sess, meta);
    }
}

/* ---- audio_hw_device methods ---- */
struct bt_audio_dev {
    struct audio_hw_device base;
    pthread_mutex_t lock;
    bool a2dp_suspended;
};

static int adev_init_check(const struct audio_hw_device *dev) { (void)dev; return 0; }
static int adev_set_voice_volume(struct audio_hw_device *dev, float v) { (void)dev; (void)v; return -ENOSYS; }
static int adev_set_master_volume(struct audio_hw_device *dev, float v) { (void)dev; (void)v; return -ENOSYS; }
static int adev_get_master_volume(struct audio_hw_device *dev, float *v) { (void)dev; (void)v; return -ENOSYS; }
static int adev_set_mode(struct audio_hw_device *dev, audio_mode_t m) { (void)dev; (void)m; return 0; }
static int adev_set_mic_mute(struct audio_hw_device *dev, bool state) { (void)dev; (void)state; return -ENOSYS; }
static int adev_get_mic_mute(const struct audio_hw_device *dev, bool *state) { (void)dev; (void)state; return -ENOSYS; }
static int adev_set_master_mute(struct audio_hw_device *dev, bool m) { (void)dev; (void)m; return -ENOSYS; }
static int adev_get_master_mute(struct audio_hw_device *dev, bool *m) { (void)dev; (void)m; return -ENOSYS; }

static int adev_set_parameters(struct audio_hw_device *dev, const char *kv) {
    struct bt_audio_dev *adev = (struct bt_audio_dev *)dev;
    if (!kv) return 0;
    ALOGI("adev_set_parameters: %s", kv);
    if (strstr(kv, "A2dpSuspended=true")) {
        adev->a2dp_suspended = true;
        pthread_mutex_lock(&g_cb_lock);
        struct bt_stream_out *out = g_active_out;
        pthread_mutex_unlock(&g_cb_lock);
        if (out) {
            pthread_mutex_lock(&out->lock);
            out->a2dp_suspended = true;
            bt_suspend_stream(out);
            pthread_mutex_unlock(&out->lock);
        }
    } else if (strstr(kv, "A2dpSuspended=false")) {
        adev->a2dp_suspended = false;
        pthread_mutex_lock(&g_cb_lock);
        struct bt_stream_out *out = g_active_out;
        pthread_mutex_unlock(&g_cb_lock);
        if (out) {
            pthread_mutex_lock(&out->lock);
            out->a2dp_suspended = false;
            pthread_mutex_unlock(&out->lock);
        }
    }
    return 0;
}

static char *adev_get_parameters(const struct audio_hw_device *dev, const char *k) {
    (void)dev; (void)k;
    return strdup("");
}

static size_t adev_get_input_buffer_size(const struct audio_hw_device *dev, const struct audio_config *cfg) {
    (void)dev; (void)cfg;
    return 320;
}

static int adev_open_output_stream(struct audio_hw_device *dev,
                                   audio_io_handle_t handle,
                                   audio_devices_t devices,
                                   audio_output_flags_t flags,
                                   struct audio_config *config,
                                   struct audio_stream_out **stream_out,
                                   const char *address) {
    struct bt_audio_dev *adev = (struct bt_audio_dev *)dev;
    (void)handle; (void)flags; (void)address;
    if (!stream_out) return -EINVAL;

    uint8_t stype = BT_SESSION_UNKNOWN;
    if (devices & AUDIO_DEVICE_OUT_ALL_A2DP) {
        stype = BT_SESSION_A2DP_SW_ENCODING;
    } else if (devices & AUDIO_DEVICE_OUT_HEARING_AID) {
        stype = BT_SESSION_HEARING_AID_SW_ENCODING;
    } else {
        ALOGW("adev_open_output_stream: unsupported device 0x%x", devices);
        return -EINVAL;
    }

    void *sess21 = NULL, *sess = NULL;
    if (!bt_get_sessions(stype, &sess21, &sess)) {
        ALOGE("bt_get_sessions(%u) failed", stype);
        return -ENODEV;
    }

    if (!g_api.fn_is_session_ready(sess)) {
        ALOGW("adev_open_output_stream: session_type=%u is not ready yet", stype);
        return -ENODEV;
    }

    struct bt_stream_out *out = calloc(1, sizeof(*out));
    if (!out) return -ENOMEM;

    pthread_mutex_init(&out->lock, NULL);
    out->device = devices;
    out->session_type = stype;
    out->sess21 = sess21;
    out->sess = sess;
    out->state = BT_STATE_STANDBY;
    out->a2dp_suspended = adev->a2dp_suspended;

    if (!bt_load_pcm_config(out)) {
        pthread_mutex_destroy(&out->lock);
        free(out);
        return -EINVAL;
    }

    /* Register status callbacks so StartStream/SuspendStream get instant acks! */
    struct bt_port_status_callbacks cbs;
    memset(&cbs, 0, sizeof(cbs));
    cbs.control_result_cb.f = &g_ctrl_fn_obj;
    cbs.session_changed_cb.f = &g_sess_fn_obj;

    pthread_mutex_lock(&g_cb_lock);
    out->cookie = g_api.fn_register_cback(out->sess, &cbs);
    g_active_out = out;
    pthread_mutex_unlock(&g_cb_lock);

    out->base.common.get_sample_rate = out_get_sample_rate;
    out->base.common.set_sample_rate = out_set_sample_rate;
    out->base.common.get_buffer_size = out_get_buffer_size;
    out->base.common.get_channels = out_get_channels;
    out->base.common.get_format = out_get_format;
    out->base.common.set_format = out_set_format;
    out->base.common.standby = out_standby;
    out->base.common.dump = out_dump;
    out->base.common.get_device = out_get_device;
    out->base.common.set_device = out_set_device;
    out->base.common.set_parameters = out_set_parameters;
    out->base.common.get_parameters = out_get_parameters;
    out->base.common.add_audio_effect = out_add_effect;
    out->base.common.remove_audio_effect = out_remove_effect;
    out->base.get_latency = out_get_latency;
    out->base.set_volume = out_set_volume;
    out->base.write = out_write;
    out->base.get_render_position = out_get_render_position;
    out->base.get_presentation_position = out_get_presentation_position;
    out->base.update_source_metadata = out_update_source_metadata;

    if (config) {
        config->sample_rate = out->sample_rate;
        config->channel_mask = out->channel_mask;
        config->format = out->format;
        config->frame_count = (size_t)bt_bytes_to_frames((uint64_t)out->buffer_bytes, out->frame_size);
    }

    *stream_out = &out->base;
    ALOGI("Opened BT output stream OK! dev=0x%x stype=%u cookie=0x%x rate=%u ch=0x%x fmt=0x%x buf=%zu",
          devices, stype, out->cookie, out->sample_rate, out->channel_mask, out->format, out->buffer_bytes);
    return 0;
}

static void adev_close_output_stream(struct audio_hw_device *dev, struct audio_stream_out *stream) {
    (void)dev;
    if (!stream) return;
    struct bt_stream_out *out = (struct bt_stream_out *)stream;
    pthread_mutex_lock(&out->lock);
    if (out->sess) {
        g_api.fn_stop_stream(out->sess);
        if (out->cookie) {
            g_api.fn_unregister_cback(out->sess, out->cookie);
        }
    }
    pthread_mutex_lock(&g_cb_lock);
    if (g_active_out == out) g_active_out = NULL;
    out->state = BT_STATE_DISABLED;
    pthread_mutex_unlock(&g_cb_lock);
    pthread_mutex_unlock(&out->lock);
    pthread_mutex_destroy(&out->lock);
    free(out);
    ALOGI("Closed BT output stream cleanly");
}

static int adev_open_input_stream(struct audio_hw_device *dev,
                                  audio_io_handle_t handle,
                                  audio_devices_t devices,
                                  struct audio_config *config,
                                  struct audio_stream_in **stream_in,
                                  audio_input_flags_t flags,
                                  const char *address,
                                  audio_source_t source) {
    (void)dev; (void)handle; (void)devices; (void)config;
    (void)stream_in; (void)flags; (void)address; (void)source;
    return -ENOSYS;
}

static void adev_close_input_stream(struct audio_hw_device *dev, struct audio_stream_in *stream) {
    (void)dev; (void)stream;
}

static int adev_dump(const struct audio_hw_device *dev, int fd) { (void)dev; (void)fd; return 0; }

static int adev_close(struct hw_device_t *device) {
    struct bt_audio_dev *adev = (struct bt_audio_dev *)device;
    if (!adev) return 0;
    pthread_mutex_destroy(&adev->lock);
    free(adev);
    return 0;
}

static int adev_open(const struct hw_module_t *module, const char *name, struct hw_device_t **device) {
    if (!name || strcmp(name, "audio_hw_if") != 0) return -EINVAL;
    struct bt_audio_dev *adev = calloc(1, sizeof(*adev));
    if (!adev) return -ENOMEM;

    pthread_mutex_init(&adev->lock, NULL);
    adev->base.common.tag = HARDWARE_DEVICE_TAG;
    adev->base.common.version = AUDIO_DEVICE_API_VERSION_2_0;
    adev->base.common.module = (struct hw_module_t *)module;
    adev->base.common.close = adev_close;

    adev->base.init_check = adev_init_check;
    adev->base.set_voice_volume = adev_set_voice_volume;
    adev->base.set_master_volume = adev_set_master_volume;
    adev->base.get_master_volume = adev_get_master_volume;
    adev->base.set_mode = adev_set_mode;
    adev->base.set_mic_mute = adev_set_mic_mute;
    adev->base.get_mic_mute = adev_get_mic_mute;
    adev->base.set_parameters = adev_set_parameters;
    adev->base.get_parameters = adev_get_parameters;
    adev->base.get_input_buffer_size = adev_get_input_buffer_size;
    adev->base.open_output_stream = adev_open_output_stream;
    adev->base.close_output_stream = adev_close_output_stream;
    adev->base.open_input_stream = adev_open_input_stream;
    adev->base.close_input_stream = adev_close_input_stream;
    adev->base.dump = adev_dump;
    adev->base.set_master_mute = adev_set_master_mute;
    adev->base.get_master_mute = adev_get_master_mute;

    *device = &adev->base.common;
    ALOGI("BF61 AOSP HIDL 2.1 Bluetooth Audio HAL opened (audio.bluetooth.default.so)!");
    return 0;
}

static struct hw_module_methods_t bt_audio_module_methods = {
    .open = adev_open,
};

struct hw_module_t HMI __attribute__((visibility("default"))) = {
    .tag = HARDWARE_MODULE_TAG,
    .module_api_version = AUDIO_MODULE_API_VERSION_0_1,
    .hal_api_version = HARDWARE_HAL_API_VERSION,
    .id = "audio",
    .name = "BF61 AOSP Bluetooth Audio HAL",
    .author = "BF61 Linux 6.6 Port",
    .methods = &bt_audio_module_methods,
};
