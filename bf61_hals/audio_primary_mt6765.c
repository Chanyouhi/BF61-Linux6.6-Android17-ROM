/*
 * BF61 Linux 6.6 Mainline ALSA Primary Audio HAL (audio.primary.mt6765.so)
 * Targets Linux 6.6 mt6765-mt6357 ASoC card 0:
 *   - DL1 (/dev/snd/pcmC0D0p): PRIMARY|FAST stream + Scheme-A low-level speaker haptics
 *   - DL2 (/dev/snd/pcmC0D1p): DEEP_BUFFER stream (video, music, WAV playback)
 *   - Hardware silicon mixing inside MT6765 AFE (AFE_CONN3/AFE_CONN4 -> ADDA -> MT6357 DAC)
 * Pure Bionic C (libc + liblog only) - builds for BOTH 32-bit armv7a and 64-bit aarch64!
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include <sound/asound.h>

extern int __android_log_print(int prio, const char *tag, const char *fmt, ...);
#define LOG_TAG "audio.primary.bf61"
#define ALOGI(...) __android_log_print(4, LOG_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(5, LOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(6, LOG_TAG, __VA_ARGS__)

/* ---- Android hardware/hardware.h & hardware/audio.h v2.0 ABI ---- */
#define HARDWARE_MODULE_TAG             0x48574d54
#define HARDWARE_DEVICE_TAG             0x48574454
#define HARDWARE_HAL_API_VERSION        0x0000
#define AUDIO_MODULE_API_VERSION_0_1    0x0001
#define AUDIO_DEVICE_API_VERSION_2_0    0x0200

#define AUDIO_FORMAT_PCM_16_BIT         0x1u
#define AUDIO_CHANNEL_OUT_STEREO        0x3u
#define AUDIO_CHANNEL_IN_MONO           0x10u
#define AUDIO_DEVICE_OUT_SPEAKER        0x2u
#define AUDIO_DEVICE_OUT_WIRED_HEADSET  0x4u
#define AUDIO_DEVICE_OUT_WIRED_HEADPHONE 0x8u

#define AUDIO_OUTPUT_FLAG_PRIMARY       0x2u
#define AUDIO_OUTPUT_FLAG_FAST          0x4u
#define AUDIO_OUTPUT_FLAG_DEEP_BUFFER   0x8u
#define AUDIO_OUTPUT_FLAG_INCALL_MUSIC  0x10000u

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
    void *update_source_metadata;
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

/* ---- ALSA helpers (verified on BF61 Linux 6.6 mt6765-mt6357) ---- */
static void alsa_mask_set(struct snd_mask *m, unsigned int bit) {
    m->bits[bit / 32] |= (1u << (bit % 32));
}

static void alsa_param_init(struct snd_pcm_hw_params *p) {
    memset(p, 0, sizeof(*p));
    for (int i = SNDRV_PCM_HW_PARAM_FIRST_MASK; i <= SNDRV_PCM_HW_PARAM_LAST_MASK; i++) {
        struct snd_mask *m = &p->masks[i - SNDRV_PCM_HW_PARAM_FIRST_MASK];
        memset(m->bits, 0xff, sizeof(m->bits));
    }
    for (int i = SNDRV_PCM_HW_PARAM_FIRST_INTERVAL; i <= SNDRV_PCM_HW_PARAM_LAST_INTERVAL; i++) {
        struct snd_interval *iv = &p->intervals[i - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];
        iv->min = 0;
        iv->max = ~0u;
    }
    p->rmask = ~0u;
    p->cmask = 0;
    p->info = ~0u;
}

static void alsa_set_mask(struct snd_pcm_hw_params *p, int var, unsigned int val) {
    struct snd_mask *m = &p->masks[var - SNDRV_PCM_HW_PARAM_FIRST_MASK];
    memset(m->bits, 0, sizeof(m->bits));
    alsa_mask_set(m, val);
}

static void alsa_set_int(struct snd_pcm_hw_params *p, int var, unsigned int val) {
    struct snd_interval *iv = &p->intervals[var - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];
    iv->min = val;
    iv->max = val;
    iv->integer = 1;
}

static int mixer_set_ctl(int ctl_fd, const char *name, long val) {
    struct snd_ctl_elem_info info;
    memset(&info, 0, sizeof(info));
    info.id.iface = SNDRV_CTL_ELEM_IFACE_MIXER;
    strncpy((char *)info.id.name, name, sizeof(info.id.name) - 1);
    if (ioctl(ctl_fd, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0)
        return -errno;

    struct snd_ctl_elem_value ev;
    memset(&ev, 0, sizeof(ev));
    ev.id = info.id;
    unsigned int cnt = info.count ? info.count : 1;
    if (cnt > 8) cnt = 8;
    for (unsigned int i = 0; i < cnt; i++) {
        if (info.type == SNDRV_CTL_ELEM_TYPE_ENUMERATED)
            ev.value.enumerated.item[i] = (unsigned int)val;
        else
            ev.value.integer.value[i] = val;
    }
    if (ioctl(ctl_fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &ev) < 0)
        return -errno;
    return 0;
}

/* Global refcounted mixer control shared cleanly by DL1, DL2, and haptics */
static pthread_mutex_t g_mixer_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_mixer_refs = 0;
static audio_devices_t g_mixer_dev = AUDIO_DEVICE_OUT_SPEAKER;

static void bf61_mixer_apply_locked(audio_devices_t dev, bool enable) {
    int fd = open("/dev/snd/controlC0", O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        ALOGE("open /dev/snd/controlC0 failed: %d", errno);
        return;
    }
    if (enable) {
        bool hp_only = (dev & (AUDIO_DEVICE_OUT_WIRED_HEADSET | AUDIO_DEVICE_OUT_WIRED_HEADPHONE)) != 0;
        /* Enable BOTH DL1 and DL2 hardware silicon inputs to ADDA_DL_CH1/CH2 mixer! */
        int r1 = mixer_set_ctl(fd, "ADDA_DL_CH1 DL1_CH1", 1);
        int r2 = mixer_set_ctl(fd, "ADDA_DL_CH2 DL1_CH2", 1);
        int r3 = mixer_set_ctl(fd, "ADDA_DL_CH1 DL2_CH1", 1);
        int r4 = mixer_set_ctl(fd, "ADDA_DL_CH2 DL2_CH2", 1);
        int r5 = mixer_set_ctl(fd, "DAC Mux", 0);
        /* Stock 4.19 equivalent speaker loudness (-2 dB analog + 6 dB BesLoudness DRC = +4 dB hardware)
         * MT6357 Lineout Volume: 0=-10dB .. 18=+8dB -> 14 = +4 dB (reg = 18 - 14 = 4)
         */
        int r6 = mixer_set_ctl(fd, "Lineout Volume", 14);
        int r7 = mixer_set_ctl(fd, "Headphone Volume", 12);
        int r8 = mixer_set_ctl(fd, "Line Out Source", 2);
        int r9 = mixer_set_ctl(fd, "Headphone Left Source", 2);
        int r10 = mixer_set_ctl(fd, "Headphone Right Source", 2);
        int r11 = mixer_set_ctl(fd, "Ext Speaker Switch", hp_only ? 0 : 1);
        int r12 = mixer_set_ctl(fd, "Headphone Switch", hp_only ? 1 : 0);
        if (r1 | r2 | r3 | r4 | r5 | r6 | r7 | r8 | r9 | r10 | r11 | r12) {
            ALOGW("bf61_mixer_apply rc: dl1=%d,%d dl2=%d,%d dac=%d lo=%d hpv=%d los=%d hps=%d,%d spk=%d hp=%d",
                  r1, r2, r3, r4, r5, r6, r7, r8, r9, r10, r11, r12);
        }
    } else {
        mixer_set_ctl(fd, "Ext Speaker Switch", 0);
        mixer_set_ctl(fd, "Headphone Switch", 0);
    }
    close(fd);
}

static void bf61_mixer_acquire(audio_devices_t dev) {
    pthread_mutex_lock(&g_mixer_lock);
    audio_devices_t target = dev ? dev : g_mixer_dev;
    if (g_mixer_refs == 0 || target != g_mixer_dev) {
        g_mixer_dev = target;
        bf61_mixer_apply_locked(g_mixer_dev, true);
    }
    g_mixer_refs++;
    pthread_mutex_unlock(&g_mixer_lock);
}

static void bf61_mixer_update_device(audio_devices_t dev) {
    if (!dev) return;
    pthread_mutex_lock(&g_mixer_lock);
    if (dev != g_mixer_dev) {
        g_mixer_dev = dev;
        if (g_mixer_refs > 0)
            bf61_mixer_apply_locked(g_mixer_dev, true);
    }
    pthread_mutex_unlock(&g_mixer_lock);
}

static void bf61_mixer_release(void) {
    pthread_mutex_lock(&g_mixer_lock);
    if (g_mixer_refs > 0) {
        g_mixer_refs--;
        if (g_mixer_refs == 0)
            bf61_mixer_apply_locked(g_mixer_dev, false);
    }
    pthread_mutex_unlock(&g_mixer_lock);
}

static int alsa_open_pcm(const char *dev_path, unsigned int period_size, unsigned int periods) {
    int fd = open(dev_path, O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        ALOGE("open %s failed: %d", dev_path, errno);
        return -errno;
    }

    struct snd_pcm_hw_params hw;
    alsa_param_init(&hw);
    alsa_set_mask(&hw, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED);
    alsa_set_mask(&hw, SNDRV_PCM_HW_PARAM_FORMAT, SNDRV_PCM_FORMAT_S16_LE);
    alsa_set_mask(&hw, SNDRV_PCM_HW_PARAM_SUBFORMAT, SNDRV_PCM_SUBFORMAT_STD);
    alsa_set_int(&hw, SNDRV_PCM_HW_PARAM_CHANNELS, 2);
    alsa_set_int(&hw, SNDRV_PCM_HW_PARAM_RATE, 48000);
    alsa_set_int(&hw, SNDRV_PCM_HW_PARAM_PERIOD_SIZE, period_size);
    alsa_set_int(&hw, SNDRV_PCM_HW_PARAM_PERIODS, periods);
    if (ioctl(fd, SNDRV_PCM_IOCTL_HW_PARAMS, &hw) < 0) {
        int e = errno;
        ALOGE("SNDRV_PCM_IOCTL_HW_PARAMS(%s) failed: %d", dev_path, e);
        close(fd);
        return -e;
    }

    struct snd_pcm_sw_params sw;
    memset(&sw, 0, sizeof(sw));
    sw.tstamp_mode = SNDRV_PCM_TSTAMP_NONE;
    sw.period_step = 1;
    sw.avail_min = period_size;
    sw.start_threshold = period_size;
    sw.stop_threshold = period_size * periods;
    sw.silence_threshold = 0;
    sw.silence_size = 0;
    sw.boundary = (period_size * periods) << 12;
    if (ioctl(fd, SNDRV_PCM_IOCTL_SW_PARAMS, &sw) < 0) {
        ALOGW("SNDRV_PCM_IOCTL_SW_PARAMS(%s) warning: %d", dev_path, errno);
    }

    if (ioctl(fd, SNDRV_PCM_IOCTL_PREPARE) < 0) {
        int e = errno;
        ALOGE("SNDRV_PCM_IOCTL_PREPARE(%s) failed: %d", dev_path, e);
        close(fd);
        return -e;
    }

    return fd;
}

#define PCM_RATE              48000
#define PCM_CHANNELS          2
#define PCM_FRAME_BYTES       4
#define DL1_PERIOD_SIZE       1024
#define DL1_PERIOD_COUNT      4
#define DL2_PERIOD_SIZE       2048
#define DL2_PERIOD_COUNT      4

enum bf61_stream_kind {
    STREAM_KIND_DL1 = 0,     /* PRIMARY | FAST -> /dev/snd/pcmC0D0p */
    STREAM_KIND_DL2 = 1,     /* DEEP_BUFFER    -> /dev/snd/pcmC0D1p */
    STREAM_KIND_VIRTUAL = 2, /* INCALL_MUSIC   -> no hardware PCM   */
};

struct bf61_stream_out {
    struct audio_stream_out base;
    pthread_mutex_t lock;
    enum bf61_stream_kind kind;
    unsigned int period_size;
    unsigned int period_count;
    int pcm_fd;          /* Used directly by DL2; DL1 uses g_dl1_fd */
    bool active_ref;     /* True while holding mixer ref (and DL1 ref if DL1) */
    audio_devices_t device;
    uint64_t written_frames;
    uint64_t last_presented;
};

/* ---- BF61 Scheme A: Bit-Exact 0.5x M7_3tier_164_180_195_wide.wav Haptic Engine ----
 * Pre-baked exact PCM tables (16 KB) -> ZERO LUT staircase stepping / ZERO 2-3kHz aliasing!
 * Strictly locks all system pulses to the user's chosen Settings tier (Low/Med/High).
 */
#include "m7_wav_tables.h"

/* DL1 (/dev/snd/pcmC0D0p) lock & state — shared ONLY between primary stream & haptics!
 * DL2 (/dev/snd/pcmC0D1p) is 100% independent (never touches g_dl1_lock or g_dl1_fd!).
 */
static pthread_mutex_t g_dl1_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_dl1_fd = -1;
static int g_dl1_stream_refs = 0;
static struct bf61_stream_out *g_primary_out = NULL;
static volatile int g_dl1_stream_active = 0;
static volatile int g_dl1_waiting = 0;

static pthread_mutex_t g_hap_lock = PTHREAD_MUTEX_INITIALIZER;
static uint32_t g_hap_preroll_frames = 0;
static uint32_t g_hap_total_frames = 0;
static uint32_t g_hap_pos = 0;
static uint32_t g_hap_gap_frames = 0;
static int g_hap_tier = 1;
static int g_locked_tier = 1;     /* Locked by Settings Vibrator slider (20ms=Low, 45ms=Med, 75ms=High) */
static int g_hap_queued_tier = -1;
static uint64_t g_hap_last_start_ns = 0;
static bool g_hap_seen_off = true;
static bool g_hap_thread_started = false;
static pthread_t g_hap_tid;

#define HAP_COLD_PREROLL_FRAMES 2880u /* 60 ms @ 48 kHz: covers MT6357 ramp + PA 3-pulse pop-suppress */
#define HAP_INTER_PULSE_GAP     672u  /* 14 ms @ 48 kHz: clean zero-crossing gap between queued pulses */
#define HAP_CHUNK_FRAMES        1024  /* 21.33 ms == exact 1 full DL1 period (matches ab_dl2_dl1 Step 2!) */
#define HAP_WARM_IDLE_CHUNKS    234   /* ~5.0 s @ 1024 fr/chunk */

static inline uint64_t bf61_mono_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static inline int16_t soft_limit_s16(int32_t x) {
    /* Solo M7 pulses (|x| <= 15394) pass 100% bit-exact untouched!
     * Overlapping UI click + haptic peaks (> 30801) soft-compress cleanly into 30801..32767.
     */
    if (x > 30801) {
        int32_t ex = x - 30801;
        x = 30801 + ((ex * 4096) >> 15); /* 0.125 slope knee -> zero hard clipping */
        if (x > 32767) x = 32767;
    } else if (x < -30801) {
        int32_t ex = -30801 - x;
        x = -30801 - ((ex * 4096) >> 15);
        if (x < -32768) x = -32768;
    }
    return (int16_t)x;
}

static inline void hap_start_tier_locked(int tier, uint64_t now_ns) {
    if (tier < 0) tier = 0;
    if (tier > 2) tier = 2;
    g_hap_tier = tier;
    g_hap_total_frames = g_m7_tiers[tier].frames;
    g_hap_pos = 0;
    g_hap_last_start_ns = now_ns;
    g_hap_seen_off = false;
}

static inline int16_t hap_next_sample_locked(void) {
    if (g_hap_preroll_frames > 0) {
        g_hap_preroll_frames--;
        return 0;
    }
    if (g_hap_pos < g_hap_total_frames) {
        int16_t val = g_m7_tiers[g_hap_tier].pcm[g_hap_pos++];
        /* If pulse just finished smoothly at 0 and a follow-up is queued, insert clean gap */
        if (g_hap_pos >= g_hap_total_frames && g_hap_queued_tier >= 0) {
            g_hap_gap_frames = HAP_INTER_PULSE_GAP;
        }
        return val;
    }
    if (g_hap_gap_frames > 0) {
        g_hap_gap_frames--;
        if (g_hap_gap_frames == 0 && g_hap_queued_tier >= 0) {
            int next_t = g_hap_queued_tier;
            g_hap_queued_tier = -1;
            hap_start_tier_locked(next_t, bf61_mono_ns());
        }
        return 0;
    }
    if (g_hap_queued_tier >= 0) {
        int next_t = g_hap_queued_tier;
        g_hap_queued_tier = -1;
        hap_start_tier_locked(next_t, bf61_mono_ns());
        return 0;
    }
    return 0;
}

static bool hap_arm_pulse(uint32_t ms, bool warm) {
    uint64_t now_ns = bf61_mono_ns();
    pthread_mutex_lock(&g_hap_lock);
    if (ms == 0) {
        /* Never cut a running smooth pulse! Only mark that an OFF gap occurred (for double-tap). */
        g_hap_seen_off = true;
        pthread_mutex_unlock(&g_hap_lock);
        return false;
    }

    /* Strict Settings 3-tier lock:
     * Vibrator::perform() emits exact 20ms (LIGHT), 45ms (MEDIUM), 75ms (STRONG).
     * Those update g_locked_tier; all raw on(ms) pulses (e.g. 60ms volume slider,
     * [10,20,20,10] ramp, app vibrations) strictly obey g_locked_tier without jumping!
     */
    int tier = g_locked_tier;
    if (ms == 20u) {
        tier = 0;
        g_locked_tier = 0;
    } else if (ms == 45u) {
        tier = 1;
        g_locked_tier = 1;
    } else if (ms == 75u) {
        tier = 2;
        g_locked_tier = 2;
    }

    uint64_t dt_ns = (now_ns >= g_hap_last_start_ns) ? (now_ns - g_hap_last_start_ns) : 1000000000ULL;
    bool busy = (g_hap_preroll_frames > 0 || g_hap_pos < g_hap_total_frames || g_hap_gap_frames > 0);

    if (!busy) {
        /* Coalesce trailing sub-steps of Android 17 [10,20,20,10] ramp without OFF gap */
        if (!g_hap_seen_off && dt_ns < 65000000ULL) {
            pthread_mutex_unlock(&g_hap_lock);
            return false;
        }
        if (!warm)
            g_hap_preroll_frames = HAP_COLD_PREROLL_FRAMES;
        hap_start_tier_locked(tier, now_ns);
        pthread_mutex_unlock(&g_hap_lock);
        return true;
    }

    /* Currently busy: NEVER hard-reset phase mid-wave!
     * Coalesce sub-steps arriving within 75ms without OFF; queue clean follow-up for double-tap / rapid typing!
     */
    if (g_hap_seen_off || dt_ns >= 75000000ULL) {
        g_hap_queued_tier = tier;
        g_hap_seen_off = false;
    }
    pthread_mutex_unlock(&g_hap_lock);
    return false;
}

static void hap_set_cold_preroll(void) {
    pthread_mutex_lock(&g_hap_lock);
    if (g_hap_pos < g_hap_total_frames && g_hap_pos == 0 && g_hap_preroll_frames == 0)
        g_hap_preroll_frames = HAP_COLD_PREROLL_FRAMES;
    pthread_mutex_unlock(&g_hap_lock);
}

static bool hap_has_pending(void) {
    pthread_mutex_lock(&g_hap_lock);
    bool pending = (g_hap_preroll_frames > 0 || g_hap_pos < g_hap_total_frames ||
                    g_hap_gap_frames > 0 || g_hap_queued_tier >= 0);
    pthread_mutex_unlock(&g_hap_lock);
    return pending;
}

static int dl1_open_locked(audio_devices_t dev, bool *opened_cold) {
    if (opened_cold) *opened_cold = false;
    if (g_dl1_fd >= 0)
        return 0;

    bf61_mixer_acquire(dev);
    int fd = alsa_open_pcm("/dev/snd/pcmC0D0p", DL1_PERIOD_SIZE, DL1_PERIOD_COUNT);
    if (fd < 0) {
        bf61_mixer_release();
        return fd;
    }
    g_dl1_fd = fd;
    if (opened_cold) *opened_cold = true;
    ALOGI("Opened DL1 /dev/snd/pcmC0D0p (48kHz 16-bit stereo, period=%u, dev=0x%x, PA=Mode3, LO=+4dB)",
          DL1_PERIOD_SIZE, dev);
    return 0;
}

static void dl1_close_locked(void) {
    if (g_dl1_fd >= 0) {
        ioctl(g_dl1_fd, SNDRV_PCM_IOCTL_DROP);
        close(g_dl1_fd);
        g_dl1_fd = -1;
        bf61_mixer_release();
    }
}

static int dl2_open_locked(struct bf61_stream_out *out) {
    if (out->pcm_fd >= 0)
        return 0;

    bf61_mixer_acquire(out->device);
    int fd = alsa_open_pcm("/dev/snd/pcmC0D1p", out->period_size, out->period_count);
    if (fd < 0) {
        bf61_mixer_release();
        return fd;
    }
    out->pcm_fd = fd;
    out->active_ref = true;
    ALOGI("Opened DL2 /dev/snd/pcmC0D1p (48kHz 16-bit stereo, period=%u, dev=0x%x, HW-MIX=ON)",
          out->period_size, out->device);
    return 0;
}

static void dl2_close_locked(struct bf61_stream_out *out) {
    if (out->pcm_fd >= 0) {
        ioctl(out->pcm_fd, SNDRV_PCM_IOCTL_DROP);
        close(out->pcm_fd);
        out->pcm_fd = -1;
        if (out->active_ref) {
            out->active_ref = false;
            bf61_mixer_release();
        }
    }
}

static void *bf61_haptic_thread_fn(void *arg) {
    (void)arg;

    int hfd = -1;
    for (int retry = 0; retry < 30 && hfd < 0; retry++) {
        hfd = open("/dev/bf61_haptic", O_RDONLY | O_CLOEXEC);
        if (hfd < 0) usleep(200000u);
    }
    if (hfd < 0) {
        ALOGW("Could not open /dev/bf61_haptic (errno=%d); speaker haptics disabled", errno);
        return NULL;
    }
    ALOGI("BF61 Scheme-A speaker haptic listener active on /dev/bf61_haptic (v16.9 M7 bit-exact WAV + strict tier-lock)!");

    int16_t chunk[HAP_CHUNK_FRAMES * 2];
    while (1) {
        uint32_t ms = 0;
        ssize_t n = read(hfd, &ms, sizeof(ms));
        if (n != (ssize_t)sizeof(ms)) {
            if (n < 0 && errno == EINTR) continue;
            usleep(50000u);
            continue;
        }

        bool stream_warm = (__atomic_load_n(&g_dl1_stream_active, __ATOMIC_ACQUIRE) != 0);
        if (!hap_arm_pulse(ms, stream_warm))
            continue;

        /* Brief yield so if DL1 primary is already streaming UI clicks, it mixes seamlessly */
        usleep(4000u);

        if (__atomic_load_n(&g_dl1_stream_active, __ATOMIC_ACQUIRE) ||
            __atomic_load_n(&g_dl1_waiting, __ATOMIC_ACQUIRE)) {
            continue;
        }

        pthread_mutex_lock(&g_dl1_lock);
        struct bf61_stream_out *out = g_primary_out;
        if (!out || g_dl1_stream_refs > 0 || __atomic_load_n(&g_dl1_waiting, __ATOMIC_ACQUIRE)) {
            pthread_mutex_unlock(&g_dl1_lock);
            continue;
        }

        bool hp_only = (out->device & (AUDIO_DEVICE_OUT_WIRED_HEADSET | AUDIO_DEVICE_OUT_WIRED_HEADPHONE)) != 0;
        if (hp_only) {
            pthread_mutex_lock(&g_hap_lock);
            g_hap_preroll_frames = 0;
            g_hap_pos = g_hap_total_frames;
            g_hap_gap_frames = 0;
            g_hap_queued_tier = -1;
            pthread_mutex_unlock(&g_hap_lock);
            pthread_mutex_unlock(&g_dl1_lock);
            continue;
        }

        bool opened_cold = false;
        if (dl1_open_locked(AUDIO_DEVICE_OUT_SPEAKER, &opened_cold) == 0) {
            if (opened_cold)
                hap_set_cold_preroll();

            int idle_chunks = HAP_WARM_IDLE_CHUNKS; /* 5.0 s warm-idle keepalive */
            bool yielded_to_primary = false;
            bool write_err = false;
            while (!write_err) {
                if (__atomic_load_n(&g_dl1_waiting, __ATOMIC_ACQUIRE)) {
                    yielded_to_primary = true;
                    break;
                }

                struct pollfd pfd = { .fd = hfd, .events = POLLIN };
                while (poll(&pfd, 1, 0) > 0 && (pfd.revents & POLLIN)) {
                    uint32_t next_ms = 0;
                    if (read(hfd, &next_ms, sizeof(next_ms)) == (ssize_t)sizeof(next_ms)) {
                        hap_arm_pulse(next_ms, true /* DL1 is already open & warm! */);
                        if (next_ms > 0) idle_chunks = HAP_WARM_IDLE_CHUNKS;
                    } else {
                        break;
                    }
                }

                bool active_pulse = false;
                pthread_mutex_lock(&g_hap_lock);
                for (int i = 0; i < HAP_CHUNK_FRAMES; i++) {
                    int16_t s = 0;
                    if (g_hap_preroll_frames > 0 || g_hap_pos < g_hap_total_frames ||
                        g_hap_gap_frames > 0 || g_hap_queued_tier >= 0) {
                        s = hap_next_sample_locked();
                        active_pulse = true;
                    }
                    chunk[i * 2]     = s;
                    chunk[i * 2 + 1] = s;
                }
                pthread_mutex_unlock(&g_hap_lock);

                if (!active_pulse) {
                    if (idle_chunks <= 0) break;
                    idle_chunks--;
                }

                const uint8_t *wptr = (const uint8_t *)chunk;
                size_t wrem = HAP_CHUNK_FRAMES;
                int retries = 0;
                while (wrem > 0) {
                    struct snd_xferi xfer;
                    memset(&xfer, 0, sizeof(xfer));
                    xfer.buf = (void *)wptr;
                    xfer.frames = wrem;
                    int ret = ioctl(g_dl1_fd, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &xfer);
                    if (ret < 0) {
                        if (errno == EINTR) continue;
                        if (errno == EPIPE && retries < 2) {
                            retries++;
                            ioctl(g_dl1_fd, SNDRV_PCM_IOCTL_PREPARE);
                            continue;
                        }
                        write_err = true;
                        break;
                    }
                    size_t done = (size_t)xfer.result;
                    if (done == 0) {
                        write_err = true;
                        break;
                    }
                    wptr += done * PCM_FRAME_BYTES;
                    wrem -= done;
                }
            }
            if (!yielded_to_primary) {
                if (!write_err && !__atomic_load_n(&g_dl1_waiting, __ATOMIC_ACQUIRE))
                    ioctl(g_dl1_fd, SNDRV_PCM_IOCTL_DRAIN);
                if (g_dl1_stream_refs == 0 && !__atomic_load_n(&g_dl1_waiting, __ATOMIC_ACQUIRE))
                    dl1_close_locked();
            }
        }
        pthread_mutex_unlock(&g_dl1_lock);
    }
    return NULL;
}

struct bf61_stream_in {
    struct audio_stream_in base;
    uint32_t sample_rate;
};

struct bf61_audio_dev {
    struct audio_hw_device base;
    pthread_mutex_t lock;
    bool mic_mute;
    bool master_mute;
    float master_vol;
};

static int dl1_stream_acquire_locked(struct bf61_stream_out *out, bool *opened_cold) {
    int ret = dl1_open_locked(out->device, opened_cold);
    if (ret != 0) return ret;
    if (!out->active_ref) {
        out->active_ref = true;
        g_dl1_stream_refs++;
        __atomic_store_n(&g_dl1_stream_active, 1, __ATOMIC_RELEASE);
    }
    return 0;
}

static void dl1_stream_release_locked(struct bf61_stream_out *out) {
    if (out->active_ref) {
        out->active_ref = false;
        if (g_dl1_stream_refs > 0) g_dl1_stream_refs--;
        if (g_dl1_stream_refs == 0) {
            __atomic_store_n(&g_dl1_stream_active, 0, __ATOMIC_RELEASE);
            dl1_close_locked();
        }
    }
}

/* ---- audio_stream_out methods ---- */
static uint32_t out_get_sample_rate(const struct audio_stream *s) { (void)s; return PCM_RATE; }
static int out_set_sample_rate(struct audio_stream *s, uint32_t r) { (void)s; return r == PCM_RATE ? 0 : -EINVAL; }
static size_t out_get_buffer_size(const struct audio_stream *s) {
    const struct bf61_stream_out *out = (const struct bf61_stream_out *)s;
    return (size_t)out->period_size * PCM_FRAME_BYTES;
}
static audio_channel_mask_t out_get_channels(const struct audio_stream *s) { (void)s; return AUDIO_CHANNEL_OUT_STEREO; }
static audio_format_t out_get_format(const struct audio_stream *s) { (void)s; return AUDIO_FORMAT_PCM_16_BIT; }
static int out_set_format(struct audio_stream *s, audio_format_t f) { (void)s; return f == AUDIO_FORMAT_PCM_16_BIT ? 0 : -EINVAL; }

static int out_standby(struct audio_stream *s) {
    struct bf61_stream_out *out = (struct bf61_stream_out *)s;
    if (out->kind == STREAM_KIND_DL1) {
        pthread_mutex_lock(&g_dl1_lock);
        dl1_stream_release_locked(out);
        pthread_mutex_unlock(&g_dl1_lock);
    } else if (out->kind == STREAM_KIND_DL2) {
        pthread_mutex_lock(&out->lock);
        dl2_close_locked(out);
        pthread_mutex_unlock(&out->lock);
    }
    return 0;
}

static int out_dump(const struct audio_stream *s, int fd) { (void)s; (void)fd; return 0; }
static audio_devices_t out_get_device(const struct audio_stream *s) {
    return ((const struct bf61_stream_out *)s)->device;
}
static int out_set_device(struct audio_stream *s, audio_devices_t d) {
    ((struct bf61_stream_out *)s)->device = d;
    return 0;
}

static int out_set_parameters(struct audio_stream *s, const char *kv) {
    struct bf61_stream_out *out = (struct bf61_stream_out *)s;
    if (!kv) return 0;
    const char *p = strstr(kv, "routing=");
    if (p) {
        audio_devices_t d = (audio_devices_t)strtoul(p + 8, NULL, 0);
        if (d != 0 && d != out->device) {
            out->device = d;
            bf61_mixer_update_device(d);
        }
    }
    return 0;
}

static char *out_get_parameters(const struct audio_stream *s, const char *keys) {
    (void)s; (void)keys;
    return strdup("");
}
static int out_add_effect(const struct audio_stream *s, effect_handle_t e) { (void)s; (void)e; return 0; }
static int out_remove_effect(const struct audio_stream *s, effect_handle_t e) { (void)s; (void)e; return 0; }
static uint32_t out_get_latency(const struct audio_stream_out *s) {
    const struct bf61_stream_out *out = (const struct bf61_stream_out *)s;
    return (out->period_size * out->period_count * 1000u) / PCM_RATE;
}
static int out_set_volume(struct audio_stream_out *s, float l, float r) { (void)s; (void)l; (void)r; return -ENOSYS; }

static ssize_t out_write_dl1(struct bf61_stream_out *out, const void *buffer, size_t bytes) {
    size_t frames_total = bytes / PCM_FRAME_BYTES;
    __atomic_add_fetch(&g_dl1_waiting, 1, __ATOMIC_ACQ_REL);
    pthread_mutex_lock(&g_dl1_lock);
    __atomic_sub_fetch(&g_dl1_waiting, 1, __ATOMIC_ACQ_REL);

    bool opened_cold = false;
    if (dl1_stream_acquire_locked(out, &opened_cold) != 0) {
        pthread_mutex_unlock(&g_dl1_lock);
        usleep((useconds_t)((uint32_t)frames_total * 21u));
        return (ssize_t)bytes;
    }
    if (opened_cold)
        hap_set_cold_preroll();

    const uint8_t *ptr = (const uint8_t *)buffer;
    int16_t mix_buf[2048 * 2];
    bool hp_only = (out->device & (AUDIO_DEVICE_OUT_WIRED_HEADSET | AUDIO_DEVICE_OUT_WIRED_HEADPHONE)) != 0;
    size_t rem = frames_total;
    int retries = 0;
    while (rem > 0) {
        size_t chunk_fr = rem;
        const void *src_ptr = ptr;
        if (!hp_only && hap_has_pending()) {
            if (chunk_fr > 2048) chunk_fr = 2048;
            const int16_t *in_s = (const int16_t *)ptr;
            pthread_mutex_lock(&g_hap_lock);
            for (size_t i = 0; i < chunk_fr; i++) {
                int32_t h = (g_hap_preroll_frames > 0 || g_hap_pos < g_hap_total_frames ||
                             g_hap_gap_frames > 0 || g_hap_queued_tier >= 0)
                            ? (int32_t)hap_next_sample_locked() : 0;
                int32_t l = (int32_t)in_s[i * 2] + h;
                int32_t r = (int32_t)in_s[i * 2 + 1] + h;
                mix_buf[i * 2]     = soft_limit_s16(l);
                mix_buf[i * 2 + 1] = soft_limit_s16(r);
            }
            pthread_mutex_unlock(&g_hap_lock);
            src_ptr = mix_buf;
        }
        struct snd_xferi xfer;
        memset(&xfer, 0, sizeof(xfer));
        xfer.buf = (void *)src_ptr;
        xfer.frames = chunk_fr;
        int ret = ioctl(g_dl1_fd, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &xfer);
        if (ret < 0) {
            if (errno == EINTR) continue;
            if (retries < 2 && (errno == EPIPE || errno == ESTRPIPE || errno == EBADFD)) {
                retries++;
                if (errno == EPIPE) {
                    ioctl(g_dl1_fd, SNDRV_PCM_IOCTL_PREPARE);
                } else {
                    dl1_close_locked();
                    if (dl1_open_locked(out->device, NULL) != 0) break;
                }
                continue;
            }
            ALOGW("DL1 WRITEI_FRAMES failed: errno=%d", errno);
            dl1_close_locked();
            break;
        }
        retries = 0;
        size_t done = (size_t)xfer.result;
        if (done == 0) break;
        ptr += done * PCM_FRAME_BYTES;
        rem -= done;
        out->written_frames += done;
    }
    pthread_mutex_unlock(&g_dl1_lock);
    return (ssize_t)bytes;
}

static ssize_t out_write_dl2(struct bf61_stream_out *out, const void *buffer, size_t bytes) {
    size_t frames_total = bytes / PCM_FRAME_BYTES;
    pthread_mutex_lock(&out->lock);

    if (dl2_open_locked(out) != 0) {
        pthread_mutex_unlock(&out->lock);
        usleep((useconds_t)((uint32_t)frames_total * 21u));
        return (ssize_t)bytes;
    }

    const uint8_t *ptr = (const uint8_t *)buffer;
    size_t rem = frames_total;
    int retries = 0;
    while (rem > 0) {
        struct snd_xferi xfer;
        memset(&xfer, 0, sizeof(xfer));
        xfer.buf = (void *)ptr;
        xfer.frames = rem;
        int ret = ioctl(out->pcm_fd, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &xfer);
        if (ret < 0) {
            if (errno == EINTR) continue;
            if (retries < 2 && (errno == EPIPE || errno == ESTRPIPE || errno == EBADFD)) {
                retries++;
                if (errno == EPIPE) {
                    ioctl(out->pcm_fd, SNDRV_PCM_IOCTL_PREPARE);
                } else {
                    dl2_close_locked(out);
                    if (dl2_open_locked(out) != 0) break;
                }
                continue;
            }
            ALOGW("DL2 WRITEI_FRAMES failed: errno=%d", errno);
            dl2_close_locked(out);
            break;
        }
        retries = 0;
        size_t done = (size_t)xfer.result;
        if (done == 0) break;
        ptr += done * PCM_FRAME_BYTES;
        rem -= done;
        out->written_frames += done;
    }
    pthread_mutex_unlock(&out->lock);
    return (ssize_t)bytes;
}

static ssize_t out_write(struct audio_stream_out *s, const void *buffer, size_t bytes) {
    struct bf61_stream_out *out = (struct bf61_stream_out *)s;
    if (!buffer || bytes == 0) return 0;

    if (out->kind == STREAM_KIND_DL1)
        return out_write_dl1(out, buffer, bytes);
    if (out->kind == STREAM_KIND_DL2)
        return out_write_dl2(out, buffer, bytes);

    /* STREAM_KIND_VIRTUAL (incall_music_uplink) */
    size_t frames_total = bytes / PCM_FRAME_BYTES;
    usleep((useconds_t)((uint32_t)frames_total * 21u));
    out->written_frames += frames_total;
    return (ssize_t)bytes;
}

static int out_get_render_position(const struct audio_stream_out *s, uint32_t *dsp_frames) {
    const struct bf61_stream_out *out = (const struct bf61_stream_out *)s;
    if (dsp_frames) *dsp_frames = (uint32_t)out->written_frames;
    return 0;
}

static int out_get_presentation_position(const struct audio_stream_out *s, uint64_t *frames, struct timespec *ts) {
    struct bf61_stream_out *out = (struct bf61_stream_out *)s;
    int fd = -1;
    uint64_t written = 0;

    if (out->kind == STREAM_KIND_DL1) {
        pthread_mutex_lock(&g_dl1_lock);
        fd = g_dl1_fd;
        written = out->written_frames;
        snd_pcm_sframes_t delay = 0;
        uint64_t presented = written;
        if (fd >= 0 && ioctl(fd, SNDRV_PCM_IOCTL_DELAY, &delay) == 0 && delay > 0) {
            uint64_t d = (uint64_t)delay;
            presented = (written > d) ? (written - d) : 0;
        }
        if (presented < out->last_presented)
            presented = out->last_presented;
        else
            out->last_presented = presented;
        if (frames) *frames = presented;
        if (ts) clock_gettime(CLOCK_MONOTONIC, ts);
        pthread_mutex_unlock(&g_dl1_lock);
        return 0;
    }

    if (out->kind == STREAM_KIND_DL2) {
        pthread_mutex_lock(&out->lock);
        fd = out->pcm_fd;
        written = out->written_frames;
        snd_pcm_sframes_t delay = 0;
        uint64_t presented = written;
        if (fd >= 0 && ioctl(fd, SNDRV_PCM_IOCTL_DELAY, &delay) == 0 && delay > 0) {
            uint64_t d = (uint64_t)delay;
            presented = (written > d) ? (written - d) : 0;
        }
        if (presented < out->last_presented)
            presented = out->last_presented;
        else
            out->last_presented = presented;
        if (frames) *frames = presented;
        if (ts) clock_gettime(CLOCK_MONOTONIC, ts);
        pthread_mutex_unlock(&out->lock);
        return 0;
    }

    if (frames) *frames = out->written_frames;
    if (ts) clock_gettime(CLOCK_MONOTONIC, ts);
    return 0;
}

/* ---- Minimal audio_stream_in (silent stub so audioserver never crashes) ---- */
static uint32_t in_get_sample_rate(const struct audio_stream *s) { return ((const struct bf61_stream_in *)s)->sample_rate; }
static int in_set_sample_rate(struct audio_stream *s, uint32_t r) { ((struct bf61_stream_in *)s)->sample_rate = r; return 0; }
static size_t in_get_buffer_size(const struct audio_stream *s) { (void)s; return 2048; }
static audio_channel_mask_t in_get_channels(const struct audio_stream *s) { (void)s; return AUDIO_CHANNEL_IN_MONO; }
static audio_format_t in_get_format(const struct audio_stream *s) { (void)s; return AUDIO_FORMAT_PCM_16_BIT; }
static int in_set_format(struct audio_stream *s, audio_format_t f) { (void)s; (void)f; return 0; }
static int in_standby(struct audio_stream *s) { (void)s; return 0; }
static int in_dump(const struct audio_stream *s, int fd) { (void)s; (void)fd; return 0; }
static audio_devices_t in_get_device(const struct audio_stream *s) { (void)s; return 0x80000004u; }
static int in_set_device(struct audio_stream *s, audio_devices_t d) { (void)s; (void)d; return 0; }
static int in_set_parameters(struct audio_stream *s, const char *kv) { (void)s; (void)kv; return 0; }
static char *in_get_parameters(const struct audio_stream *s, const char *k) { (void)s; (void)k; return strdup(""); }
static int in_set_gain(struct audio_stream_in *s, float g) { (void)s; (void)g; return 0; }
static ssize_t in_read(struct audio_stream_in *s, void *buf, size_t bytes) {
    struct bf61_stream_in *in = (struct bf61_stream_in *)s;
    if (buf && bytes) memset(buf, 0, bytes);
    (void)in;
    usleep(10000u);
    return (ssize_t)bytes;
}
static uint32_t in_get_frames_lost(struct audio_stream_in *s) { (void)s; return 0; }

/* ---- audio_hw_device methods ---- */
static int adev_init_check(const struct audio_hw_device *dev) { (void)dev; return 0; }
static int adev_set_voice_volume(struct audio_hw_device *dev, float v) { (void)dev; (void)v; return 0; }
static int adev_set_master_volume(struct audio_hw_device *dev, float v) {
    ((struct bf61_audio_dev *)dev)->master_vol = v;
    return -ENOSYS;
}
static int adev_get_master_volume(struct audio_hw_device *dev, float *v) {
    if (v) *v = ((struct bf61_audio_dev *)dev)->master_vol;
    return -ENOSYS;
}
static int adev_set_mode(struct audio_hw_device *dev, audio_mode_t m) { (void)dev; (void)m; return 0; }
static int adev_set_mic_mute(struct audio_hw_device *dev, bool state) {
    ((struct bf61_audio_dev *)dev)->mic_mute = state;
    return 0;
}
static int adev_get_mic_mute(const struct audio_hw_device *dev, bool *state) {
    if (state) *state = ((const struct bf61_audio_dev *)dev)->mic_mute;
    return 0;
}
static int adev_set_master_mute(struct audio_hw_device *dev, bool m) {
    ((struct bf61_audio_dev *)dev)->master_mute = m;
    return -ENOSYS;
}
static int adev_get_master_mute(struct audio_hw_device *dev, bool *m) {
    if (m) *m = ((struct bf61_audio_dev *)dev)->master_mute;
    return -ENOSYS;
}
static int adev_set_parameters(struct audio_hw_device *dev, const char *kv) { (void)dev; (void)kv; return 0; }
static char *adev_get_parameters(const struct audio_hw_device *dev, const char *k) { (void)dev; (void)k; return strdup(""); }
static size_t adev_get_input_buffer_size(const struct audio_hw_device *dev, const struct audio_config *cfg) {
    (void)dev; (void)cfg; return 2048;
}

static int adev_open_output_stream(struct audio_hw_device *dev,
                                   audio_io_handle_t handle,
                                   audio_devices_t devices,
                                   audio_output_flags_t flags,
                                   struct audio_config *config,
                                   struct audio_stream_out **stream_out,
                                   const char *address) {
    (void)dev; (void)handle; (void)address;
    if (!stream_out) return -EINVAL;

    struct bf61_stream_out *out = calloc(1, sizeof(*out));
    if (!out) return -ENOMEM;

    pthread_mutex_init(&out->lock, NULL);
    out->pcm_fd = -1;
    out->active_ref = false;
    out->device = devices ? devices : AUDIO_DEVICE_OUT_SPEAKER;

    if (flags & AUDIO_OUTPUT_FLAG_INCALL_MUSIC) {
        out->kind = STREAM_KIND_VIRTUAL;
        out->period_size = DL1_PERIOD_SIZE;
        out->period_count = DL1_PERIOD_COUNT;
    } else if (flags & AUDIO_OUTPUT_FLAG_DEEP_BUFFER) {
        out->kind = STREAM_KIND_DL2;
        out->period_size = DL2_PERIOD_SIZE;
        out->period_count = DL2_PERIOD_COUNT;
    } else {
        out->kind = STREAM_KIND_DL1;
        out->period_size = DL1_PERIOD_SIZE;
        out->period_count = DL1_PERIOD_COUNT;
    }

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

    if (config) {
        config->sample_rate = PCM_RATE;
        config->channel_mask = AUDIO_CHANNEL_OUT_STEREO;
        config->format = AUDIO_FORMAT_PCM_16_BIT;
    }

    *stream_out = &out->base;

    if (out->kind == STREAM_KIND_DL1) {
        pthread_mutex_lock(&g_dl1_lock);
        if (!g_primary_out && (out->device & AUDIO_DEVICE_OUT_SPEAKER))
            g_primary_out = out;
        if (!g_hap_thread_started) {
            if (pthread_create(&g_hap_tid, NULL, bf61_haptic_thread_fn, NULL) == 0) {
                g_hap_thread_started = true;
            }
        }
        pthread_mutex_unlock(&g_dl1_lock);
    }

    ALOGI("open_output_stream OK (kind=%d, flags=0x%x, devices=0x%x, period=%u)",
          (int)out->kind, flags, out->device, out->period_size);
    return 0;
}

static void adev_close_output_stream(struct audio_hw_device *dev, struct audio_stream_out *stream) {
    (void)dev;
    if (!stream) return;
    struct bf61_stream_out *out = (struct bf61_stream_out *)stream;
    if (out->kind == STREAM_KIND_DL1) {
        pthread_mutex_lock(&g_dl1_lock);
        if (g_primary_out == out)
            g_primary_out = NULL;
        dl1_stream_release_locked(out);
        pthread_mutex_unlock(&g_dl1_lock);
    } else if (out->kind == STREAM_KIND_DL2) {
        pthread_mutex_lock(&out->lock);
        dl2_close_locked(out);
        pthread_mutex_unlock(&out->lock);
    }
    pthread_mutex_destroy(&out->lock);
    free(out);
}

static int adev_open_input_stream(struct audio_hw_device *dev,
                                  audio_io_handle_t handle,
                                  audio_devices_t devices,
                                  struct audio_config *config,
                                  struct audio_stream_in **stream_in,
                                  audio_input_flags_t flags,
                                  const char *address,
                                  audio_source_t source) {
    (void)dev; (void)handle; (void)devices; (void)flags; (void)address; (void)source;
    if (!stream_in) return -EINVAL;
    struct bf61_stream_in *in = calloc(1, sizeof(*in));
    if (!in) return -ENOMEM;
    in->sample_rate = (config && config->sample_rate) ? config->sample_rate : 16000;
    in->base.common.get_sample_rate = in_get_sample_rate;
    in->base.common.set_sample_rate = in_set_sample_rate;
    in->base.common.get_buffer_size = in_get_buffer_size;
    in->base.common.get_channels = in_get_channels;
    in->base.common.get_format = in_get_format;
    in->base.common.set_format = in_set_format;
    in->base.common.standby = in_standby;
    in->base.common.dump = in_dump;
    in->base.common.get_device = in_get_device;
    in->base.common.set_device = in_set_device;
    in->base.common.set_parameters = in_set_parameters;
    in->base.common.get_parameters = in_get_parameters;
    in->base.common.add_audio_effect = out_add_effect;
    in->base.common.remove_audio_effect = out_remove_effect;
    in->base.set_gain = in_set_gain;
    in->base.read = in_read;
    in->base.get_input_frames_lost = in_get_frames_lost;
    if (config) {
        config->sample_rate = in->sample_rate;
        config->channel_mask = AUDIO_CHANNEL_IN_MONO;
        config->format = AUDIO_FORMAT_PCM_16_BIT;
    }
    *stream_in = &in->base;
    return 0;
}

static void adev_close_input_stream(struct audio_hw_device *dev, struct audio_stream_in *stream) {
    (void)dev;
    free(stream);
}

static int adev_dump(const struct audio_hw_device *dev, int fd) { (void)dev; (void)fd; return 0; }

static int adev_close(struct hw_device_t *device) {
    struct bf61_audio_dev *adev = (struct bf61_audio_dev *)device;
    if (!adev) return 0;
    pthread_mutex_destroy(&adev->lock);
    free(adev);
    return 0;
}

static int adev_open(const struct hw_module_t *module, const char *name, struct hw_device_t **device) {
    if (!name || strcmp(name, "audio_hw_if") != 0) return -EINVAL;
    struct bf61_audio_dev *adev = calloc(1, sizeof(*adev));
    if (!adev) return -ENOMEM;

    pthread_mutex_init(&adev->lock, NULL);
    adev->master_vol = 1.0f;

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
    ALOGI("BF61 Linux 6.6 ALSA Primary Audio HAL opened (v16.5 DL1+DL2 HW-MIX)!");
    return 0;
}

static struct hw_module_methods_t audio_module_methods = {
    .open = adev_open,
};

struct hw_module_t HMI __attribute__((visibility("default"))) = {
    .tag = HARDWARE_MODULE_TAG,
    .module_api_version = AUDIO_MODULE_API_VERSION_0_1,
    .hal_api_version = HARDWARE_HAL_API_VERSION,
    .id = "audio",
    .name = "BF61 Linux 6.6 mt6765-mt6357 Audio HAL",
    .author = "BF61 Linux 6.6 Port",
    .methods = &audio_module_methods,
};
