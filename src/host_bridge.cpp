#include <EGL/egl.h>
#include <dlfcn.h>
#include <cstring>
#include <android/log.h>
extern "C" const char* gfx_wet_fragment_shader();
extern "C" float gfx_current_wetness();
extern "C" void gfx_frame_effect(float,float);
extern "C" int gfx_sync_host_weather(float,float);
namespace {
using Swap = EGLBoolean (*)(EGLDisplay,EGLSurface);
struct Host {
 void* original = [](){ void* p=dlopen("libOFX.so",RTLD_NOW|RTLD_LOCAL); return p ? p : dlopen("libGFX_original.so",RTLD_NOW|RTLD_LOCAL); }();
 Swap swap = original ? reinterpret_cast<Swap>(dlsym(original,"gfxSwapBuffers")) : nullptr;
};
}
extern "C" __attribute__((visibility("default"))) EGLBoolean gfxSwapBuffers(EGLDisplay display,EGLSurface surface) {
 static Host host;
 static thread_local bool reported=false;
 if(!reported && host.swap) {
  const char* shader=gfx_wet_fragment_shader();
  __android_log_print(ANDROID_LOG_INFO,"GTA79","Bridge active; wet shader source %s",shader && *shader ? "available" : "missing");
  reported=true;
 }
 if(!host.swap) return EGL_FALSE;
 if(eglGetCurrentDisplay()!=display || eglGetCurrentSurface(EGL_DRAW)!=surface) return host.swap(display,surface);
 void* game=dlopen("libGame.so",RTLD_NOW|RTLD_NOLOAD);
 if(game) {
  static thread_local bool roadReported=false;
  if(!roadReported) {
   void* roads=dlsym(game,"_ZN9CRenderer11RenderRoadsEv");
   void* shaderBuilder=dlsym(game,"_ZN8RQShader11BuildSourceEjPPKcS2_");
   __android_log_print(ANDROID_LOG_INFO,"GTA80","Road renderer symbol: %s; shader builder symbol: %s",roads?"resolved":"missing",shaderBuilder?"resolved":"missing");
   roadReported=true;
  }
  const void* rain=dlsym(game,"_ZN8CWeather4RainE");
  const void* wet=dlsym(game,"_ZN8CWeather8WetRoadsE");
  if(rain && wet) {
   float r,w;
   std::memcpy(&r,rain,sizeof(r));
   std::memcpy(&w,wet,sizeof(w));
   // Synchronize weather only. Swap is also called for menus and interiors.
   // Never draw a fullscreen rain overlay without a validated world render pass.
   gfx_sync_host_weather(r,w);
  }
  dlclose(game);
 }
 return host.swap(display,surface);
}
