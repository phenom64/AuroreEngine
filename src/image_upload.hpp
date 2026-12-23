#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <stdexcept>

#include <algorithm>
#include <utility>
#include <vector>

namespace auroreengine::detail {
// The size an image is shown at when its longer edge is capped at edge
// (0 keeps it as it is). Never returns a zero dimension.
inline std::pair<std::size_t,std::size_t> fit_edge(std::size_t width,std::size_t height,std::size_t edge) {
    if(!edge||(width<=edge&&height<=edge))return {width,height};
    if(width>=height)return {edge,std::max<std::size_t>(1,(height*edge+width/2)/width)};
    return {std::max<std::size_t>(1,(width*edge+height/2)/height),edge};
}
// Area-averaging RGBA8 downscale (each output pixel is the mean of the
// source pixels it covers), for loads that cap the texture's size.
inline std::vector<std::uint8_t> downscale_rgba(std::span<const std::uint8_t> source,std::size_t width,
    std::size_t height,std::size_t pitch,std::size_t out_width,std::size_t out_height) {
    if(!out_width||!out_height||out_width>width||out_height>height)
        throw std::invalid_argument("RGBA downscale target must be non-empty and no larger than the source");
    if(source.size()<(height-1)*pitch+width*4)throw std::invalid_argument("RGBA downscale source is truncated");
    std::vector<std::uint8_t> out(out_width*out_height*4);
    for(std::size_t oy=0;oy<out_height;++oy) {
        const std::size_t y0=oy*height/out_height,y1=std::max(y0+1,(oy+1)*height/out_height);
        for(std::size_t ox=0;ox<out_width;++ox) {
            const std::size_t x0=ox*width/out_width,x1=std::max(x0+1,(ox+1)*width/out_width);
            std::uint64_t sum[4]{};
            for(std::size_t y=y0;y<y1;++y) {
                const auto* row=source.data()+y*pitch;
                for(std::size_t x=x0;x<x1;++x)for(int c=0;c<4;++c)sum[c]+=row[x*4+c];
            }
            const auto count=static_cast<std::uint64_t>((y1-y0)*(x1-x0));
            for(int c=0;c<4;++c)out[(oy*out_width+ox)*4+c]=static_cast<std::uint8_t>((sum[c]+count/2)/count);
        }
    }
    return out;
}
inline constexpr std::size_t maximum_texture_upload_bytes=128ULL*1024*1024;
struct RgbaUploadLayout {
    std::size_t width{},height{},row_bytes{},pitch{},bytes{},source_bytes{};
};
inline RgbaUploadLayout rgba_upload_layout(std::size_t width,std::size_t height,
    std::size_t pitch,std::size_t available) {
    if(!width||!height||width>std::numeric_limits<std::size_t>::max()/4)
        throw std::invalid_argument("RGBA image dimensions are zero or overflow the row size");
    const auto row=width*4;
    if(pitch<row)throw std::invalid_argument("RGBA image pitch is shorter than a row");
    if(row>maximum_texture_upload_bytes||height>maximum_texture_upload_bytes/row)
        throw std::length_error("Native texture upload exceeds the 128 MiB limit; reduce the source image dimensions");
    if(height-1>(std::numeric_limits<std::size_t>::max()-row)/pitch)
        throw std::invalid_argument("RGBA image pitch and height overflow the source size");
    const auto required=(height-1)*pitch+row;
    if(available<required)throw std::invalid_argument("RGBA image source does not contain every row");
    return {width,height,row,pitch,row*height,required};
}
inline void pack_rgba_rows(std::span<std::uint8_t> destination,
    std::span<const std::uint8_t> source,const RgbaUploadLayout& layout) {
    // Revalidate the supplied layout so even internal callers cannot forge
    // arithmetic or source bounds when forwarding a decoded surface.
    const auto checked=rgba_upload_layout(layout.width,layout.height,layout.pitch,source.size());
    if(destination.size()<checked.bytes)throw std::invalid_argument("RGBA upload destination is too small");
    for(std::size_t y=0;y<checked.height;++y)
        std::memcpy(destination.data()+y*checked.row_bytes,source.data()+y*checked.pitch,checked.row_bytes);
}
}
