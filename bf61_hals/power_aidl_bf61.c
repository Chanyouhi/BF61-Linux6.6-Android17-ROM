/*
 * Clean native Linux 6.6 AIDL android.hardware.power.IPower (V2) HAL for Famue BF61 (MT6765).
 * Replaces stock Android 12 mtkpower@1.0-service to eliminate Android 17
 * "mtkpower@impl: [setMode] unknown type" log errors while keeping VINTF/SELinux 100% compliant.
 *
 * Uses dlopen("libbinder_ndk.so") so it links cleanly against minimal Bionic stubs (libc/libdl/liblog).
 */
#include <dlfcn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern int __android_log_print(int prio, const char *tag, const char *fmt, ...);
#define LOGI(...) __android_log_print(4, "power.bf61", __VA_ARGS__)
#define LOGE(...) __android_log_print(6, "power.bf61", __VA_ARGS__)

typedef struct AIBinder AIBinder;
typedef struct AIBinder_Class AIBinder_Class;
typedef struct AParcel AParcel;
typedef struct AStatus AStatus;
typedef int32_t binder_status_t;
typedef uint32_t transaction_code_t;

typedef void *(*AIBinder_Class_onCreate)(void *args);
typedef void (*AIBinder_Class_onDestroy)(void *userData);
typedef binder_status_t (*AIBinder_Class_onTransact)(
    AIBinder *binder, transaction_code_t code, const AParcel *in, AParcel *out);

static AIBinder_Class *(*p_AIBinder_Class_define)(
    const char *interfaceDescriptor,
    AIBinder_Class_onCreate onCreate,
    AIBinder_Class_onDestroy onDestroy,
    AIBinder_Class_onTransact onTransact);
static AIBinder *(*p_AIBinder_new)(const AIBinder_Class *clazz, void *args);
static binder_status_t (*p_AServiceManager_addService)(AIBinder *binder, const char *instance);
static void (*p_ABinderProcess_setThreadPoolMaxThreadCount)(uint32_t numThreads);
static void (*p_ABinderProcess_startThreadPool)(void);
static void (*p_ABinderProcess_joinThreadPool)(void);

static binder_status_t (*p_AParcel_readInt32)(const AParcel *parcel, int32_t *value);
static binder_status_t (*p_AParcel_readBool)(const AParcel *parcel, bool *value);
static binder_status_t (*p_AParcel_writeStatusHeader)(AParcel *parcel, const AStatus *status);
static binder_status_t (*p_AParcel_writeBool)(AParcel *parcel, bool value);
static binder_status_t (*p_AParcel_writeInt32)(AParcel *parcel, int32_t value);
static binder_status_t (*p_AParcel_writeString)(AParcel *parcel, const char *string, int32_t length);

static AStatus *(*p_AStatus_newOk)(void);
static AStatus *(*p_AStatus_fromExceptionCode)(int32_t exception);
static void (*p_AStatus_delete)(AStatus *status);

#define STATUS_OK                       0
#define STATUS_UNKNOWN_TRANSACTION      (-12)
#define EX_UNSUPPORTED_OPERATION        (-7)

#define TX_SET_MODE                     1u
#define TX_IS_MODE_SUPPORTED            2u
#define TX_SET_BOOST                    3u
#define TX_IS_BOOST_SUPPORTED           4u
#define TX_CREATE_HINT_SESSION          5u
#define TX_GET_HINT_PREFERRED_RATE      6u
#define TX_GET_INTERFACE_HASH           16777214u
#define TX_GET_INTERFACE_VERSION        16777215u

static const char *kPowerDescriptor = "android.hardware.power.IPower";
static const char *kPowerInstance   = "android.hardware.power.IPower/default";
static const char *kPowerHash       = "ef4f5ed58e39693f25c1f8fdcfe7b958c6b800bc";

static void *power_on_create(void *args) { return args; }
static void power_on_destroy(void *userData) { (void)userData; }

static binder_status_t write_ok_bool(AParcel *out, bool val) {
    AStatus *st = p_AStatus_newOk();
    binder_status_t rc = p_AParcel_writeStatusHeader(out, st);
    p_AStatus_delete(st);
    if (rc != STATUS_OK) return rc;
    return p_AParcel_writeBool(out, val);
}

static binder_status_t write_unsupported(AParcel *out) {
    AStatus *st = p_AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION);
    binder_status_t rc = p_AParcel_writeStatusHeader(out, st);
    p_AStatus_delete(st);
    return rc;
}

static binder_status_t power_on_transact(
    AIBinder *binder, transaction_code_t code, const AParcel *in, AParcel *out)
{
    (void)binder;
    switch (code) {
    case TX_SET_MODE: {
        int32_t mode = 0;
        bool enabled = false;
        (void)p_AParcel_readInt32(in, &mode);
        (void)p_AParcel_readBool(in, &enabled);
        return STATUS_OK;
    }
    case TX_IS_MODE_SUPPORTED: {
        int32_t mode = 0;
        (void)p_AParcel_readInt32(in, &mode);
        /* Support standard modes cleanly (INTERACTIVE=7, LOW_POWER=1, LAUNCH=5, DEVICE_IDLE=8, DISPLAY_INACTIVE=9) */
        bool supported = (mode == 1 || mode == 5 || mode == 7 || mode == 8 || mode == 9);
        return write_ok_bool(out, supported);
    }
    case TX_SET_BOOST: {
        int32_t boost = 0, duration_ms = 0;
        (void)p_AParcel_readInt32(in, &boost);
        (void)p_AParcel_readInt32(in, &duration_ms);
        return STATUS_OK;
    }
    case TX_IS_BOOST_SUPPORTED: {
        int32_t boost = 0;
        (void)p_AParcel_readInt32(in, &boost);
        return write_ok_bool(out, (boost == 0));
    }
    case TX_CREATE_HINT_SESSION:
    case TX_GET_HINT_PREFERRED_RATE:
        return write_unsupported(out);
    case TX_GET_INTERFACE_VERSION: {
        AStatus *st = p_AStatus_newOk();
        binder_status_t rc = p_AParcel_writeStatusHeader(out, st);
        p_AStatus_delete(st);
        if (rc != STATUS_OK) return rc;
        return p_AParcel_writeInt32(out, 2);
    }
    case TX_GET_INTERFACE_HASH: {
        AStatus *st = p_AStatus_newOk();
        binder_status_t rc = p_AParcel_writeStatusHeader(out, st);
        p_AStatus_delete(st);
        if (rc != STATUS_OK) return rc;
        return p_AParcel_writeString(out, kPowerHash, (int32_t)strlen(kPowerHash));
    }
    default:
        return STATUS_UNKNOWN_TRANSACTION;
    }
}

#define LOAD_SYM(h, name) do { \
    p_##name = dlsym((h), #name); \
    if (!p_##name) { LOGE("dlsym failed: %s", #name); return 1; } \
} while (0)

int main(void) {
    void *h = dlopen("libbinder_ndk.so", RTLD_NOW);
    if (!h) {
        LOGE("dlopen(libbinder_ndk.so) failed: %s", dlerror());
        return 1;
    }

    LOAD_SYM(h, AIBinder_Class_define);
    LOAD_SYM(h, AIBinder_new);
    LOAD_SYM(h, AServiceManager_addService);
    LOAD_SYM(h, ABinderProcess_setThreadPoolMaxThreadCount);
    LOAD_SYM(h, ABinderProcess_startThreadPool);
    LOAD_SYM(h, ABinderProcess_joinThreadPool);
    LOAD_SYM(h, AParcel_readInt32);
    LOAD_SYM(h, AParcel_readBool);
    LOAD_SYM(h, AParcel_writeStatusHeader);
    LOAD_SYM(h, AParcel_writeBool);
    LOAD_SYM(h, AParcel_writeInt32);
    LOAD_SYM(h, AParcel_writeString);
    LOAD_SYM(h, AStatus_newOk);
    LOAD_SYM(h, AStatus_fromExceptionCode);
    LOAD_SYM(h, AStatus_delete);

    p_ABinderProcess_setThreadPoolMaxThreadCount(2);
    p_ABinderProcess_startThreadPool();

    AIBinder_Class *cls = p_AIBinder_Class_define(
        kPowerDescriptor, power_on_create, power_on_destroy, power_on_transact);
    if (!cls) {
        LOGE("AIBinder_Class_define failed");
        return 1;
    }

    AIBinder *binder = p_AIBinder_new(cls, NULL);
    if (!binder) {
        LOGE("AIBinder_new failed");
        return 1;
    }

    binder_status_t st = p_AServiceManager_addService(binder, kPowerInstance);
    if (st != STATUS_OK) {
        LOGE("AServiceManager_addService(%s) failed: %d", kPowerInstance, st);
        return 1;
    }

    LOGI("BF61 native AIDL Power HAL v2 registered: %s", kPowerInstance);
    p_ABinderProcess_joinThreadPool();
    return 0;
}
