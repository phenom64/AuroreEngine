/* SPDX-License-Identifier: MPL-2.0 */
#include "../../src/swapchain_policy.hpp"
#include "../../src/frame_pacer.hpp"
#include <iostream>
int main() {
    using auroreengine::detail::choose_composite_alpha;
    for(unsigned mask=1;mask<16;++mask) {
        const auto selected=choose_composite_alpha(mask);
        if(!(selected&mask))return 1;
        if((mask&VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)&&selected!=VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)return 2;
    }
    if(choose_composite_alpha(VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR)!=VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR)return 3;
    if(choose_composite_alpha(VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR)!=VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR)return 4;
    if(choose_composite_alpha(VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR)!=VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR)return 5;
    try {choose_composite_alpha(0);return 6;}catch(const std::runtime_error&){}
    using auroreengine::detail::frame_limit_needed;
    if(frame_limit_needed(60,VK_PRESENT_MODE_FIFO_RELAXED_KHR,60))return 7;
    if(frame_limit_needed(60,VK_PRESENT_MODE_FIFO_KHR,59))return 8;
    if(!frame_limit_needed(30,VK_PRESENT_MODE_FIFO_KHR,60))return 9;
    if(!frame_limit_needed(60,VK_PRESENT_MODE_FIFO_KHR,120))return 10;
    if(!frame_limit_needed(60,VK_PRESENT_MODE_IMMEDIATE_KHR,60))return 11;
    if(!frame_limit_needed(60,VK_PRESENT_MODE_MAILBOX_KHR,60))return 12;
    if(!frame_limit_needed(60,VK_PRESENT_MODE_FIFO_KHR,0))return 13;
    if(frame_limit_needed(0,VK_PRESENT_MODE_IMMEDIATE_KHR,60))return 14;
    using auroreengine::detail::next_frame_due;
    using clock=std::chrono::steady_clock;
    const auto t0=clock::time_point{}+std::chrono::seconds(10);
    const auto frame=std::chrono::duration_cast<clock::duration>(std::chrono::milliseconds(33));
    if(next_frame_due(t0,t0-std::chrono::milliseconds(5),frame)!=t0)return 15;
    if(next_frame_due(t0,t0+std::chrono::milliseconds(5),frame)!=t0)return 16;
    if(next_frame_due(t0,t0+std::chrono::milliseconds(50),frame)!=t0+std::chrono::milliseconds(50))return 17;
    std::cout<<"Swapchain composite-alpha capabilities and frame pacing passed\n";
}
