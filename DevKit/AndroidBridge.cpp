#include "GuiOperations.h"
#include <jni.h>
#include <string>
#include <stdexcept>

// Pass UTF-8 bytes rather than JNI modified UTF-8 strings. This preserves JSON
// containing emoji and paths with non-ASCII characters in either direction.
extern "C" JNIEXPORT jbyteArray JNICALL
Java_com_nkhook_devkit_NativeDevKit_execute(JNIEnv* env, jclass, jbyteArray workspace, jbyteArray request) {
    auto read = [env](jbyteArray value) {
        if (!value)
            throw std::runtime_error("Missing request data.");
        jsize size = env->GetArrayLength(value);
        if (size > 4 * 1024 * 1024)
            throw std::runtime_error("Request exceeds the 4 MiB limit.");
        std::string bytes(static_cast<size_t>(size), '\0');
        env->GetByteArrayRegion(value, 0, size, reinterpret_cast<jbyte*>(bytes.data()));
        return bytes;
    };
    std::string response;
    try {
        response = DevKit::Gui::Execute(read(workspace), nlohmann::json::parse(read(request))).dump(-1, ' ', false,
            nlohmann::json::error_handler_t::replace);
    } catch (const std::exception& error) {
        response = nlohmann::json({{"ok", false}, {"message", error.what()}, {"log", error.what()}}).dump();
    }
    jbyteArray bytes = env->NewByteArray(static_cast<jsize>(response.size()));
    if (bytes)
        env->SetByteArrayRegion(bytes, 0, static_cast<jsize>(response.size()), reinterpret_cast<const jbyte*>(response.data()));
    return bytes;
}
