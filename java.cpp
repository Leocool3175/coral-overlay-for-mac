#include <windows.h>
#include "java.h"
#include "logger.h"

namespace Java {
    JavaVM* vm = nullptr;
    jvmtiEnv* jvmti = nullptr;

    JNIEnv* Attach() {
        HMODULE jvmDll = GetModuleHandleA("jvm.dll");
        if (!jvmDll) {
            Log("[java] jvm.dll non trovata: non e' un processo Java");
            return nullptr;
        }
        using GetCreatedJavaVMs = jint(JNICALL*)(JavaVM**, jsize, jsize*);
        const auto getVMs = reinterpret_cast<GetCreatedJavaVMs>(GetProcAddress(jvmDll, "JNI_GetCreatedJavaVMs"));
        jsize count = 0;
        if (!getVMs || getVMs(&vm, 1, &count) != JNI_OK || count == 0 || !vm) {
            Log("[java] nessuna JavaVM");
            return nullptr;
        }

        JNIEnv* env = nullptr;
        if (vm->AttachCurrentThreadAsDaemon(reinterpret_cast<void**>(&env), nullptr) != JNI_OK || !env) {
            Log("[java] collegamento del thread fallito");
            return nullptr;
        }
        if (vm->GetEnv(reinterpret_cast<void**>(&jvmti), JVMTI_VERSION_1_2) != JNI_OK || !jvmti) {
            Log("[java] JVMTI non disponibile");
            vm->DetachCurrentThread();
            return nullptr;
        }
        return env;
    }

    void Detach() { if (vm) vm->DetachCurrentThread(); }

    void Release() {
        if (jvmti) jvmti->DisposeEnvironment();
        jvmti = nullptr;
    }

    JNIEnv* CurrentEnv() {
        JNIEnv* env = nullptr;
        if (!vm || vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK || !env) return nullptr;
        return env->ExceptionCheck() ? nullptr : env;
    }

    bool ClearException(JNIEnv* env) {
        if (!env->ExceptionCheck()) return false;
        env->ExceptionClear();
        return true;
    }
}
