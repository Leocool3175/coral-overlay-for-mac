#include <algorithm>
#include <cctype>
#include <cstring>
#include "game.h"
#include "java.h"
#include "logger.h"
#include "name_tag.h"

namespace Game {
    namespace {
        struct ClassNames {
            const char* scheme;
            const char *minecraft, *guiScreen, *guiChat, *netHandler, *session, *playerInfo, *chatComponent, *team;
            const char *world = nullptr, *worldClient = nullptr, *scoreboard = nullptr;
            bool Is17() const { return world != nullptr; }
        };
        constexpr ClassNames kMcp17 = { "1.7.10, net.minecraft.*", "net/minecraft/client/Minecraft",
            "net/minecraft/client/gui/GuiScreen", "net/minecraft/client/gui/GuiChat",
            "net/minecraft/client/network/NetHandlerPlayClient", "net/minecraft/util/Session",
            "net/minecraft/client/gui/GuiPlayerInfo", nullptr, "net/minecraft/scoreboard/ScorePlayerTeam",
            "net/minecraft/world/World", "net/minecraft/client/multiplayer/WorldClient", "net/minecraft/scoreboard/Scoreboard" };
        constexpr ClassNames kSchemes[] = {
            { "1.8.9, net.minecraft.*", "net/minecraft/client/Minecraft", "net/minecraft/client/gui/GuiScreen",
              "net/minecraft/client/gui/GuiChat", "net/minecraft/client/network/NetHandlerPlayClient",
              "net/minecraft/util/Session", "net/minecraft/client/network/NetworkPlayerInfo",
              "net/minecraft/util/IChatComponent", "net/minecraft/scoreboard/ScorePlayerTeam" },
            { "1.8.9, offuscati", "ave", "axu", "awv", "bcy", "avm", "bdc", "eu", "aul" },
            { "1.7.10, offuscati", "bao", "bdw", "bct", "bjb", "bbs", "bjl", nullptr, "azy", "ahb", "bjf", "bac" },
        };
        constexpr const char* kProfileSig = "()Lcom/mojang/authlib/GameProfile;";
        constexpr const char* kMenuClassName = "CoralOverlayMenu";
        constexpr jint kStatic = 0x0008;

        jclass g_minecraft = nullptr, g_guiChat = nullptr, g_menu = nullptr;
        jfieldID g_instance = nullptr, g_currentScreen = nullptr;
        jmethodID g_displayScreen = nullptr, g_getNetHandler = nullptr, g_getPlayers = nullptr;
        jmethodID g_getSession = nullptr, g_sessionProfile = nullptr;
        jmethodID g_toArray = nullptr, g_menuCtor = nullptr;
        jmethodID g_infoProfile = nullptr, g_profileName = nullptr;
        jmethodID g_infoDisplayName = nullptr, g_infoTeam = nullptr, g_formattedText = nullptr, g_teamFormat = nullptr;

        jfieldID g_playerList = nullptr, g_entryText = nullptr, g_world = nullptr;
        jmethodID g_getScoreboard = nullptr, g_teamOf = nullptr;

        std::string Ref(const char* cls) { return std::string("L") + cls + ";"; }

        template <class T> void Free(T* p) { if (p) Java::jvmti->Deallocate(reinterpret_cast<unsigned char*>(p)); }

        jfieldID FieldOfType(jclass cls, const std::string& sig, bool isStatic) {
            jint count = 0;
            jfieldID* fields = nullptr;
            if (Java::jvmti->GetClassFields(cls, &count, &fields) != JVMTI_ERROR_NONE) return nullptr;
            jfieldID match = nullptr;
            for (jint i = 0; i < count && !match; ++i) {
                char* s = nullptr;
                jint mods = 0;
                if (Java::jvmti->GetFieldName(cls, fields[i], nullptr, &s, nullptr) == JVMTI_ERROR_NONE && sig == s &&
                    Java::jvmti->GetFieldModifiers(cls, fields[i], &mods) == JVMTI_ERROR_NONE &&
                    ((mods & kStatic) != 0) == isStatic) match = fields[i];
                Free(s);
            }
            Free(fields);
            return match;
        }

        jmethodID MethodOfType(jclass cls, const std::string& sig, std::initializer_list<const char*> preferred) {
            jint count = 0;
            jmethodID* methods = nullptr;
            if (Java::jvmti->GetClassMethods(cls, &count, &methods) != JVMTI_ERROR_NONE) return nullptr;
            jmethodID match = nullptr;
            for (jint i = 0; i < count; ++i) {
                char *name = nullptr, *s = nullptr;
                jint mods = 0;
                if (Java::jvmti->GetMethodName(methods[i], &name, &s, nullptr) == JVMTI_ERROR_NONE && sig == s &&
                    Java::jvmti->GetMethodModifiers(methods[i], &mods) == JVMTI_ERROR_NONE && !(mods & kStatic)) {
                    const bool known = std::any_of(preferred.begin(), preferred.end(),
                        [&](const char* p) { return std::strcmp(p, name) == 0; });
                    if (known || !match) match = methods[i];
                    if (known) count = 0;
                }
                Free(name);
                Free(s);
            }
            Free(methods);
            return match;
        }

        const ClassNames* FindMinecraft(JNIEnv* env, jclass& out) {
            jint count = 0;
            jclass* classes = nullptr;
            if (Java::jvmti->GetLoadedClasses(&count, &classes) != JVMTI_ERROR_NONE) return nullptr;
            const ClassNames* found = nullptr;
            for (jint i = 0; i < count; ++i) {
                char* sig = nullptr;
                if (!found && Java::jvmti->GetClassSignature(classes[i], &sig, nullptr) == JVMTI_ERROR_NONE && sig) {
                    for (const ClassNames& n : kSchemes) {
                        if (Ref(n.minecraft) == sig && FieldOfType(classes[i], sig, true)) {
                            found = &n;
                            out = static_cast<jclass>(env->NewGlobalRef(classes[i]));
                            break;
                        }
                    }
                }
                Free(sig);
                env->DeleteLocalRef(classes[i]);
            }
            Free(classes);
            return found;
        }

        std::string MenuBytecode(const char* superName) {
            std::string b;
            auto u1 = [&](int v) { b += static_cast<char>(v); };
            auto u2 = [&](int v) { u1(v >> 8); u1(v); };
            auto u4 = [&](int v) { u2(v >> 16); u2(v); };
            auto utf = [&](const char* s) { u1(1); u2(static_cast<int>(std::strlen(s))); b += s; };
            const char* const pauseNames[] = { "d", "func_73868_f", "doesGuiPauseGame" };

            u4(static_cast<int>(0xCAFEBABE)); u2(0); u2(50);
            u2(14);
            utf(kMenuClassName);
            u1(7); u2(1);
            utf(superName);
            u1(7); u2(3);
            utf("<init>"); utf("()V");
            utf("Code");
            u1(12); u2(5); u2(6);
            u1(10); u2(4); u2(8);
            utf("()Z");
            for (const char* n : pauseNames) utf(n);

            u2(0x0021); u2(2); u2(4); u2(0); u2(0);
            auto method = [&](int name, int desc, int stack, std::initializer_list<int> code) {
                u2(1); u2(name); u2(desc); u2(1);
                u2(7); u4(12 + static_cast<int>(code.size())); u2(stack); u2(1);
                u4(static_cast<int>(code.size()));
                for (int c : code) u1(c);
                u2(0); u2(0);
            };
            u2(4);
            method(5, 6, 1, { 0x2A, 0xB7, 0, 9, 0xB1 });
            for (int i = 0; i < 3; ++i) method(11 + i, 10, 1, { 0x03, 0xAC });
            u2(0);
            return b;
        }

        std::string ToString(JNIEnv* env, jstring s) {
            if (!s) return {};
            const char* c = env->GetStringUTFChars(s, nullptr);
            std::string out = c ? c : "";
            if (c) env->ReleaseStringUTFChars(s, c);
            return out;
        }

        std::string ProfileName(JNIEnv* env, jobject profile) {
            if (!profile) return {};
            if (!g_profileName) {
                jclass cls = env->GetObjectClass(profile);
                g_profileName = env->GetMethodID(cls, "getName", "()Ljava/lang/String;");
                env->DeleteLocalRef(cls);
                if (Java::ClearException(env) || !g_profileName) return {};
            }
            jstring name = static_cast<jstring>(env->CallObjectMethod(profile, g_profileName));
            if (Java::ClearException(env)) return {};
            std::string out = ToString(env, name);
            if (name) env->DeleteLocalRef(name);
            return out;
        }

        std::string TextOf(JNIEnv* env, jobject object, jmethodID method, jstring argument = nullptr) {
            if (!object) return {};
            jstring text = static_cast<jstring>(env->CallObjectMethod(object, method, argument));
            if (Java::ClearException(env)) text = nullptr;
            std::string out = ToString(env, text);
            if (text) env->DeleteLocalRef(text);
            env->DeleteLocalRef(object);
            return out;
        }

        std::string TeamText17(JNIEnv* env, jobject scoreboard, const std::string& text) {
            if (!scoreboard) return {};
            jstring name = env->NewStringUTF(text.c_str());
            jobject team = env->CallObjectMethod(scoreboard, g_teamOf, name);
            if (Java::ClearException(env)) team = nullptr;
            const std::string out = TextOf(env, team, g_teamFormat, name);
            if (name) env->DeleteLocalRef(name);
            return out;
        }

        jobject Instance(JNIEnv* env) { return env->GetStaticObjectField(g_minecraft, g_instance); }

        void Display(JNIEnv* env, jobject screen) {
            jobject mc = Instance(env);
            if (!mc) return;
            env->CallVoidMethod(mc, g_displayScreen, screen);
            if (Java::ClearException(env)) Log("[game] errore Java cambiando schermata");
            env->DeleteLocalRef(mc);
        }

        std::string Lower(std::string s) {
            for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return s;
        }
    }

    Status Init(JNIEnv* env) {
        jclass minecraft = nullptr;
        const ClassNames* names = FindMinecraft(env, minecraft);
        if (!names) return Status::NotLoaded;
        jfieldID instance = FieldOfType(minecraft, Ref(names->minecraft), true);
        jobject mc = env->GetStaticObjectField(minecraft, instance);
        if (Java::ClearException(env) || !mc) {
            env->DeleteGlobalRef(minecraft);
            return Status::NotLoaded;
        }
        env->DeleteLocalRef(mc);

        if (env->PushLocalFrame(32) != JNI_OK) { env->ExceptionClear(); return Status::NotLoaded; }
        bool ok = true;
        auto need = [&](auto value, const char* what) {
            Java::ClearException(env);
            if (!value) { Log(std::string("[game] non trovato: ") + what); ok = false; }
            return value;
        };

        jclass classClass = env->FindClass("java/lang/Class");
        jobject loader = env->CallObjectMethod(minecraft,
            env->GetMethodID(classClass, "getClassLoader", "()Ljava/lang/ClassLoader;"));
        jmethodID forName = env->GetStaticMethodID(classClass, "forName",
            "(Ljava/lang/String;ZLjava/lang/ClassLoader;)Ljava/lang/Class;");
        auto load = [&](const char* name) -> jclass {
            std::string dotted = name;
            std::replace(dotted.begin(), dotted.end(), '/', '.');
            jobject c = env->CallStaticObjectMethod(classClass, forName, env->NewStringUTF(dotted.c_str()), JNI_TRUE, loader);
            return Java::ClearException(env) ? nullptr : static_cast<jclass>(c);
        };

        if (names->minecraft == std::string(kMcp17.minecraft) && !load(names->playerInfo)) names = &kMcp17;
        jclass guiScreen = need(load(names->guiScreen), "GuiScreen");
        jclass guiChat = need(load(names->guiChat), "GuiChat");
        jclass netHandler = need(load(names->netHandler), "NetHandlerPlayClient");
        jclass session = need(load(names->session), "Session");
        jclass playerInfo = need(load(names->playerInfo), "giocatore della tab list");
        if (ok) {
            g_instance = instance;
            g_currentScreen = need(FieldOfType(minecraft, Ref(names->guiScreen), false), "currentScreen");
            g_displayScreen = need(MethodOfType(minecraft, "(" + Ref(names->guiScreen) + ")V",
                { "a", "func_147108_a", "displayGuiScreen" }), "displayGuiScreen");
            g_getNetHandler = need(MethodOfType(minecraft, "()" + Ref(names->netHandler),
                { "u", "func_147114_u", "getNetHandler" }), "getNetHandler");
            if (names->Is17()) {
                g_playerList = need(FieldOfType(netHandler, "Ljava/util/List;", false), "playerInfoList");
                g_entryText = need(FieldOfType(playerInfo, "Ljava/lang/String;", false), "GuiPlayerInfo.name");
            } else {
                g_getPlayers = need(MethodOfType(netHandler, "()Ljava/util/Collection;",
                    { "d", "func_175106_d", "getPlayerInfoMap" }), "getPlayerInfoMap");
                g_infoProfile = need(MethodOfType(playerInfo, kProfileSig,
                    { "a", "func_178845_a", "getGameProfile" }), "NetworkPlayerInfo.getGameProfile");
            }
            g_getSession = need(MethodOfType(minecraft, "()" + Ref(names->session),
                { "L", "func_110432_I", "getSession" }), "getSession");
            g_sessionProfile = need(MethodOfType(session, kProfileSig,
                { "e", "func_148256_e", "getProfile" }), "Session.getProfile");
            jclass collection = env->FindClass("java/util/Collection");
            g_toArray = need(env->GetMethodID(collection, "toArray", "()[Ljava/lang/Object;"), "Collection.toArray");
        }
        if (ok) {
            if (jclass component = names->Is17() ? nullptr : load(names->chatComponent)) {
                g_formattedText = MethodOfType(component, "()Ljava/lang/String;", { "d", "func_150254_d", "getFormattedText" });
                if (g_formattedText) g_infoDisplayName = MethodOfType(playerInfo, "()" + Ref(names->chatComponent),
                    { "k", "func_178854_k", "getDisplayName" });
            }
            if (jclass team = load(names->team)) {
                g_teamFormat = MethodOfType(team, "(Ljava/lang/String;)Ljava/lang/String;", { "d", "func_142053_d", "formatString" });
                if (g_teamFormat && !names->Is17()) g_infoTeam = MethodOfType(playerInfo, "()" + Ref(names->team),
                    { "i", "func_178850_i", "getPlayerTeam" });
            }
            if (names->Is17()) {
                jclass world = load(names->world), scoreboard = load(names->scoreboard);
                g_world = FieldOfType(minecraft, Ref(names->worldClient), false);
                if (world) g_getScoreboard = MethodOfType(world, "()" + Ref(names->scoreboard),
                    { "W", "func_96441_U", "getScoreboard" });
                if (scoreboard && g_teamFormat && g_world && g_getScoreboard) g_teamOf = MethodOfType(scoreboard,
                    "(Ljava/lang/String;)" + Ref(names->team), { "i", "func_96509_i", "getPlayersTeam" });
            }
            if (names->Is17() ? !g_teamOf : !g_infoDisplayName || !g_infoTeam) Log("[game] gradi e colori dei nomi non disponibili del tutto");
        }
        if (ok) {
            const std::string code = MenuBytecode(names->guiScreen);
            jclass menu = env->DefineClass(kMenuClassName, loader, reinterpret_cast<const jbyte*>(code.data()),
                static_cast<jsize>(code.size()));
            if (Java::ClearException(env) || !menu) menu = load(kMenuClassName);
            need(menu, "schermata del menu");
            if (menu) {
                g_menuCtor = need(env->GetMethodID(menu, "<init>", "()V"), "costruttore della schermata");
                g_menu = static_cast<jclass>(env->NewGlobalRef(menu));
            }
            g_guiChat = static_cast<jclass>(env->NewGlobalRef(guiChat));
            g_minecraft = minecraft;
        }
        env->PopLocalFrame(nullptr);
        if (ok) Log(std::string("[game] pronto: Minecraft ") + names->scheme);
        else env->DeleteGlobalRef(minecraft);
        return ok ? Status::Ready : Status::Unsupported;
    }

    void Release(JNIEnv* env) {
        for (jclass* ref : { &g_minecraft, &g_guiChat, &g_menu }) {
            if (*ref) env->DeleteGlobalRef(*ref);
            *ref = nullptr;
        }
    }

    Screen CurrentScreen(JNIEnv* env) {
        jobject mc = Instance(env);
        if (!mc) return Screen::Other;
        jobject screen = env->GetObjectField(mc, g_currentScreen);
        Screen result = Screen::None;
        if (screen) {
            result = env->IsInstanceOf(screen, g_menu) ? Screen::Menu
                : env->IsInstanceOf(screen, g_guiChat) ? Screen::Chat : Screen::Other;
            env->DeleteLocalRef(screen);
        }
        env->DeleteLocalRef(mc);
        return result;
    }

    void OpenMenu(JNIEnv* env) {
        jobject screen = env->NewObject(g_menu, g_menuCtor);
        if (Java::ClearException(env) || !screen) {
            Log("[game] impossibile creare la schermata del menu");
            return;
        }
        Display(env, screen);
        env->DeleteLocalRef(screen);
    }

    void CloseScreen(JNIEnv* env) { Display(env, nullptr); }

    std::vector<Player> OnlinePlayers(JNIEnv* env) {
        std::vector<Player> online;
        if (env->PushLocalFrame(16) != JNI_OK) { env->ExceptionClear(); return online; }
        jobject mc = Instance(env);
        jobject handler = mc ? env->CallObjectMethod(mc, g_getNetHandler) : nullptr;
        if (Java::ClearException(env)) handler = nullptr;
        jobject players = !handler ? nullptr : g_playerList ? env->GetObjectField(handler, g_playerList)
            : env->CallObjectMethod(handler, g_getPlayers);
        if (Java::ClearException(env)) players = nullptr;
        jobjectArray entries = players ? static_cast<jobjectArray>(env->CallObjectMethod(players, g_toArray)) : nullptr;
        if (Java::ClearException(env)) entries = nullptr;

        jobject scoreboard = nullptr;
        if (g_teamOf && entries) {
            jobject world = env->GetObjectField(mc, g_world);
            scoreboard = world ? env->CallObjectMethod(world, g_getScoreboard) : nullptr;
            if (Java::ClearException(env)) scoreboard = nullptr;
        }

        const jsize count = entries ? env->GetArrayLength(entries) : 0;
        for (jsize i = 0; i < count; ++i) {
            jobject info = env->GetObjectArrayElement(entries, i);
            if (!info) continue;
            if (g_entryText) {
                jstring entry = static_cast<jstring>(env->GetObjectField(info, g_entryText));
                const std::string text = ToString(env, entry);
                if (entry) env->DeleteLocalRef(entry);
                env->DeleteLocalRef(info);
                Player player;
                player.name = NameInTabText(text);
                if (text != player.name) player.tabText = text;
                player.teamText = TeamText17(env, scoreboard, text);
                if (player.teamText.empty() && text != player.name) player.teamText = TeamText17(env, scoreboard, player.name);
                if (!player.name.empty()) online.push_back(std::move(player));
                continue;
            }
            jobject profile = env->CallObjectMethod(info, g_infoProfile);
            if (Java::ClearException(env)) profile = nullptr;
            Player player;
            player.name = ProfileName(env, profile);
            if (!player.name.empty()) {
                if (g_infoDisplayName) {
                    jobject text = env->CallObjectMethod(info, g_infoDisplayName);
                    if (Java::ClearException(env)) text = nullptr;
                    player.tabText = TextOf(env, text, g_formattedText);
                }
                if (g_infoTeam) {
                    jobject team = env->CallObjectMethod(info, g_infoTeam);
                    if (Java::ClearException(env)) team = nullptr;
                    jstring name = env->NewStringUTF(player.name.c_str());
                    player.teamText = TextOf(env, team, g_teamFormat, name);
                    if (name) env->DeleteLocalRef(name);
                }
                online.push_back(std::move(player));
            }
            if (profile) env->DeleteLocalRef(profile);
            env->DeleteLocalRef(info);
        }
        env->PopLocalFrame(nullptr);

        std::sort(online.begin(), online.end(),
            [](const Player& a, const Player& b) { return Lower(a.name) < Lower(b.name); });
        online.erase(std::unique(online.begin(), online.end(),
            [](const Player& a, const Player& b) { return a.name == b.name; }), online.end());
        return online;
    }

    std::string SelfName(JNIEnv* env) {
        if (env->PushLocalFrame(8) != JNI_OK) { env->ExceptionClear(); return {}; }
        jobject mc = Instance(env);
        jobject session = mc ? env->CallObjectMethod(mc, g_getSession) : nullptr;
        if (Java::ClearException(env)) session = nullptr;
        jobject profile = session ? env->CallObjectMethod(session, g_sessionProfile) : nullptr;
        if (Java::ClearException(env)) profile = nullptr;
        const std::string name = ProfileName(env, profile);
        env->PopLocalFrame(nullptr);
        return name;
    }
}
