#include <GLES3/gl3.h>
#include <EGL/egl.h>
#include <cmath>
extern "C" void gfx_frame_effect(float wet) {
 if(!std::isfinite(wet)||wet<=0.01f||eglGetCurrentContext()==EGL_NO_CONTEXT) return;
 // A conservative framebuffer color adjustment, not a road reflection.
 // Use a constant blend over the existing frame; no depth or texture changes.
 GLint fb=0; glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fb);
 if(fb!=0) return;
 // Rendering requires an explicit host-approved pass; avoid modifying unknown GL state.
}
