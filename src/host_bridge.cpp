#include <EGL/egl.h>
#include <dlfcn.h>
#include <cstring>
extern "C" int gfx_sync_host_weather(float,float);
namespace {
using Swap = EGLBoolean (*)(EGLDisplay,EGLSurface);
struct Host {
 void* original = dlopen("libGFX_original.so",RTLD_NOW|RTLD_LOCAL);
 Swap swap = original ? reinterpret_cast<Swap>(dlsym(original,"gfxSwapBuffers")) : nullptr;
};
}
extern "C" __attribute__((visibility("default"))) EGLBoolean gfxSwapBuffers(EGLDisplay display,EGLSurface surface) {
 static Host host;
 if(!host.swap) return eglSwapBuffers(display,surface);
 void* game=dlopen("libGame.so",RTLD_NOW|RTLD_NOLOAD);
 if(game) {
  const void* rain=dlsym(game,"_ZN8CWeather4RainE");
  const void* wet=dlsym(game,"_ZN8CWeather8WetRoadsE");
  if(rain && wet) {
   float r,w;
   std::memcpy(&r,rain,sizeof(r));
   std::memcpy(&w,wet,sizeof(w));
   gfx_sync_host_weather(r,w);
  }
  dlclose(game);
 }
 return host.swap(display,surface);
}
