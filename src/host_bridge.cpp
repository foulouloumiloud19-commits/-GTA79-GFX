#include <EGL/egl.h>
#include <dlfcn.h>
#include <cstring>
#include <cmath>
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
   const char* required[] = {"_Z17BuildVertexSourcej","_Z16BuildPixelSourcej","_Z22emu_CustomShaderCreatePKcS0_","_Z19emu_CustomShaderSetPv","_Z19emu_GetCustomShaderv","_Z23emu_CustomShaderUniformPvjiPf","_ZN10CCullZones9CamNoRainEv","_ZN10CCullZones12PlayerNoRainEv","_ZN5CGame25CanSeeOutSideFromCurrAreaEv","_Z18UseAdvancedShadowsi","_ZN11CWaterLevel11RenderWaterEv","gGameState","_Z22emu_CustomShaderDeletePv","_ZN11CWaterLevel14PreRenderWaterEv","_ZN8CMirrors17RenderReflectionsEv","_ZN8CCoronas17RenderReflectionsEv","_ZN8CWeather17RenderRainStreaksEv","_ZN8CWeather8WetRoadsE","_ZN8CCoronas19RenderSunReflectionEv","_Z23emu_BindAltRenderTargetv","_Z24emu_FlushAltRenderTargetv","_Z26emu_BindShadowRenderTargetv","_Z23emu_ResolveShadowTargetf","_Z13emu_SetEnvMapPvfi","_ZN9CRenderer23ConstructReflectionListEv"};
   unsigned resolved=0;
   for(const char* name:required) {
    if(dlsym(game,name)) ++resolved;
    else __android_log_print(ANDROID_LOG_WARN,"GTA80","Missing host interface: %s",name);
   }
   __android_log_print(ANDROID_LOG_INFO,"GTA80","Host graphics ABI: %u/%u interfaces resolved",resolved,static_cast<unsigned>(sizeof(required)/sizeof(required[0])));
   roadReported=true;
  }
  // Read-only runtime state probe; no unverified shader activation.
  static thread_local int lastState=-2147483647;
  const void* state=dlsym(game,"gGameState");
  if(state) {
   int current;
   std::memcpy(&current,state,sizeof(current));
   if(current!=lastState) {
    __android_log_print(ANDROID_LOG_INFO,"GTA79_GFX","gGameState=%d",current);
    lastState=current;
   }
  }
  const void* rain=dlsym(game,"_ZN8CWeather4RainE");
  const void* wet=dlsym(game,"_ZN8CWeather8WetRoadsE");
  if(rain && wet) {
   float r,w;
   std::memcpy(&r,rain,sizeof(r));
   std::memcpy(&w,wet,sizeof(w));
   // Synchronize weather only. Swap is also called for menus and interiors.
   // Never draw a fullscreen rain overlay without a validated world render pass.
   // Read-only area and cull-zone queries; never modify native weather.
   using Query = bool (*)();
   auto outside = reinterpret_cast<Query>(dlsym(game,"_ZN5CGame25CanSeeOutSideFromCurrAreaEv"));
   auto cameraDry = reinterpret_cast<Query>(dlsym(game,"_ZN10CCullZones9CamNoRainEv"));
   auto playerDry = reinterpret_cast<Query>(dlsym(game,"_ZN10CCullZones12PlayerNoRainEv"));
   if(std::isfinite(r) && std::isfinite(w)) {
    // Fail closed if the area interface is unavailable.
    const bool outdoor = outside && outside();
    const bool rainAllowed = outdoor && cameraDry && playerDry && !cameraDry() && !playerDry();
    gfx_sync_host_weather(rainAllowed ? r : 0.0f, outdoor ? w : 0.0f);
   }
  }
  dlclose(game);
 }
 return host.swap(display,surface);
}
