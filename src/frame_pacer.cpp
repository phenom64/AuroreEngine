/* SPDX-License-Identifier: MPL-2.0 */
#include "frame_pacer.hpp"
#include <thread>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace auroreengine::detail {
namespace {
using clock = std::chrono::steady_clock;

#if defined(_WIN32)
// High-resolution waitable timers (Windows 10 1803+) wake within ~0.5 ms
// regardless of the process timer resolution.
struct Timer {
    HANDLE handle = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    ~Timer() { if(handle) CloseHandle(handle); }
    Timer() = default;
    Timer(const Timer&) = delete;
    Timer& operator=(const Timer&) = delete;
};
constexpr auto kSpin = std::chrono::microseconds(600);

bool coarse_wait(clock::duration span) {
    thread_local Timer timer;
    if(!timer.handle) return false;
    LARGE_INTEGER due{};
    due.QuadPart = -std::chrono::duration_cast<std::chrono::duration<long long, std::ratio<1, 10'000'000>>>(span).count();
    if(!SetWaitableTimerEx(timer.handle, &due, 0, nullptr, nullptr, nullptr, 0)) return false;
    return WaitForSingleObject(timer.handle, INFINITE) == WAIT_OBJECT_0;
}
#else
constexpr auto kSpin = std::chrono::microseconds(1000);

bool coarse_wait(clock::duration span) {
    std::this_thread::sleep_for(span);
    return true;
}
#endif
}

void sleep_until_precise(clock::time_point target) {
    // Block for all but the last stretch, then yield until the deadline.
    if(const auto ahead = target - clock::now(); ahead > kSpin)
        if(!coarse_wait(ahead - kSpin)) std::this_thread::sleep_until(target - kSpin);
    while(clock::now() < target) std::this_thread::yield();
}
}
