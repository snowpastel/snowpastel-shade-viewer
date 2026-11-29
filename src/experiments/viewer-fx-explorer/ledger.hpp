#pragma once
#include <map>
#include <mutex>
#include <cstdint>
#include <algorithm>
namespace lifecycle_probe {
inline std::mutex mutex;
inline std::map<uint64_t,uint64_t> resources;
inline std::map<uint64_t,const void *> owners;
inline uint64_t bytes=0, peak=0, made=0, freed=0, denied=0, budget=~uint64_t(0);
inline uint64_t estimate(const reshade::api::resource_desc &d) {
    using namespace reshade;
    if (d.type==api::resource_type::buffer) return d.buffer.size;
    uint64_t total=0;
    uint32_t w=d.texture.width,h=d.texture.height,z=d.texture.depth_or_layers;
    unsigned levels=d.texture.levels;
    if (!levels) { levels=1; for (unsigned n=std::max(w,h);n>1;n>>=1) ++levels; }
    for (unsigned i=0;i<levels;++i) {
        total+=uint64_t(api::format_slice_pitch(d.texture.format,api::format_row_pitch(d.texture.format,w),h))*z*std::max(1u,unsigned(d.texture.samples));
        w=std::max(1u,w/2);h=std::max(1u,h/2);
        if(d.type==api::resource_type::texture_3d) z=std::max(1u,z/2);
    }
    return total;
}
inline bool admit(uint64_t size) {
    std::lock_guard<std::mutex> lock(mutex);
    if (bytes>budget || size>budget-bytes) { ++denied; return false; }
    return true;
}
inline void add(uint64_t handle,uint64_t size,const void *owner) {
    std::lock_guard<std::mutex> lock(mutex);
    resources[handle]=size;owners[handle]=owner;bytes+=size;++made;peak=std::max(peak,bytes);
}
inline void remove(uint64_t handle) {
    std::lock_guard<std::mutex> lock(mutex);
    auto it=resources.find(handle);if(it==resources.end()) return;
    bytes-=it->second;owners.erase(handle);resources.erase(it);++freed;
}
}
