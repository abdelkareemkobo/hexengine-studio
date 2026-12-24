// Use the pinned ui.android host in this translation unit so Java events can
// follow its generation checks, pins and synchronous WindowHost borrow.
#include <android/native_activity.h>
#include <android/log.h>
#include <stdint.h>

extern void studio_insets(uint64_t, float, float, float, float);
extern uint64_t studio_take_worker(uint64_t);
extern void studio_run_worker(uint64_t);
extern uint32_t studio_status(uint64_t);
extern uint64_t studio_copy(uint64_t, uint8_t *, size_t);

// NativeActivity normally directs the IME to its non-editable content view.
// Keep the host's tap and dismissal logic, targeting our InputConnection.
static void keyboard(ANativeActivity *a, jboolean visible) {
    JNIEnv *env = a->env;
    jclass cls = (*env)->GetObjectClass(env, a->clazz);
    jmethodID method = (*env)->GetMethodID(env, cls, "keyboard", "(Z)V");
    if (method) (*env)->CallVoidMethod(env, a->clazz, method, visible);
    (*env)->DeleteLocalRef(env, cls);
}

#define ANativeActivity_showSoftInput(a, flags) keyboard(a, JNI_TRUE)
#define ANativeActivity_hideSoftInput(a, flags) keyboard(a, JNI_FALSE)
#include "android/host/native_activity.c"

#define TAG "HexEngineStudio"

BLOOD_ANDROID_EXPORT void studio_create(ANativeActivity *a, void *saved, size_t len) {
    ANativeActivity_onCreate(a, saved, len);
    BloodAndroidHost *host = blood_android_host(a);
    if (!host) return;
    JNIEnv *env = a->env;
    jclass cls = (*env)->GetObjectClass(env, a->clazz);
    jfieldID field = (*env)->GetFieldID(env, cls, "token", "J");
    if (field) (*env)->SetLongField(env, a->clazz, field, (jlong)host->frame_token);
    (*env)->DeleteLocalRef(env, cls);
}

JNIEXPORT jlong JNICALL Java_org_hexengine_studio_StudioActivity_tick(
    JNIEnv *env, jclass cls, jlong token, jint left, jint top, jint right, jint bottom) {
    (void)env; (void)cls;
    BloodAndroidHost *host = blood_android_host_from_token((uint64_t)token);
    if (!host || !host->configured || host->paused || host->trapped) return 0;
    blood_android_pin(host);
    float scale = host->scale;
    studio_insets(host->handle, left/scale, top/scale, right/scale, bottom/scale);
    blood_android_dispatch_pinned(host, BLOOD_ANDROID_EV_TICK, 0, 0, 0,
                                  blood_android_mono_ns(), NULL, 0, false);
    uint64_t ticket = host->destroyed ? 0 : studio_take_worker(host->handle);
    blood_android_unpin(host);
    return (jlong)ticket;
}

JNIEXPORT void JNICALL Java_org_hexengine_studio_StudioActivity_runWorker(
    JNIEnv *env, jclass cls, jlong ticket) {
    (void)env; (void)cls;
    studio_run_worker((uint64_t)ticket);
    if (blood_last_trap_code())
        __android_log_print(ANDROID_LOG_ERROR, TAG, "HTTP worker failed: %s", blood_last_trap_msg());
}

JNIEXPORT jint JNICALL Java_org_hexengine_studio_StudioActivity_status(
    JNIEnv *env, jclass cls, jlong token) {
    (void)env; (void)cls;
    BloodAndroidHost *host = blood_android_host_from_token((uint64_t)token);
    return host && host->handle ? (jint)studio_status(host->handle) : 0;
}

JNIEXPORT void JNICALL Java_org_hexengine_studio_StudioActivity_input(
    JNIEnv *env, jclass cls, jlong token, jint key, jint mods, jbyteArray text) {
    (void)cls;
    BloodAndroidHost *host = blood_android_host_from_token((uint64_t)token);
    if (!host || !host->wants_keyboard) return;
    jsize n = text ? (*env)->GetArrayLength(env, text) : 0;
    jbyte *bytes = n ? (*env)->GetByteArrayElements(env, text, NULL) : NULL;
    if (n && !bytes) return;
    blood_android_pin(host);
    blood_android_dispatch_pinned(host, text ? BLOOD_ANDROID_EV_COMMIT : BLOOD_ANDROID_EV_KEY,
        (uint32_t)mods, key, 0, blood_android_mono_ns(), (const uint8_t *)bytes, (size_t)n, false);
    blood_android_unpin(host);
    if (bytes) (*env)->ReleaseByteArrayElements(env, text, bytes, JNI_ABORT);
}

JNIEXPORT jbyteArray JNICALL Java_org_hexengine_studio_StudioActivity_takeCopy(
    JNIEnv *env, jclass cls, jlong token) {
    (void)cls;
    BloodAndroidHost *host = blood_android_host_from_token((uint64_t)token);
    if (!host || !host->handle) return NULL;
    uint64_t n = studio_copy(host->handle, NULL, 0);
    if (!n || n > INT32_MAX) return NULL;
    jbyteArray data = (*env)->NewByteArray(env, (jsize)n);
    if (!data) return NULL;
    jbyte *bytes = (*env)->GetByteArrayElements(env, data, NULL);
    if (!bytes) return NULL;
    uint64_t written = studio_copy(host->handle, (uint8_t *)bytes, n);
    (*env)->ReleaseByteArrayElements(env, data, bytes, 0);
    return written == n ? data : NULL;
}
