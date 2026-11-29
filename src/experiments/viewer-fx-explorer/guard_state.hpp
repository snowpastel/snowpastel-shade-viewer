#pragma once
#include "opengl/opengl_impl_state_block.hpp"
#include <vector>
#include <array>
#include <cstdlib>
namespace state_probe {
// Wrap the host boundary. Do not alter the upstream state_block ABI/layout.
class state_block {
    reshade::opengl::device_impl *device;
    reshade::opengl::state_block native;
    std::vector<std::array<GLint,6>> images;
    struct binding { GLint name; GLint64 start,size; };
    std::vector<binding> ssbo,atomic;
    GLint ssbo_general=0,atomic_general=0,dispatch=0;
    bool enabled=false;
public:
    explicit state_block(reshade::opengl::device_impl *d):device(d),native(d) {}
    void capture() {
        native.capture();
        enabled=std::getenv("SNOWPASTEL_STATE_GUARD")!=nullptr;
        if (!enabled) return;
        const auto &g=device->_dispatch_table;
        GLint n=0;g.GetIntegerv(GL_MAX_IMAGE_UNITS,&n);images.resize(n);
        const GLenum fields[]={GL_IMAGE_BINDING_NAME,GL_IMAGE_BINDING_LEVEL,GL_IMAGE_BINDING_LAYERED,GL_IMAGE_BINDING_LAYER,GL_IMAGE_BINDING_ACCESS,GL_IMAGE_BINDING_FORMAT};
        for(GLuint i=0;i<images.size();++i) for(unsigned f=0;f<6;++f) g.GetIntegeri_v(fields[f],i,&images[i][f]);
        const auto buffers=[&](std::vector<binding> &v,GLenum max,GLenum name,GLenum start,GLenum size) {
            GLint count=0;g.GetIntegerv(max,&count);v.resize(count);
            for(GLuint i=0;i<v.size();++i) {g.GetIntegeri_v(name,i,&v[i].name);g.GetInteger64i_v(start,i,&v[i].start);g.GetInteger64i_v(size,i,&v[i].size);}
        };
        buffers(ssbo,GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS,GL_SHADER_STORAGE_BUFFER_BINDING,GL_SHADER_STORAGE_BUFFER_START,GL_SHADER_STORAGE_BUFFER_SIZE);
        buffers(atomic,GL_MAX_ATOMIC_COUNTER_BUFFER_BINDINGS,GL_ATOMIC_COUNTER_BUFFER_BINDING,GL_ATOMIC_COUNTER_BUFFER_START,GL_ATOMIC_COUNTER_BUFFER_SIZE);
        g.GetIntegerv(GL_SHADER_STORAGE_BUFFER_BINDING,&ssbo_general);g.GetIntegerv(GL_ATOMIC_COUNTER_BUFFER_BINDING,&atomic_general);
        g.GetIntegerv(GL_DISPATCH_INDIRECT_BUFFER_BINDING,&dispatch);
    }
    void apply() const {
        native.apply();if(!enabled) return;
        const auto &g=device->_dispatch_table;
        for(GLuint i=0;i<images.size();++i) {const auto &a=images[i];g.BindImageTexture(i,a[0],a[1],a[2],a[3],a[4],a[5]);}
        const auto buffers=[&](const std::vector<binding> &v,GLenum target,GLint general) {
            for(GLuint i=0;i<v.size();++i) {
                const auto &b=v[i];
                if(!b.name || !b.size) g.BindBufferBase(target,i,b.name);
                else g.BindBufferRange(target,i,b.name,b.start,b.size);
            }
            g.BindBuffer(target,general);
        };
        buffers(ssbo,GL_SHADER_STORAGE_BUFFER,ssbo_general);buffers(atomic,GL_ATOMIC_COUNTER_BUFFER,atomic_general);
        g.BindBuffer(GL_DISPATCH_INDIRECT_BUFFER,dispatch);
    }
};
}
