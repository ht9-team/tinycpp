#include <jni.h>
#include <vector>
#include "libtcpp.h"
#include "shared/sync/webdav.h"

static std::string str(JNIEnv *env, jstring s) {
    if (!s) return {};
    const char *data = env->GetStringUTFChars(s, nullptr);
    if (!data) return {};
    std::string value(data);
    env->ReleaseStringUTFChars(s, data);
    return value;
}
static std::string bytes(JNIEnv *env, jbyteArray arr) {
    std::string data((size_t)env->GetArrayLength(arr), 0);
    env->GetByteArrayRegion(arr, 0, (jsize)data.size(), (jbyte *)data.data());
    return data;
}
#define NATIVE(name) Java_org_ht9_tinycpp_Main_##name
extern "C" JNIEXPORT jstring JNICALL NATIVE(version)(JNIEnv *env, jclass) {
    return env->NewStringUTF(tcpp_version());
}
extern "C" JNIEXPORT jstring JNICALL NATIVE(themeName)(JNIEnv *env, jclass, jint index) {
    return env->NewStringUTF(themes[(unsigned)index < 16 ? index : 0].id);
}
extern "C" JNIEXPORT jintArray JNICALL NATIVE(palette)(JNIEnv *env, jclass, jint index) {
    const Theme &t = themes[(unsigned)index < 16 ? index : 0];
    jint colors[] = {t.background,t.surface,t.foreground,t.accent,t.border,t.error};
    jintArray result = env->NewIntArray(6);
    if (result) env->SetIntArrayRegion(result, 0, 6, colors);
    return result;
}
extern "C" JNIEXPORT jbyteArray JNICALL NATIVE(compile)(JNIEnv *env, jclass, jbyteArray source) {
    std::string code = bytes(env, source);
    TCPPResult result{};
    std::vector<unsigned char> out;
    TCPPStatus status = tcpp_compile_buffer(code.data(), code.size(), nullptr, 0, &result);
    if (status == TCPP_BUFFER_TOO_SMALL && result.size <= 16*1024*1024) {
        out.resize(result.size);
        status = tcpp_compile_buffer(code.data(), code.size(), out.data(), out.size(), &result);
    }
    if (status != TCPP_OK) {
        std::string reason = std::to_string(result.line) + ":" + std::to_string(result.column) + "  " +
                             (result.message ? result.message : "Object too large");
        env->ThrowNew(env->FindClass("java/lang/IllegalArgumentException"), reason.c_str());
        return nullptr;
    }
    jbyteArray buffer = env->NewByteArray((jsize)out.size());
    if (buffer) env->SetByteArrayRegion(buffer, 0, (jsize)out.size(), (jbyte *)out.data());
    return buffer;
}
extern "C" JNIEXPORT jstring JNICALL NATIVE(settings)(JNIEnv *env, jclass, jstring file,
                                                       jint action, jbyteArray json) {
    SettingsStore store{str(env, file)};
    Settings v{};
    if (!store.load(v)) return nullptr;
    if (action >= 0 && action < 16) {
        v.theme = action;
        if (!store.save(v)) return nullptr;
    } else if (action == -2) {
        if (!json || !parse_settings(bytes(env, json), v) || !store.save(v)) return nullptr;
    } else if (action == -3 && (!store.rollback() || !store.load(v))) return nullptr;
    return env->NewStringUTF(settings_json(v).c_str());
}
extern "C" JNIEXPORT jint JNICALL NATIVE(sync)(JNIEnv *env, jclass cls, jstring file, jstring endpoint,
                                               jstring user, jstring password, jboolean push) {
    jmethodID send = env->GetStaticMethodID(cls, "exchange",
        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)[B");
    if (!send) return -1;
    auto transport = [&](const std::string *body, const std::string &tag) {
        jstring content = body ? env->NewStringUTF(body->c_str()) : nullptr;
        jstring condition = env->NewStringUTF(tag.c_str());
        auto data = (jbyteArray)env->CallStaticObjectMethod(cls, send, endpoint, user, password, content, condition);
        if (env->ExceptionCheck()) { env->ExceptionClear(); return DavReply{}; }
        if (!data) return DavReply{};
        std::string response = bytes(env, data);
        size_t split = response.find('\n', 4);
        if (response.size() < 5 || response[3] != '\n' || split == std::string::npos) return DavReply{};
        return DavReply{atoi(response.c_str()), response.substr(split+1), response.substr(4, split-4)};
    };
    return (jint)sync_settings(SettingsStore{str(env, file)}, str(env, endpoint), push, transport);
}
