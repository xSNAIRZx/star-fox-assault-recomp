#include "display_options.h"
#include "../recomp.h"

#include <atomic>

namespace {
// The render thread sets the aspect; recompiled visibility checks run on the guest.
std::atomic<float> g_cull_scale_x{1.0f};
}

void gx::display_set_guest_aspect(DisplayAspect aspect) {
    g_cull_scale_x.store(display_projection_x(aspect), std::memory_order_relaxed);
}

extern "C" double gcn_scale_cull_x(double distance) {
    const float scale = g_cull_scale_x.load(std::memory_order_relaxed);
    return scale == 1.0f ? distance : distance * scale;
}
