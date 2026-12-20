#define GL_SILENCE_DEPRECATION 1
#import <Cocoa/Cocoa.h>
#import <OpenGL/OpenGL.h>
#import <objc/runtime.h>
#include <atomic>
#include <cmath>
#include "render_hook.h"
#include "frame.h"
#include "input.h"
#include "logger.h"
#include "platform.h"

namespace RenderHook {
    namespace {
        using FlushBufferFn = void(*)(NSOpenGLContext*, SEL);
        std::atomic<FlushBufferFn> g_original{ nullptr };
        std::atomic<bool> g_installed{ false };
        std::atomic<int> g_inside{ 0 };

        // Cached surface metrics for LWJGL 2 (which calls flushBuffer off the Cocoa main thread).
        std::atomic<void*> g_cachedView{ nullptr };
        std::atomic<bool> g_cachedVisible{ false };
        std::atomic<int> g_cachedFbW{ 0 }, g_cachedFbH{ 0 };
        std::atomic<uint64_t> g_lastMetricRefresh{ 0 };
        std::atomic<bool> g_refreshPending{ false };

        bool QueryViewMetricsOnMain(NSOpenGLContext* ctx, void*& outView, int& outFbW, int& outFbH) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
            NSView* view = [ctx view];
#pragma clang diagnostic pop
            if (!view) {
                NSWindow* win = [NSApp keyWindow] ?: [NSApp mainWindow];
                view = [win contentView];
            }
            NSWindow* win = [view window];
            if (!view || !win || ![win isVisible]) return false;

            const NSRect bounds = [view bounds];
            if (bounds.size.width < 64 || bounds.size.height < 64) return false;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
            const BOOL hiRes = [view respondsToSelector:@selector(wantsBestResolutionOpenGLSurface)] &&
                               [view wantsBestResolutionOpenGLSurface];
#pragma clang diagnostic pop
            const NSRect surface = hiRes ? [view convertRectToBacking:bounds] : bounds;
            outFbW = static_cast<int>(std::lround(surface.size.width));
            outFbH = static_cast<int>(std::lround(surface.size.height));
            outView = (__bridge void*)view;
            Input::UpdateSurfaceSize(outView, static_cast<float>(bounds.size.width),
                static_cast<float>(bounds.size.height), outFbW, outFbH);
            return outFbW >= 64 && outFbH >= 64;
        }

        bool ResolveContextSurface(NSOpenGLContext* ctx, void*& outView, int& outFbW, int& outFbH) {
            if ([NSThread isMainThread]) {
                return QueryViewMetricsOnMain(ctx, outView, outFbW, outFbH);
            }
            const uint64_t now = Platform::NowMs();
            if ((now - g_lastMetricRefresh.load() > 100 || !g_cachedView.load()) && !g_refreshPending.exchange(true)) {
                [ctx retain];
                dispatch_async(dispatch_get_main_queue(), ^{
                    void* v = nullptr;
                    int w = 0, h = 0;
                    const bool ok = QueryViewMetricsOnMain(ctx, v, w, h);
                    g_cachedView = ok ? v : nullptr;
                    g_cachedVisible = ok;
                    g_cachedFbW = w;
                    g_cachedFbH = h;
                    g_lastMetricRefresh = Platform::NowMs();
                    g_refreshPending = false;
                    [ctx release];
                });
            }
            if (!g_cachedVisible.load()) return false;
            outView = g_cachedView.load();
            outFbW = g_cachedFbW.load();
            outFbH = g_cachedFbH.load();
            return outView && outFbW >= 64 && outFbH >= 64;
        }

        void HookedFlushBuffer(NSOpenGLContext* self, SEL _cmd) {
            static thread_local bool inside = false;
            ++g_inside;
            if (!inside && g_installed.load()) {
                inside = true;
                @autoreleasepool {
                    if (self && CGLGetCurrentContext() == [self CGLContextObj]) {
                        void* view = nullptr;
                        int fbW = 0, fbH = 0;
                        if (ResolveContextSurface(self, view, fbW, fbH)) {
                            Frame::OnFrame(view, fbW, fbH);
                        }
                    }
                }
                inside = false;
            }
            const FlushBufferFn orig = g_original.load();
            if (orig) orig(self, _cmd);
            --g_inside;
        }
    }

    bool Install() {
        if (g_installed.load()) return true;
        Class cls = objc_getClass("NSOpenGLContext");
        SEL sel = sel_registerName("flushBuffer");
        Method method = cls ? class_getInstanceMethod(cls, sel) : nullptr;
        if (!method) return false;

        const IMP current = method_getImplementation(method);
        if (current == reinterpret_cast<IMP>(&HookedFlushBuffer)) {
            g_installed = true;
            return true;
        }
        const IMP prev = method_setImplementation(method, reinterpret_cast<IMP>(&HookedFlushBuffer));
        if (!prev) return false;
        g_original = reinterpret_cast<FlushBufferFn>(prev);
        g_installed = true;
        Log("[render] agganciato -[NSOpenGLContext flushBuffer]");
        return true;
    }

    bool Uninstall() {
        g_installed = false;
        Class cls = objc_getClass("NSOpenGLContext");
        SEL sel = sel_registerName("flushBuffer");
        Method method = cls ? class_getInstanceMethod(cls, sel) : nullptr;
        const FlushBufferFn orig = g_original.load();
        bool clean = false;
        if (method && orig && method_getImplementation(method) == reinterpret_cast<IMP>(&HookedFlushBuffer)) {
            method_setImplementation(method, reinterpret_cast<IMP>(orig));
            clean = true;
        }
        while (g_inside.load() > 0) Platform::SleepMs(50);
        g_cachedView = nullptr;
        g_cachedVisible = false;
        return clean;
    }
}
