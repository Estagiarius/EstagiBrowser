// Copyright 2026 EstagiBrowser Contributors.
// Use of this source code is governed by a BSD-style license compatible with Chromium.

#include "ui/ozone/platform/qnx_screen/qnx_screen_foreign_window.h"

#include <cstdlib>
#include <cstring>

namespace ui {

QnxScreenForeignWindow::QnxScreenForeignWindow()
    : context_(nullptr),
      window_(nullptr),
      width_(720),
      height_(556),
      attached_(false),
      visible_(true),
      backend_(kGpuBackendEgl) {}

QnxScreenForeignWindow::~QnxScreenForeignWindow() {
    Destroy();
}

bool QnxScreenForeignWindow::Initialize(screen_context_t context,
                                        int width,
                                        int height,
                                        bool preferGpu) {
    Destroy();
    context_ = context;
    if (!context_) return false;

    const char* env_group = std::getenv("BB10_WINDOW_GROUP");
    const char* env_id = std::getenv("BB10_WINDOW_ID");
    group_name_ = (env_group && env_group[0]) ? env_group : "";
    window_id_ = (env_id && env_id[0]) ? env_id : "estagibrowser_viewport";

    int win_type = group_name_.empty() ? SCREEN_APPLICATION_WINDOW : SCREEN_CHILD_WINDOW;
    if (screen_create_window_type(&window_, context_, win_type) != 0) {
        window_ = nullptr;
        return false;
    }

    if (!group_name_.empty()) {
        if (screen_join_window_group(window_, group_name_.c_str()) != 0) {
            Destroy();
            return false;
        }
        screen_set_window_property_cv(window_, SCREEN_PROPERTY_ID_STRING,
                                      static_cast<int>(window_id_.size()),
                                      window_id_.c_str());
        // Place child window directly under Cascades ForeignWindowControl chroma punch-through.
        int zorder = -1;
        screen_set_window_property_iv(window_, SCREEN_PROPERTY_ZORDER, &zorder);
        attached_ = true;
    } else {
        attached_ = false;
    }

    int sensitivity = SCREEN_SENSITIVITY_ALWAYS;
    screen_set_window_property_iv(window_, SCREEN_PROPERTY_SENSITIVITY, &sensitivity);

    int format = SCREEN_FORMAT_RGBX8888;
    screen_set_window_property_iv(window_, SCREEN_PROPERTY_FORMAT, &format);

    width_ = width > 0 ? width : 720;
    height_ = height > 0 ? height : 556;

    if (preferGpu) {
        if (ConfigureWindowBuffers(width_, height_, true)) {
            backend_ = kGpuBackendEgl;
            return true;
        }
    }

    if (!ConfigureWindowBuffers(width_, height_, false)) {
        Destroy();
        return false;
    }
    backend_ = kGpuBackendSkiaCpu;
    return true;
}

bool QnxScreenForeignWindow::ConfigureWindowBuffers(int width, int height, bool useGpu) {
    if (!window_) return false;

    int usage = useGpu ? (SCREEN_USAGE_OPENGL_ES2 | SCREEN_USAGE_ROTATION)
                       : (SCREEN_USAGE_WRITE | SCREEN_USAGE_NATIVE);
    if (screen_set_window_property_iv(window_, SCREEN_PROPERTY_USAGE, &usage) != 0) {
        return false;
    }

    int size[2] = {width, height};
    screen_set_window_property_iv(window_, SCREEN_PROPERTY_SIZE, size);
    screen_set_window_property_iv(window_, SCREEN_PROPERTY_SOURCE_SIZE, size);
    screen_set_window_property_iv(window_, SCREEN_PROPERTY_BUFFER_SIZE, size);

    int nbufs = useGpu ? 2 : 1;
    if (screen_create_window_buffers(window_, nbufs) != 0) {
        return false;
    }
    return true;
}

bool QnxScreenForeignWindow::Resize(int width, int height) {
    if (!window_ || width <= 0 || height <= 0) return false;
    width_ = width;
    height_ = height;
    int size[2] = {width_, height_};
    screen_set_window_property_iv(window_, SCREEN_PROPERTY_SIZE, size);
    screen_set_window_property_iv(window_, SCREEN_PROPERTY_SOURCE_SIZE, size);
    screen_set_window_property_iv(window_, SCREEN_PROPERTY_BUFFER_SIZE, size);
    screen_flush_context(context_, 0);
    return true;
}

void QnxScreenForeignWindow::SetVisible(bool visible) {
    visible_ = visible;
    if (!window_) return;
    int val = visible ? 1 : 0;
    screen_set_window_property_iv(window_, SCREEN_PROPERTY_VISIBLE, &val);
    screen_flush_context(context_, 0);
}

void QnxScreenForeignWindow::SetSuspended(bool suspended) {
    if (!window_) return;
    int idle = suspended ? 1 : 0;
    screen_set_window_property_iv(window_, SCREEN_PROPERTY_IDLE_MODE, &idle);
    if (suspended) {
        SetVisible(false);
    } else {
        SetVisible(visible_);
    }
}

bool QnxScreenForeignWindow::FallbackToSoftwareRaster() {
    if (!window_) return false;
    if (backend_ == kGpuBackendSkiaCpu) return true;
    screen_destroy_window_buffers(window_);
    if (!ConfigureWindowBuffers(width_, height_, false)) {
        return false;
    }
    backend_ = kGpuBackendSkiaCpu;
    return true;
}

void QnxScreenForeignWindow::Destroy() {
    if (window_) {
        screen_destroy_window(window_);
        window_ = nullptr;
    }
    attached_ = false;
}

}  // namespace ui
