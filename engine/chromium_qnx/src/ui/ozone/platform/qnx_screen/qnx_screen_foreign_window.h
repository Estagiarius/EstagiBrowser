// Copyright 2026 EstagiBrowser Contributors.
// Use of this source code is governed by a BSD-style license compatible with Chromium.
//
// QNX Screen child-window attachment and EGL -> Skia CPU fallback helper for
// BlackBerry 10 Cascades ForeignWindowControl integration (RTA04, RNF04).

#ifndef UI_OZONE_PLATFORM_QNX_SCREEN_QNX_SCREEN_FOREIGN_WINDOW_H_
#define UI_OZONE_PLATFORM_QNX_SCREEN_QNX_SCREEN_FOREIGN_WINDOW_H_

#include <screen/screen.h>

#include <string>

namespace ui {

class QnxScreenForeignWindow {
public:
    enum GpuBackend {
        kGpuBackendEgl = 0,
        kGpuBackendSkiaCpu = 1
    };

    QnxScreenForeignWindow();
    ~QnxScreenForeignWindow();

    // Creates a SCREEN_CHILD_WINDOW attached to BB10_WINDOW_GROUP / BB10_WINDOW_ID
    // when available; otherwise creates a top-level application window fallback.
    bool Initialize(screen_context_t context,
                    int width,
                    int height,
                    bool preferGpu);

    bool Resize(int width, int height);
    void SetVisible(bool visible);
    void SetSuspended(bool suspended);

    // Switches from SCREEN_USAGE_OPENGL_ES2 to SCREEN_USAGE_WRITE|SCREEN_USAGE_NATIVE
    // when EGL 1.4 / GLES 2.0 initialization or texture limits fail on Adreno 225.
    bool FallbackToSoftwareRaster();

    void Destroy();

    screen_window_t window() const { return window_; }
    bool is_attached() const { return attached_; }
    GpuBackend backend() const { return backend_; }
    const char* backend_name() const {
        return backend_ == kGpuBackendEgl ? "egl" : "skia_cpu";
    }
    int width() const { return width_; }
    int height() const { return height_; }

private:
    bool ConfigureWindowBuffers(int width, int height, bool useGpu);

    screen_context_t context_;
    screen_window_t window_;
    std::string group_name_;
    std::string window_id_;
    int width_;
    int height_;
    bool attached_;
    bool visible_;
    GpuBackend backend_;
};

}  // namespace ui

#endif  // UI_OZONE_PLATFORM_QNX_SCREEN_QNX_SCREEN_FOREIGN_WINDOW_H_
