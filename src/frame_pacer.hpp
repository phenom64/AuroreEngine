/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <chrono>
#include <vulkan/vulkan_core.h>
namespace auroreengine::detail {
// True when the frame limiter has work to do. FIFO and FIFO-relaxed already
// pace presentation at the display's refresh, so a cap at or above it only
// adds a sleep that drifts against vsync (57-58 FPS judder on a 60 Hz panel).
inline bool frame_limit_needed(double fps_limit, VkPresentModeKHR mode, int refresh_hz) {
    if(fps_limit <= 0.0) return false;
    const bool vsync = mode == VK_PRESENT_MODE_FIFO_KHR || mode == VK_PRESENT_MODE_FIFO_RELAXED_KHR;
    return !(vsync && refresh_hz > 0 && fps_limit >= static_cast<double>(refresh_hz) - 1.0);
}

// Where the next limited frame is due: one frame after the last, unless the
// loop has fallen more than a frame behind, in which case pacing restarts
// from now instead of rushing frames to catch up.
inline std::chrono::steady_clock::time_point next_frame_due(std::chrono::steady_clock::time_point due,
        std::chrono::steady_clock::time_point now, std::chrono::steady_clock::duration frame) {
    return now - due < frame ? due : now;
}

// Sleeps until `target` to within a fraction of a millisecond. Plain sleeps
// round up to the OS timer tick (15.6 ms on Windows unless something has
// raised it, and Windows 11 lowers it again for background windows), which
// turns a 30 FPS cap into ~21 FPS.
void sleep_until_precise(std::chrono::steady_clock::time_point target);
}
