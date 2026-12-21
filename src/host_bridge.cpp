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

#include <GLES2/gl2.h>
#include <link.h>
#include <sys/mman.h>
#include <unistd.h>
#include <cstdint>
#include <cstdio>
namespace {
using RoadFn=void(*)();
using ElementsFn=void(*)(GLenum,GLsizei,GLenum,const void*);
using ArraysFn=void(*)(GLenum,GLint,GLsizei);
RoadFn roadOriginal=nullptr;
ElementsFn elementsOriginal=nullptr;
ArraysFn arraysOriginal=nullptr;
thread_local float roadWet=0;
float (*wetValue)()=gfx_current_wetness;
using AreaQuery=bool(*)();
AreaQuery outsideQuery=nullptr, cameraDryQuery=nullptr, playerDryQuery=nullptr;
struct WetBlend {
 bool active=false;
 GLboolean enabled=GL_FALSE;
 GLint src=0,dst=0,srcA=0,dstA=0,eq=0,eqA=0;
 GLfloat color[4]={};
 WetBlend() {
  if(roadWet<=0.02f || glIsEnabled(GL_BLEND)) return;
  enabled=glIsEnabled(GL_BLEND);
  glGetIntegerv(GL_BLEND_SRC_RGB,&src); glGetIntegerv(GL_BLEND_DST_RGB,&dst);
  glGetIntegerv(GL_BLEND_SRC_ALPHA,&srcA); glGetIntegerv(GL_BLEND_DST_ALPHA,&dstA);
  glGetIntegerv(GL_BLEND_EQUATION_RGB,&eq); glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&eqA);
  glGetFloatv(GL_BLEND_COLOR,color);
  float k=1.0f-0.28f*roadWet;
  glEnable(GL_BLEND); glBlendColor(k,k,k,1);
  glBlendEquationSeparate(GL_FUNC_ADD,GL_FUNC_ADD);
  glBlendFuncSeparate(GL_CONSTANT_COLOR,GL_ZERO,GL_ONE,GL_ZERO);
  active=true;
 }
 ~WetBlend() {
  if(!active) return;
  glBlendFuncSeparate(src,dst,srcA,dstA); glBlendEquationSeparate(eq,eqA);
  glBlendColor(color[0],color[1],color[2],color[3]);
  if(!enabled) glDisable(GL_BLEND);
 }
};
void roadDrawElements(GLenum m,GLsizei n,GLenum t,const void* p) { WetBlend b; elementsOriginal(m,n,t,p); }
void roadDrawArrays(GLenum m,GLint first,GLsizei n) { WetBlend b; arraysOriginal(m,first,n); }
void roadPass() {
 float old=roadWet; roadWet=0;
 if(outsideQuery && cameraDryQuery && playerDryQuery && outsideQuery() && !cameraDryQuery() && !playerDryQuery()) {
  float w=wetValue(); if(std::isfinite(w)) roadWet=w<0?0:w>1?1:w;
 }
 roadOriginal(); roadWet=old;
}
template<class F> bool replaceSlot(uintptr_t address,F expected,F replacement,F& original) {
 auto slot=reinterpret_cast<F*>(address);
 if(*slot!=expected || !expected) return false;
 long page=sysconf(_SC_PAGESIZE); if(page<=0) return false;
 int prot=0; FILE* maps=std::fopen("/proc/self/maps","r"); if(!maps) return false;
 char line[512], perms[5]; unsigned long lo,hi;
 while(std::fgets(line,sizeof(line),maps)) { if(std::sscanf(line,"%lx-%lx %4s",&lo,&hi,perms)==3 && address>=lo && address+sizeof(F)<=hi) { prot=(perms[0]=='r'?PROT_READ:0)|(perms[1]=='w'?PROT_WRITE:0)|(perms[2]=='x'?PROT_EXEC:0); break; } }
 std::fclose(maps); if(!(prot&PROT_READ) || (prot&PROT_EXEC)) return false;
 auto base=address & ~static_cast<uintptr_t>(page-1);
 if(mprotect(reinterpret_cast<void*>(base),page,PROT_READ|PROT_WRITE)!=0) return false;
 original=expected;
 __atomic_store_n(slot,replacement,__ATOMIC_RELEASE);
 if(mprotect(reinterpret_cast<void*>(base),page,prot)!=0)
  __android_log_print(ANDROID_LOG_WARN,"GTA79","GOT protection restore failed");
 return true;
}
void installRoadBlend(void* game) {
 static bool attempted=false; if(attempted) return; attempted=true;
 auto road=reinterpret_cast<RoadFn>(dlsym(game,"_ZN9CRenderer11RenderRoadsEv"));
 Dl_info info{}; if(!road || !dladdr(reinterpret_cast<void*>(road),&info)) return;
 auto base=reinterpret_cast<uintptr_t>(info.dli_fbase);
 if(reinterpret_cast<uintptr_t>(road)-base!=0x497654) return;
 outsideQuery=reinterpret_cast<AreaQuery>(dlsym(game,"_ZN5CGame25CanSeeOutSideFromCurrAreaEv"));
 cameraDryQuery=reinterpret_cast<AreaQuery>(dlsym(game,"_ZN10CCullZones9CamNoRainEv"));
 playerDryQuery=reinterpret_cast<AreaQuery>(dlsym(game,"_ZN10CCullZones12PlayerNoRainEv"));
 auto e=reinterpret_cast<ElementsFn>(dlsym(game,"glDrawElements"));
 auto a=reinterpret_cast<ArraysFn>(dlsym(game,"glDrawArrays"));
 if(!e || !a || !outsideQuery || !cameraDryQuery || !playerDryQuery) return;
 if(!replaceSlot(base+0x838288,e,&roadDrawElements,elementsOriginal)) return;
 if(!replaceSlot(base+0x838290,a,&roadDrawArrays,arraysOriginal)) return;
 bool ok=replaceSlot(base+0x82ff30,road,&roadPass,roadOriginal);
 __android_log_print(ANDROID_LOG_INFO,"GTA79","Native road wet blend: %s",ok?"installed":"rejected");
}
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
 if(eglGetCurrentContext()==EGL_NO_CONTEXT || eglGetCurrentDisplay()!=display || eglGetCurrentSurface(EGL_DRAW)!=surface) return host.swap(display,surface);
 void* game=dlopen("libGame.so",RTLD_NOW|RTLD_NOLOAD);
 if(game) {
  installRoadBlend(game);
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
