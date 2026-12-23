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

#include <GLES3/gl3.h>
#include <link.h>
#include <sys/mman.h>
#include <unistd.h>
#include <cstdint>
#include <cstdio>
#include <chrono>
#include <string>
#include <cstdarg>
#include <cerrno>
#include <atomic>
#include <regex>
#include <mutex>
#include <vector>
#include <algorithm>
namespace {
void runtimeLog(const char* fmt, ...) {
 char line[512]; va_list args; va_start(args,fmt);
 std::vsnprintf(line,sizeof(line),fmt,args); va_end(args);
 __android_log_print(ANDROID_LOG_INFO,"GTA93","%s",line);
 const char* paths[]={"/sdcard/Android/data/com.chahal.gtaww/files/GTA93_RUNTIME_LOG.txt","/data/user/0/com.chahal.gtaww/files/GTA93_RUNTIME_LOG.txt"};
 for(const char* path:paths) {
  FILE* f=std::fopen(path,"a"); if(!f) continue;
  std::fprintf(f,"%s\n",line); std::fclose(f); return;
 }
}
std::atomic<unsigned> roadCalls{0}, drawCalls{0}, shaderCalls{0}, shaderChanged{0}, uniformHits{0};
using RoadFn=void(*)();
using ElementsFn=void(*)(GLenum,GLsizei,GLenum,const void*);
using ArraysFn=void(*)(GLenum,GLint,GLsizei);
RoadFn roadOriginal=nullptr;
ElementsFn elementsOriginal=nullptr;
ArraysFn arraysOriginal=nullptr;
thread_local float roadWet=0, roadRain=0;
thread_local bool inRoad=false;
std::atomic<unsigned> queuedRanges{0}, queuedDraws{0}, sceneCaptures{0}, sceneBindings{0}, wetUniformDraws{0}, queueFlushes{0};
using QueueCommand=void(*)(char**); using QueueFlush=void(*)(void*);
QueueCommand indexedCommand=nullptr, arraysCommand=nullptr; QueueFlush flushOriginal=nullptr;
void** queueGlobal=nullptr; void* hookedQueue=nullptr;
struct RoadRange { uintptr_t lo,hi; float wet,rain; }; std::mutex rangeMutex; std::vector<RoadRange> ranges;
uintptr_t queueCursor(void* q,size_t offset){uintptr_t v=0;if(q)std::memcpy(&v,static_cast<char*>(q)+offset,sizeof(v));return v & UINT64_C(0x00ffffffffffffff);}
void queueFlush(void* q){flushOriginal(q);if(q==hookedQueue){std::lock_guard<std::mutex> lock(rangeMutex);ranges.clear();++queueFlushes;}}
void runRoadCommand(char** p,QueueCommand original){float ow=roadWet,orr=roadRain;bool os=inRoad; if(!os && p && *p){uintptr_t address=reinterpret_cast<uintptr_t>(*p) & UINT64_C(0x00ffffffffffffff);std::lock_guard<std::mutex> lock(rangeMutex);for(auto it=ranges.begin();it!=ranges.end();){if(address>=it->hi){++it;continue;}if(address>=it->lo && address<it->hi){roadWet=it->wet;roadRain=it->rain;inRoad=true;++queuedDraws;break;}++it;}} original(p);roadWet=ow;roadRain=orr;inRoad=os;}
void indexedQueued(char** p){runRoadCommand(p,indexedCommand);}
void arraysQueued(char** p){runRoadCommand(p,arraysCommand);}
thread_local GLuint sceneTex=0, depthTex=0;
thread_local bool depthReady=false;
thread_local GLfloat frameVP[16]={}, captureVP[16]={};
thread_local bool frameVPReady=false;
std::atomic<unsigned> depthCopies{0};
thread_local EGLContext sceneContext=EGL_NO_CONTEXT;
thread_local int sceneW=0,sceneH=0;
thread_local bool sceneReady=false;
struct FboObservation { GLint id=0, viewport[4]={}, samples=0, read=0, program=0; unsigned draws=0,road=0,first=0,last=0; };
thread_local std::vector<FboObservation> observedFbos;
thread_local unsigned fboSequence=0;
void observeFramebuffer(){
 static thread_local unsigned sample=0; if((++sample & 127u)!=0)return;
 GLint id=0,v[4]={},read=0,program=0,samples=0;
 glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&id);glGetIntegerv(GL_VIEWPORT,v);
 glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);glGetIntegerv(GL_CURRENT_PROGRAM,&program);glGetIntegerv(GL_SAMPLES,&samples);
 unsigned seq=++fboSequence;
 for(auto &o:observedFbos)if(o.id==id && o.viewport[2]==v[2] && o.viewport[3]==v[3] && o.read==read){++o.draws;o.road+=inRoad;o.last=seq;return;}
 if(observedFbos.size()<64){FboObservation o;o.id=id;std::memcpy(o.viewport,v,sizeof(v));o.draws=1;o.road=inRoad;o.read=read;o.program=program;o.samples=samples;o.first=o.last=seq;observedFbos.push_back(o);}
}
void reportProgram(GLint p){
 if(p<=0||!glIsProgram(p))return;
 static thread_local std::vector<GLint> seen; if(std::find(seen.begin(),seen.end(),p)!=seen.end()||seen.size()>=128)return;seen.push_back(p);
 GLint linked=0,uniforms=0,attrs=0;glGetProgramiv(p,GL_LINK_STATUS,&linked);if(!linked)return;
 glGetProgramiv(p,GL_ACTIVE_UNIFORMS,&uniforms);glGetProgramiv(p,GL_ACTIVE_ATTRIBUTES,&attrs);
 runtimeLog("PROGRAM %d uniforms=%d attributes=%d",p,uniforms,attrs);
 for(GLint i=0;i<uniforms&&i<128;++i){GLchar name[256]={};GLsizei len=0;GLint size=0;GLenum type=0;glGetActiveUniform(p,i,sizeof(name),&len,&size,&type,name);runtimeLog("UNIFORM program=%d name=%s type=0x%x size=%d location=%d",p,name,type,size,glGetUniformLocation(p,name));}
 for(GLint i=0;i<attrs&&i<64;++i){GLchar name[256]={};GLsizei len=0;GLint size=0;GLenum type=0;glGetActiveAttrib(p,i,sizeof(name),&len,&size,&type,name);runtimeLog("ATTRIBUTE program=%d name=%s type=0x%x size=%d location=%d",p,name,type,size,glGetAttribLocation(p,name));}
}
void reportFramebuffers(){
 static thread_local auto next=std::chrono::steady_clock::now();
 auto now=std::chrono::steady_clock::now();if(now<next)return;next=now+std::chrono::seconds(10);
 GLint previous=0,draw=0;glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&previous);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
 runtimeLog("FBO report swap draw=%d read=%d context=%p",draw,previous,eglGetCurrentContext());
 for(const auto &o:observedFbos){
 reportProgram(o.program);
 GLint kind=0,name=0,depth=0,depthName=0,stencil=0,level=0,rbW=0,rbH=0,rbFormat=0,rbSamples=0;GLenum status=0;
 if(o.id==0){glBindFramebuffer(GL_READ_FRAMEBUFFER,0);status=glCheckFramebufferStatus(GL_READ_FRAMEBUFFER);}
 else if(glIsFramebuffer(o.id)){
 glBindFramebuffer(GL_READ_FRAMEBUFFER,o.id);status=glCheckFramebufferStatus(GL_READ_FRAMEBUFFER);
 if(status==GL_FRAMEBUFFER_COMPLETE){
 glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&kind);
 if(kind!=GL_NONE)glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&name);
 if(kind==GL_TEXTURE)glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL,&level);
 if(kind==GL_RENDERBUFFER){GLint old=0;glGetIntegerv(GL_RENDERBUFFER_BINDING,&old);glBindRenderbuffer(GL_RENDERBUFFER,name);glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_WIDTH,&rbW);glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_HEIGHT,&rbH);glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_INTERNAL_FORMAT,&rbFormat);glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_SAMPLES,&rbSamples);glBindRenderbuffer(GL_RENDERBUFFER,old);}
 glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&depth);
 if(depth!=GL_NONE)glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&depthName);
 glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&stencil);
 }}
 runtimeLog("FBO id=%d read=%d viewport=%dx%d draws=%u road=%u first=%u last=%u program=%d samples=%d status=0x%x colorType=0x%x color=%d level=%d depthType=0x%x depth=%d stencil=0x%x rb=%dx%d format=0x%x rbSamples=%d",o.id,o.read,o.viewport[2],o.viewport[3],o.draws,o.road,o.first,o.last,o.program,o.samples,status,kind,name,level,depth,depthName,stencil,rbW,rbH,rbFormat,rbSamples);
 }
 glBindFramebuffer(GL_READ_FRAMEBUFFER,previous);observedFbos.clear();fboSequence=0;
}
void captureScene(EGLSurface surface) {
 EGLContext ctx=eglGetCurrentContext(); if(ctx==EGL_NO_CONTEXT)return;
 static thread_local GLuint copyFbo=0;
 if(ctx!=sceneContext){sceneContext=ctx;sceneTex=0;depthTex=0;depthReady=false;frameVPReady=false;copyFbo=0;sceneReady=false;sceneW=sceneH=0;}
 EGLint sw=0,sh=0; auto d=eglGetCurrentDisplay(); if(!eglQuerySurface(d,surface,EGL_WIDTH,&sw)||!eglQuerySurface(d,surface,EGL_HEIGHT,&sh))return;
 GLint readFb=0,drawFb=0,tex=0,v[4]={},samples=0;
 glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&readFb);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&drawFb);glGetIntegerv(GL_VIEWPORT,v);glGetIntegerv(GL_SAMPLES,&samples);
 int w=drawFb?v[2]:sw,h=drawFb?v[3]:sh;
 if(w<sw/2||h<sh/2||samples>0){sceneReady=false;return;}
 static thread_local auto next=std::chrono::steady_clock::now();auto now=std::chrono::steady_clock::now();if(now<next)return;next=now+std::chrono::milliseconds(33);
 sceneReady=false;depthReady=false;glGetIntegerv(GL_TEXTURE_BINDING_2D,&tex);
 GLboolean scissor=glIsEnabled(GL_SCISSOR_TEST);
 if(!sceneTex)glGenTextures(1,&sceneTex);
 if(!copyFbo)glGenFramebuffers(1,&copyFbo);
 if(sceneTex&&copyFbo){
 glBindTexture(GL_TEXTURE_2D,sceneTex);
 if(w!=sceneW||h!=sceneH){glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);}
 glBindFramebuffer(GL_READ_FRAMEBUFFER,drawFb);
 GLint oldReadBuffer=0;glGetIntegerv(GL_READ_BUFFER,&oldReadBuffer);
 glReadBuffer(drawFb?GL_COLOR_ATTACHMENT0:GL_BACK);
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,copyFbo);
 glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,sceneTex,0);
 GLenum target=GL_COLOR_ATTACHMENT0;glDrawBuffers(1,&target);
 if(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE&&glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE){
 if(scissor)glDisable(GL_SCISSOR_TEST);
 glBlitFramebuffer(drawFb?v[0]:0,drawFb?v[1]:0,(drawFb?v[0]:0)+w,(drawFb?v[1]:0)+h,0,0,w,h,GL_COLOR_BUFFER_BIT,GL_NEAREST);
 GLenum error=glGetError();if(error==GL_NO_ERROR){sceneW=w;sceneH=h;sceneReady=true;++sceneCaptures;}else{sceneW=sceneH=0;runtimeLog("scene blit error=%x",error);}
 if(sceneReady && drawFb && frameVPReady){
 GLint kind=0,name=0,fmt=0,oldRb=0,rw=0,rh=0;
 glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&kind);
 if(kind==GL_RENDERBUFFER){
 glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&name);
 glGetIntegerv(GL_RENDERBUFFER_BINDING,&oldRb);glBindRenderbuffer(GL_RENDERBUFFER,name);
 glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_INTERNAL_FORMAT,&fmt);
 glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_WIDTH,&rw);glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_HEIGHT,&rh);glBindRenderbuffer(GL_RENDERBUFFER,oldRb);
 GLenum format=GL_DEPTH_COMPONENT,ty=GL_UNSIGNED_INT;
 if(fmt==GL_DEPTH_COMPONENT16)ty=GL_UNSIGNED_SHORT;
 if(fmt==GL_DEPTH_COMPONENT32F)ty=GL_FLOAT;
 if(fmt==GL_DEPTH24_STENCIL8){format=GL_DEPTH_STENCIL;ty=GL_UNSIGNED_INT_24_8;}
 if((fmt==GL_DEPTH_COMPONENT16||fmt==GL_DEPTH_COMPONENT24||fmt==GL_DEPTH_COMPONENT32F||fmt==GL_DEPTH24_STENCIL8)&&rw==w&&rh==h&&v[0]==0&&v[1]==0){
 static thread_local int dw=0,dh=0,df=0;
 if(!depthTex){glGenTextures(1,&depthTex);dw=dh=df=0;}
 glBindTexture(GL_TEXTURE_2D,depthTex);
 if(dw!=w||dh!=h||df!=fmt){glTexImage2D(GL_TEXTURE_2D,0,fmt,w,h,0,format,ty,nullptr);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);dw=w;dh=h;df=fmt;}
 glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depthTex,0);
 if(glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE){
 glBlitFramebuffer(0,0,w,h,0,0,w,h,GL_DEPTH_BUFFER_BIT,GL_NEAREST);
 if(glGetError()==GL_NO_ERROR){depthReady=true;std::memcpy(captureVP,frameVP,sizeof(frameVP));unsigned n=++depthCopies;if(n==1||n%120==0)runtimeLog("SSR depth copies=%u format=%x",n,fmt);}
 }
 glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,0,0);
 }
 }
 }
 if(scissor)glEnable(GL_SCISSOR_TEST);
 }
 glReadBuffer(static_cast<GLenum>(oldReadBuffer));
 }
 glBindFramebuffer(GL_DRAW_FRAMEBUFFER,drawFb);glBindFramebuffer(GL_READ_FRAMEBUFFER,readFb);glBindTexture(GL_TEXTURE_2D,tex);
}
struct SceneBinding {
 GLint active=0,old=0,oldDepth=0;bool bound=false;
 SceneBinding(){
 if(!inRoad||roadWet<=0.02f||!sceneReady||!depthReady||eglGetCurrentContext()!=sceneContext)return;
 GLint p=0,units=0;glGetIntegerv(GL_CURRENT_PROGRAM,&p);if(!p)return;
 GLint loc=glGetUniformLocation(p,"gtaScene"),dep=glGetUniformLocation(p,"gtaDepth"),mat=glGetUniformLocation(p,"gtaCaptureVP");if(loc<0||dep<0||mat<0)return;
 glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS,&units);if(units<8)return;
 GLint count=0;glGetProgramiv(p,GL_ACTIVE_UNIFORMS,&count);
 for(GLint i=0;i<count;++i){GLchar name[256];GLsizei len=0;GLint size=0;GLenum type=0;glGetActiveUniform(p,i,sizeof(name),&len,&size,&type,name);
 if(type==GL_SAMPLER_2D||type==GL_SAMPLER_CUBE){if(!std::strcmp(name,"gtaScene")||!std::strcmp(name,"gtaDepth"))continue;if(size!=1)return;GLint l=glGetUniformLocation(p,name),v=0;if(l>=0){glGetUniformiv(p,l,&v);if(v==6||v==7)return;}}
 else if(type==GL_SAMPLER_3D||type==GL_SAMPLER_2D_ARRAY||type==GL_SAMPLER_2D_SHADOW)return;}
 glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glActiveTexture(GL_TEXTURE6);glGetIntegerv(GL_TEXTURE_BINDING_2D,&oldDepth);glBindTexture(GL_TEXTURE_2D,depthTex);glUniform1i(dep,6);
 glActiveTexture(GL_TEXTURE7);glGetIntegerv(GL_TEXTURE_BINDING_2D,&old);glBindTexture(GL_TEXTURE_2D,sceneTex);glUniform1i(loc,7);glUniformMatrix4fv(mat,1,GL_FALSE,captureVP);
 GLint z=glGetUniformLocation(p,"gtaSceneSize");if(z>=0)glUniform2f(z,sceneW,sceneH);GLint a=glGetUniformLocation(p,"gtaSceneOn");if(a>=0)glUniform1f(a,1);bound=true;++sceneBindings;}
 ~SceneBinding(){if(!bound)return;glActiveTexture(GL_TEXTURE7);glBindTexture(GL_TEXTURE_2D,old);glActiveTexture(GL_TEXTURE6);glBindTexture(GL_TEXTURE_2D,oldDepth);glActiveTexture(active);}
};
const float* nativeWet=nullptr;
const float* nativeRain=nullptr;
std::atomic<unsigned> wetDraws{0}, uvShaders{0};
using SourceFn=void(*)(GLuint,GLsizei,const GLchar* const*,const GLint*);
SourceFn sourceOriginal=nullptr;
void dumpShader(GLuint shader,GLint type,GLsizei count,const GLchar* const* strings,const GLint* lengths){
 static std::atomic<unsigned> dumped{0};if(count<=0||!strings||dumped.fetch_add(1)>=256)return;
 const char* paths[]={"/sdcard/Android/data/com.chahal.gtaww/files/GTA93_SHADERS.txt","/data/user/0/com.chahal.gtaww/files/GTA93_SHADERS.txt"};
 for(auto path:paths){FILE* f=std::fopen(path,"a");if(!f)continue;std::fprintf(f,"\n=== shader %u type 0x%x context %p ===\n",shader,type,eglGetCurrentContext());size_t budget=65536;for(GLsizei j=0;j<count&&budget;++j){if(!strings[j])continue;size_t n=lengths&&lengths[j]>=0?static_cast<size_t>(lengths[j]):std::strlen(strings[j]);if(n>budget)n=budget;std::fwrite(strings[j],1,n,f);budget-=n;}std::fprintf(f,"\n=== end ===\n");std::fclose(f);break;}
}
void wetSource(GLuint shader,GLsizei count,const GLchar* const* strings,const GLint* lengths) {
 ++shaderCalls; if(!sourceOriginal) return;
 GLint type=0; glGetShaderiv(shader,GL_SHADER_TYPE,&type); dumpShader(shader,type,count,strings,lengths);
 if(type==GL_VERTEX_SHADER && count>0 && strings){static std::atomic<unsigned> vertexReports{0};if(vertexReports.fetch_add(1)<64){std::string v;for(GLsizei i=0;i<count;++i)if(strings[i]){if(lengths&&lengths[i]>=0)v.append(strings[i],lengths[i]);else v+=strings[i];}runtimeLog("vertex shader=%u WorldPos=%d WorldNormal=%d ObjMatrix=%d ViewMatrix=%d",shader,v.find("WorldPos")!=std::string::npos,v.find("WorldNormal")!=std::string::npos,v.find("ObjMatrix")!=std::string::npos,v.find("ViewMatrix")!=std::string::npos);}}
 if(type!=GL_FRAGMENT_SHADER || count<=0 || !strings) { sourceOriginal(shader,count,strings,lengths); return; }
 std::string s;
 for(GLsizei i=0;i<count;++i) { if(!strings[i]) { sourceOriginal(shader,count,strings,lengths); return; } if(lengths && lengths[i]>=0) s.append(strings[i],static_cast<size_t>(lengths[i])); else s+=strings[i]; }
 if(s.find("gl_FragColor")==std::string::npos || s.find("#version 300")!=std::string::npos || s.find("gl_FragData")!=std::string::npos) { sourceOriginal(shader,count,strings,lengths); return; }
 auto pos=s.find("main"); if(pos==std::string::npos || s.find("main",pos+4)!=std::string::npos) { sourceOriginal(shader,count,strings,lengths); return; }
 s.replace(pos,4,"gtaOriginalMain");
 // Prefer a declared texture-coordinate varying; never assume a world position ABI.
 std::regex uvPattern(R"(varying\s+(?:(?:lowp|mediump|highp)\s+)?vec2\s+([A-Za-z_][A-Za-z_0-9]*)\s*;)");
 std::string uv;
 for(std::sregex_iterator it(s.begin(),s.end(),uvPattern),last;it!=last;++it) {
  std::string name=(*it)[1].str(), lower=name;
  for(char& c:lower) if(c>='A'&&c<='Z') c+=32;
  if(lower.find("tex")!=std::string::npos || lower.find("uv")!=std::string::npos) { uv=name; break; }
 }
 if(!uv.empty()) ++uvShaders;
 static std::atomic<unsigned> sourceReports{0}; if(sourceReports.fetch_add(1)<64){runtimeLog("shader id=%u UV=%s WorldPos=%d WorldNormal=%d ObjMatrix=%d ViewMatrix=%d",shader,uv.c_str(),s.find("WorldPos")!=std::string::npos,s.find("WorldNormal")!=std::string::npos,s.find("ObjMatrix")!=std::string::npos,s.find("ViewMatrix")!=std::string::npos);}
 s+="\nuniform mediump float gtaWet;\nuniform mediump float gtaTime;\nuniform mediump float gtaRain;\nuniform sampler2D gtaScene;\nuniform highp sampler2D gtaDepth;\nuniform highp mat4 gtaCaptureVP;\nuniform highp vec2 gtaSceneSize;\nuniform mediump float gtaSceneOn;\nuniform highp mat4 gtaInvVP;\nuniform highp vec4 gtaBasin;\nuniform highp vec4 gtaViewport;\nuniform mediump float gtaWorldOn;\nmediump float gtaPool(highp vec3 w,highp vec4 c,highp vec4 a){highp vec2 d=w.xy-c.xy;if(abs(d.x)>3.0||abs(d.y)>3.0||abs(w.z-c.z)>0.25)return 0.0;highp vec2 q=vec2(dot(d,a.zw),dot(d,vec2(-a.w,a.z)))/a.xy;return (1.0-smoothstep(0.75,1.0,length(q)+0.06*sin(q.x*13.0+q.y*9.0)))*(1.0-smoothstep(c.w,c.w+0.05,abs(w.z-c.z)));}\nvoid main(){ gtaOriginalMain(); if(gtaWet>0.02){";
 if(!uv.empty()) {
  s+="highp vec3 world=vec3(0.0); highp vec2 p="+uv+"*vec2(0.48,0.22); if(gtaWorldOn>0.5){highp vec2 ndc=(gl_FragCoord.xy-gtaViewport.xy)/gtaViewport.zw*2.0-1.0; highp vec4 wp=gtaInvVP*vec4(ndc,gl_FragCoord.z*2.0-1.0,1.0); if(abs(wp.w)>0.00001){world=wp.xyz/wp.w;p=world.xy/vec2(20.0,12.0);}} highp vec2 cell=floor(p); highp vec2 f=fract(p); highp float seed=fract(sin(dot(cell,vec2(127.1,311.7)))*43758.5453); highp vec2 center=vec2(0.30+0.40*seed,0.40+0.20*fract(seed*17.37)); highp vec2 d=(f-center)/vec2(0.34,0.16); highp float edge=length(d)+0.10*sin(f.x*23.0+f.y*17.0)+0.06*sin(f.y*41.0); mediump float puddle=(1.0-smoothstep(0.75,1.0,edge))*step(0.64,seed)*smoothstep(0.15,0.75,gtaWet); if(gtaWorldOn>0.5){mediump float procedural=puddle;puddle=0.0;puddle=max(puddle,gtaPool(world,vec4(-2716.500000,43.000000,3.260460,0.067664),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(-1821.000000,420.500000,15.774280,0.064476),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(-1760.500000,363.500000,6.804630,0.150000),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(-1679.000000,483.500000,32.619040,0.070518),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(-1634.250000,-491.750000,5.180820,0.059642),vec4(1.290570,0.500000,0.316224,0.948685)));puddle=max(puddle,gtaPool(world,vec4(-1632.750000,-488.000000,5.152870,0.059642),vec4(1.059020,0.500000,0.447212,0.894428)));puddle=max(puddle,gtaPool(world,vec4(-1631.250000,-484.500000,5.154740,0.059642),vec4(1.059020,0.500000,0.447212,0.894428)));puddle=max(puddle,gtaPool(world,vec4(-1629.750000,-481.000000,5.156610,0.059642),vec4(1.059020,0.500000,0.447212,0.894428)));puddle=max(puddle,gtaPool(world,vec4(-1628.500000,-478.000000,5.158480,0.059642),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(-395.000000,-829.750000,45.595680,0.044113),vec4(1.059020,0.500000,0.894427,-0.447214)));puddle=max(puddle,gtaPool(world,vec4(44.250000,-646.250000,1.702350,0.049082),vec4(1.000000,0.500000,0.707107,-0.707107)));puddle=max(puddle,gtaPool(world,vec4(296.500000,-1574.750000,31.417140,0.049622),vec4(1.059020,0.500000,0.894427,0.447214)));puddle=max(puddle,gtaPool(world,vec4(326.000000,-1517.500000,31.880600,0.045607),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(348.000000,-830.000000,9.532270,0.071367),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(401.500000,-1240.500000,50.426340,0.056580),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(534.500000,50.000000,18.930450,0.073257),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(827.500000,-1028.500000,23.841040,0.047709),vec4(1.207110,0.500000,0.707107,0.707107)));puddle=max(puddle,gtaPool(world,vec4(836.500000,-1040.000000,23.810360,0.037857),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(965.000000,-952.500000,38.966930,0.036232),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(917.500000,-176.500000,9.268660,0.032749),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(1250.500000,-412.500000,1.422250,0.036074),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(1762.000000,-950.000000,43.907990,0.057369),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(1706.500000,-465.000000,32.079870,0.032448),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(1743.000000,1628.000000,7.184140,0.145757),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(1912.500000,37.500000,33.263390,0.065453),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(2072.500000,1033.000000,9.374330,0.046656),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(puddle,gtaPool(world,vec4(2557.500000,1013.500000,9.680150,0.030850),vec4(0.750000,0.750000,1.000000,0.000000)));puddle=max(procedural,puddle*smoothstep(0.15,0.75,gtaWet));} highp vec2 q=fract(p*vec2(5.0,10.0))-0.5; highp float age=fract(gtaTime*0.8+fract(sin(dot(floor(p*vec2(5.0,10.0)),vec2(12.9,78.2)))*437.1)); mediump float ring=(1.0-smoothstep(0.008,0.025,abs(length(q)-age*0.42)))*(1.0-age); gl_FragColor.rgb*=1.0-0.12*gtaWet; gl_FragColor.rgb=mix(gl_FragColor.rgb,gl_FragColor.rgb*0.68+vec3(0.035,0.045,0.055),puddle*0.82); if(gtaSceneOn>0.5 && gtaWorldOn>0.5 && puddle>0.015){ highp vec2 nd=(gl_FragCoord.xy-gtaViewport.xy)/gtaViewport.zw*2.0-1.0; highp vec4 nearP=gtaInvVP*vec4(nd,-1.0,1.0); highp vec3 incident=normalize(world-nearP.xyz/nearP.w); highp vec3 normal=normalize(vec3(ring*gtaRain*0.009,ring*gtaRain*0.006,1.0)); highp vec3 ray=reflect(incident,normal); highp float prev=0.0; highp float lastT=0.0; bool validPrev=false; for(int i=0;i<24;i++){ highp float k=float(i); highp float t=0.12+0.18*k+0.025*k*k; highp vec4 clip=gtaCaptureVP*vec4(world+normal*0.045+ray*t,1.0); if(clip.w<=0.0)break; highp vec3 proj=clip.xyz/clip.w*0.5+0.5; if(proj.x<=0.0||proj.x>=1.0||proj.y<=0.0||proj.y>=1.0||proj.z<=0.0||proj.z>=1.0)break; highp float depth=texture2D(gtaDepth,proj.xy).r; highp float delta=proj.z-depth; if(validPrev&&prev<0.0&&delta>=0.0&&depth<0.9999){ highp float lo=lastT; highp float hi=t; highp vec3 hit=proj; highp float err=delta; for(int j=0;j<5;j++){ highp float mid=(lo+hi)*0.5; highp vec4 cp=gtaCaptureVP*vec4(world+normal*0.045+ray*mid,1.0); highp vec3 pp=cp.xyz/cp.w*0.5+0.5; highp float dd=pp.z-texture2D(gtaDepth,pp.xy).r; if(dd>=0.0){hi=mid;hit=pp;err=dd;}else{lo=mid;} } if(err<0.003&&hi>0.18){ highp float fresnel=0.04+0.96*pow(1.0-clamp(dot(-incident,normal),0.0,1.0),5.0); highp float edgeFade=smoothstep(0.0,0.06,min(min(hit.x,1.0-hit.x),min(hit.y,1.0-hit.y))); highp float confidence=(1.0-smoothstep(0.0005,0.003,err))*edgeFade*(1.0-smoothstep(12.0,18.0,hi)); highp vec3 reflected=texture2D(gtaScene,hit.xy).rgb; gl_FragColor.rgb=mix(gl_FragColor.rgb,reflected,clamp(puddle*(0.48+0.48*fresnel)*confidence,0.0,0.92)); break;} } prev=delta;lastT=t;validPrev=depth<0.9999; } } gl_FragColor.rgb+=vec3(0.035,0.045,0.055)*ring*puddle*gtaRain;";
 } else {
  s+="gl_FragColor.rgb*=1.0-0.08*gtaWet;";
 }
 s+="}}\n";
 ++shaderChanged; const GLchar* src=s.c_str(); sourceOriginal(shader,1,&src,nullptr);
}
bool invertMatrix(const GLfloat* m,GLfloat* out){
 double a[4][8]={};for(int i=0;i<4;++i){for(int j=0;j<4;++j)a[i][j]=m[j*4+i];a[i][i+4]=1;}
 for(int i=0;i<4;++i){int p=i;for(int j=i+1;j<4;++j)if(std::fabs(a[j][i])>std::fabs(a[p][i]))p=j;if(std::fabs(a[p][i])<1e-10)return false;for(int k=0;k<8;++k)std::swap(a[p][k],a[i][k]);double d=a[i][i];for(int k=0;k<8;++k)a[i][k]/=d;for(int j=0;j<4;++j)if(j!=i){d=a[j][i];for(int k=0;k<8;++k)a[j][k]-=d*a[i][k];}}
 for(int i=0;i<4;++i)for(int j=0;j<4;++j)out[j*4+i]=static_cast<float>(a[i][j+4]);return true;
}
std::mutex basinMutex;
struct Basin {float x=0,y=0,z=0,depth=0;};
Basin basin;
void worldUniforms(GLint p){
 GLint bl=glGetUniformLocation(p,"gtaBasin");if(bl>=0){std::lock_guard<std::mutex> lock(basinMutex);glUniform4f(bl,basin.x,basin.y,basin.z,basin.depth);}

 GLint on=glGetUniformLocation(p,"gtaWorldOn");if(on<0)return;glUniform1f(on,0);if(!inRoad||roadWet<=0.02f)return;
 GLint v=glGetUniformLocation(p,"ViewMatrix"),q=glGetUniformLocation(p,"ProjMatrix"),iv=glGetUniformLocation(p,"gtaInvVP"),vp=glGetUniformLocation(p,"gtaViewport");if(v<0||q<0||iv<0||vp<0)return;
 GLfloat a[16],b[16],m[16]={},inv[16];glGetUniformfv(p,v,a);glGetUniformfv(p,q,b);
 for(int c=0;c<4;++c)for(int r=0;r<4;++r)for(int k=0;k<4;++k)m[c*4+r]+=b[k*4+r]*a[c*4+k];
 static thread_local GLfloat cachedM[16]={},cachedInv[16]={};static thread_local bool cached=false;if(!cached||std::memcmp(cachedM,m,sizeof(m))!=0){if(!invertMatrix(m,cachedInv))return;std::memcpy(cachedM,m,sizeof(m));cached=true;}std::memcpy(inv,cachedInv,sizeof(inv));std::memcpy(frameVP,m,sizeof(m));frameVPReady=true;GLint rect[4];glGetIntegerv(GL_VIEWPORT,rect);if(rect[2]<=0||rect[3]<=0)return;
 glUniformMatrix4fv(iv,1,GL_FALSE,inv);glUniform4f(vp,rect[0],rect[1],rect[2],rect[3]);glUniform1f(on,1);
}
void wetUniforms() {
 GLint p=0; glGetIntegerv(GL_CURRENT_PROGRAM,&p); if(p<=0) return;
 GLint w=glGetUniformLocation(p,"gtaWet"); if(w<0) return;
 worldUniforms(p); ++uniformHits; if(roadWet>0.02f)++wetUniformDraws; glUniform1f(w,roadWet); GLint on=glGetUniformLocation(p,"gtaSceneOn");if(on>=0)glUniform1f(on,0);
 static auto start=std::chrono::steady_clock::now();
 GLint t=glGetUniformLocation(p,"gtaTime"); if(t>=0) glUniform1f(t,std::chrono::duration<float>(std::chrono::steady_clock::now()-start).count());
 GLint r=glGetUniformLocation(p,"gtaRain"); if(r>=0) glUniform1f(r,roadRain);
}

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
  float k=1.0f-0.05f*roadWet;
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
void roadDrawElements(GLenum m,GLsizei n,GLenum t,const void* p) { ++drawCalls; observeFramebuffer(); if(inRoad && roadWet>0.02f) ++wetDraws; wetUniforms(); SceneBinding scene; WetBlend b; elementsOriginal(m,n,t,p); }
void roadDrawArrays(GLenum m,GLint first,GLsizei n) { ++drawCalls; observeFramebuffer(); if(inRoad && roadWet>0.02f) ++wetDraws; wetUniforms(); SceneBinding scene; WetBlend b; arraysOriginal(m,first,n); }
void roadPass() {
 ++roadCalls; float old=roadWet, oldRain=roadRain; bool oldScope=inRoad; inRoad=true; roadWet=0; roadRain=0;
 if(outsideQuery && cameraDryQuery && playerDryQuery && outsideQuery() && !cameraDryQuery() && !playerDryQuery()) {
  float w=nativeWet?*nativeWet:wetValue(); if(std::isfinite(w)) roadWet=w<0?0:w>1?1:w;
  float r=nativeRain?*nativeRain:0; if(std::isfinite(r)) roadRain=r<0?0:r>1?1:r;
 }
 static thread_local float accumulated=0; static thread_local auto last=std::chrono::steady_clock::now();
 auto now=std::chrono::steady_clock::now(); float dt=std::fmin(0.25f,std::chrono::duration<float>(now-last).count()); last=now;
 float target=roadRain>0.08f?roadWet:0.0f; float rate=target>accumulated?0.025f:0.004f;
 accumulated+=std::fmax(-rate*dt,std::fmin(rate*dt,target-accumulated));
 roadWet=(outsideQuery && cameraDryQuery && playerDryQuery && outsideQuery() && !cameraDryQuery() && !playerDryQuery()) ? accumulated : 0.0f;
 void* q=queueGlobal?*queueGlobal:nullptr;
 uintptr_t begin=q==hookedQueue?queueCursor(q,0x448):0;
 unsigned generation=queueFlushes.load();
 roadOriginal();
 if(begin && roadWet>0.02f && q==*queueGlobal && generation==queueFlushes.load()){
  uintptr_t end=queueCursor(q,0x448), limit=queueCursor(q,0x428), start=queueCursor(q,0x420);
  if(begin>=start && end>begin && end<=limit && end-begin<16*1024*1024){
   std::lock_guard<std::mutex> lock(rangeMutex);
   if(ranges.size()<4096){ranges.push_back({begin,end,roadWet,roadRain});++queuedRanges;}
  }
 }
 roadWet=old; roadRain=oldRain; inRoad=oldScope;
}
template<class F> bool replaceSlot(uintptr_t address,F expected,F replacement,F& original) {
 const uintptr_t mappedAddress=address & UINT64_C(0x00ffffffffffffff);
 auto slot=reinterpret_cast<F*>(address);
 if(!expected) { runtimeLog("slot %p: missing expected symbol",reinterpret_cast<void*>(address)); return false; }
 long page=sysconf(_SC_PAGESIZE); if(page<=0) return false;
 int prot=0; FILE* maps=std::fopen("/proc/self/maps","r"); if(!maps) return false;
 char line[512], perms[5]; unsigned long lo,hi;
 while(std::fgets(line,sizeof(line),maps)) { if(std::sscanf(line,"%lx-%lx %4s",&lo,&hi,perms)==3 && mappedAddress>=lo && mappedAddress<=hi && sizeof(F)<=hi-mappedAddress) { prot=(perms[0]=='r'?PROT_READ:0)|(perms[1]=='w'?PROT_WRITE:0)|(perms[2]=='x'?PROT_EXEC:0); break; } }
 std::fclose(maps); if(!(prot&PROT_READ) || (prot&PROT_EXEC)) { runtimeLog("slot %p: invalid mapping",reinterpret_cast<void*>(address)); return false; }
 if(*slot!=expected) { runtimeLog("slot %p: pointer mismatch",reinterpret_cast<void*>(address)); return false; }
 auto base=mappedAddress & ~static_cast<uintptr_t>(page-1);
 if(mprotect(reinterpret_cast<void*>(base),page,PROT_READ|PROT_WRITE)!=0) { runtimeLog("slot protection failed errno=%d",errno); return false; }
 original=expected;
 __atomic_store_n(slot,replacement,__ATOMIC_RELEASE);
 if(mprotect(reinterpret_cast<void*>(base),page,prot)!=0)
  __android_log_print(ANDROID_LOG_WARN,"GTA79","GOT protection restore failed");
 runtimeLog("slot %p installed",reinterpret_cast<void*>(address)); return true;
}

// Native settings ABI verified from ARM64 instructions: index*40+16.
void enableNativeGraphics(void* game) {
 using Set=void(*)(int,int);
 auto set=reinterpret_cast<Set>(dlsym(game,"_ZN14MobileSettings3SetE13MobileSettingi"));
 auto settings=static_cast<unsigned char*>(dlsym(game,"_ZN14MobileSettings8settingsE"));
 auto shadow=static_cast<const uint32_t*>(dlsym(game,"_Z18UseAdvancedShadowsi"));
 auto mirror=static_cast<const uint32_t*>(dlsym(game,"_ZN8CMirrors17RenderReflectionsEv"));
 auto loaded=static_cast<const unsigned char*>(dlsym(game,"_ZN14MobileSettings6loadedE"));
 if(!set||!settings||!shadow||!mirror||!loaded||!*loaded) return;
 static bool checked=false, valid=false;
 if(!checked) {
  checked=true; Dl_info info{};
  const uint32_t expected[]={0xd0002648,0xf947cd08,0x52800509,0x9ba92008,0xb9001101,0xd65f03c0};
  valid=dladdr(reinterpret_cast<void*>(set),&info) &&
   reinterpret_cast<uintptr_t>(set)-reinterpret_cast<uintptr_t>(info.dli_fbase)==0x3572e4 &&
   reinterpret_cast<uintptr_t>(settings)-reinterpret_cast<uintptr_t>(info.dli_fbase)==0x88e270 &&
   reinterpret_cast<uintptr_t>(shadow)-reinterpret_cast<uintptr_t>(info.dli_fbase)==0x5c9d04 &&
   reinterpret_cast<uintptr_t>(mirror)-reinterpret_cast<uintptr_t>(info.dli_fbase)==0x5d619c &&
   std::memcmp(reinterpret_cast<const void*>(set),expected,sizeof(expected))==0 &&
   shadow[2]==0xb940d908 && shadow[3]==0x7100091f &&
   mirror[13]==0xb9412a68 && mirror[14]==0x7100091f;
  runtimeLog("Native graphics ABI: %s",valid?"verified":"rejected");
 }
 if(!valid) return;
 int sh=0,re=0; std::memcpy(&sh,settings+0xd8,4); std::memcpy(&re,settings+0x128,4);
 if(sh<0||sh>2||re<0||re>3) return;
 if(sh!=2||re<2) {
  if(sh!=2) set(5,2);
  if(re<2) set(7,2);
  int a=0,b=0; std::memcpy(&a,settings+0xd8,4); std::memcpy(&b,settings+0x128,4);
  runtimeLog("Native settings shadow=%d->%d reflection=%d->%d",sh,a,re,b);
 }
}

void installQueueBridge(void* game,uintptr_t base){
 queueGlobal=reinterpret_cast<void**>(dlsym(game,"renderQueue"));
 auto idx=reinterpret_cast<QueueCommand>(dlsym(game,"_Z24RQ_Command_rqDrawIndexedRPc"));
 auto arr=reinterpret_cast<QueueCommand>(dlsym(game,"_Z27RQ_Command_rqDrawNonIndexedRPc"));
 auto flush=reinterpret_cast<QueueFlush>(dlsym(game,"_ZN11RenderQueue5FlushEv"));
 if(!queueGlobal||!idx||!arr||!flush||!*queueGlobal)return;
 if(reinterpret_cast<uintptr_t>(idx)-base!=0x780e0c||reinterpret_cast<uintptr_t>(arr)-base!=0x7810a4||reinterpret_cast<uintptr_t>(flush)-base!=0x77da14||reinterpret_cast<uintptr_t>(queueGlobal)-base!=0xcfa5a0)return;
 auto q=reinterpret_cast<uintptr_t>(*queueGlobal);
 runtimeLog("RenderQueue tagged=%p mapped=%p",reinterpret_cast<void*>(q),reinterpret_cast<void*>(q & UINT64_C(0x00ffffffffffffff)));
 bool a=replaceSlot(q+0x70,idx,&indexedQueued,indexedCommand);
 bool b=replaceSlot(q+0x78,arr,&arraysQueued,arraysCommand);
 if(a&&b && replaceSlot(base+0x82a8c0,flush,&queueFlush,flushOriginal))hookedQueue=*queueGlobal;
 runtimeLog("RenderQueue road bridge: %s",hookedQueue?"installed":"rejected");
}
using ShadowFn=void(*)(bool);
ShadowFn staticShadowOriginal=nullptr,storedShadowOriginal=nullptr;
std::atomic<unsigned> staticShadowCalls{0},storedShadowCalls{0};
void staticShadowProbe(bool b){++staticShadowCalls;staticShadowOriginal(b);}
void storedShadowProbe(bool b){++storedShadowCalls;storedShadowOriginal(b);}
using BindFb=void(*)(GLenum,GLuint);
using AttachTex=void(*)(GLenum,GLenum,GLenum,GLuint,GLint);
using GroundFn=float(*)(float,float);
using PassFn=void(*)();
using ResolveFn=void(*)(float);
BindFb bindFbOriginal=nullptr;
AttachTex attachTexOriginal=nullptr;
GroundFn groundOriginal=nullptr;
PassFn altOriginal=nullptr,flushAltOriginal=nullptr,bindShadowOriginal=nullptr;
ResolveFn resolveShadowOriginal=nullptr;
std::atomic<unsigned> bindCount{0},attachCount{0},groundCount{0},altCount{0},flushAltCount{0},shadowBindCount{0},resolveCount{0};
bool sampleProbe(unsigned n){return n<=16 || n%1024==0;}
void bindFbProbe(GLenum t,GLuint f){bindFbOriginal(t,f);unsigned n=++bindCount;if(sampleProbe(n))runtimeLog("FBO bind n=%u target=%x id=%u context=%p",n,t,f,eglGetCurrentContext());}
void attachTexProbe(GLenum t,GLenum a,GLenum tt,GLuint tex,GLint level){attachTexOriginal(t,a,tt,tex,level);unsigned n=++attachCount;if(sampleProbe(n))runtimeLog("FBO attach n=%u target=%x attachment=%x texture=%u level=%d",n,t,a,tex,level);}
float groundProbe(float x,float y){float z=groundOriginal(x,y);unsigned n=++groundCount;if(sampleProbe(n))runtimeLog("ground n=%u x=%.3f y=%.3f z=%.3f",n,x,y,z);return z;}
void passTrace(const char* name,unsigned n){if(!sampleProbe(n)||eglGetCurrentContext()==EGL_NO_CONTEXT)return;GLint r=0,d=0;glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&r);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&d);runtimeLog("%s n=%u read=%d draw=%d",name,n,r,d);}
void altProbe(){unsigned n=++altCount;passTrace("alt bind before",n);altOriginal();passTrace("alt bind after",n);}
void flushAltProbe(){unsigned n=++flushAltCount;passTrace("alt flush before",n);flushAltOriginal();passTrace("alt flush after",n);}
void bindShadowProbe(){unsigned n=++shadowBindCount;passTrace("shadow bind before",n);bindShadowOriginal();passTrace("shadow bind after",n);}
void resolveShadowProbe(float f){unsigned n=++resolveCount;passTrace("shadow resolve before",n);resolveShadowOriginal(f);passTrace("shadow resolve after",n);}
using Ground3Fn=float(*)(float,float,float,bool*,void**);
Ground3Fn ground3Original=nullptr;
std::atomic<unsigned> ground3Count{0};
float ground3Probe(float x,float y,float z,bool* found,void** entity){
 float result=ground3Original(x,y,z,found,entity);
 unsigned n=++ground3Count;
 static thread_local auto next=std::chrono::steady_clock::now();
 auto now=std::chrono::steady_clock::now();
 if(found&&*found&&std::isfinite(result)&&nativeRain&&*nativeRain>0.08f&&now>=next){
 next=now+std::chrono::milliseconds(500);
 float rim=10000.0f;bool valid=true;
 const float offsets[8][2]={{2,0},{-2,0},{0,2},{0,-2},{4,0},{-4,0},{0,4},{0,-4}};
 for(const auto& o:offsets){bool ok=false;void* hit=nullptr;float h=ground3Original(x+o[0],y+o[1],result+1.5f,&ok,&hit);if(!ok||!std::isfinite(h)||std::fabs(h-result)>1.0f){valid=false;break;}rim=std::fmin(rim,h);}
 if(valid&&rim-result>0.03f){std::lock_guard<std::mutex> lock(basinMutex);basin={x,y,result,std::fmin(0.15f,rim-result)};runtimeLog("basin x=%.2f y=%.2f z=%.2f depth=%.3f",x,y,result,basin.depth);}
 }

 if(sampleProbe(n))runtimeLog("ground3 n=%u x=%.3f y=%.3f inputZ=%.3f groundZ=%.3f found=%d",n,x,y,z,result,found?int(*found):-1);
 return result;
}
void installShadowProbes(void* game,uintptr_t base){
 replaceSlot(base+0x82d208,reinterpret_cast<Ground3Fn>(dlsym(game,"_ZN6CWorld21FindGroundZFor3DCoordEfffPbPP7CEntity")),&ground3Probe,ground3Original);
 auto a=reinterpret_cast<ShadowFn>(dlsym(game,"_ZN8CShadows19RenderStaticShadowsEb"));
 auto b=reinterpret_cast<ShadowFn>(dlsym(game,"_ZN8CShadows19RenderStoredShadowsEb"));
 if(a)replaceSlot(base+0x82ff58,a,&staticShadowProbe,staticShadowOriginal);
 if(b)replaceSlot(base+0x82ff60,b,&storedShadowProbe,storedShadowOriginal);
 replaceSlot(base+0x8384b8,reinterpret_cast<BindFb>(dlsym(game,"glBindFramebuffer")),&bindFbProbe,bindFbOriginal);
 replaceSlot(base+0x8384c8,reinterpret_cast<AttachTex>(dlsym(game,"glFramebufferTexture2D")),&attachTexProbe,attachTexOriginal);
 replaceSlot(base+0x82c720,reinterpret_cast<GroundFn>(dlsym(game,"_ZN6CWorld19FindGroundZForCoordEff")),&groundProbe,groundOriginal);
 replaceSlot(base+0x837e58,reinterpret_cast<PassFn>(dlsym(game,"_Z23emu_BindAltRenderTargetv")),&altProbe,altOriginal);
 replaceSlot(base+0x830078,reinterpret_cast<PassFn>(dlsym(game,"_Z24emu_FlushAltRenderTargetv")),&flushAltProbe,flushAltOriginal);
 replaceSlot(base+0x830018,reinterpret_cast<PassFn>(dlsym(game,"_Z26emu_BindShadowRenderTargetv")),&bindShadowProbe,bindShadowOriginal);
 replaceSlot(base+0x830020,reinterpret_cast<ResolveFn>(dlsym(game,"_Z23emu_ResolveShadowTargetf")),&resolveShadowProbe,resolveShadowOriginal);
}
void auditNativeImports(void* game){
 struct Entry{const char* name;};
 const Entry entries[]={{"glBindFramebuffer"},{"glBlitFramebuffer"},{"glFramebufferTexture2D"},{"glFramebufferRenderbuffer"},{"glCopyTexImage2D"},{"glCopyTexSubImage2D"},{"_ZN6CWorld19FindGroundZForCoordEff"},{"_ZN6CWorld21FindGroundZFor3DCoordEfffPbPP7CEntity"}};
 for(const auto& e:entries){void* p=dlsym(game,e.name);runtimeLog("native audit %s address=%p",e.name,p);}
}
void installRoadBlend(void* game) {
 static bool attempted=false; if(attempted) return; attempted=true;
 auto road=reinterpret_cast<RoadFn>(dlsym(game,"_ZN9CRenderer11RenderRoadsEv"));
 Dl_info info{}; if(!road || !dladdr(reinterpret_cast<void*>(road),&info)) { runtimeLog("road symbol unavailable"); return; }
 auto base=reinterpret_cast<uintptr_t>(info.dli_fbase);
 if(reinterpret_cast<uintptr_t>(road)-base!=0x497654) { runtimeLog("road offset mismatch"); return; }
 nativeWet=static_cast<const float*>(dlsym(game,"_ZN8CWeather8WetRoadsE"));
 nativeRain=static_cast<const float*>(dlsym(game,"_ZN8CWeather4RainE"));
 outsideQuery=reinterpret_cast<AreaQuery>(dlsym(game,"_ZN5CGame25CanSeeOutSideFromCurrAreaEv"));
 cameraDryQuery=reinterpret_cast<AreaQuery>(dlsym(game,"_ZN10CCullZones9CamNoRainEv"));
 playerDryQuery=reinterpret_cast<AreaQuery>(dlsym(game,"_ZN10CCullZones12PlayerNoRainEv"));
 auto e=reinterpret_cast<ElementsFn>(dlsym(game,"glDrawElements"));
 auto a=reinterpret_cast<ArraysFn>(dlsym(game,"glDrawArrays"));
 if(!e || !a || !outsideQuery || !cameraDryQuery || !playerDryQuery) { runtimeLog("draw or area interface missing"); return; }
 if(!replaceSlot(base+0x838288,e,&roadDrawElements,elementsOriginal)) return;
 if(!replaceSlot(base+0x838290,a,&roadDrawArrays,arraysOriginal)) return;
 bool ok=replaceSlot(base+0x82ff30,road,&roadPass,roadOriginal);
 if(ok) {
  installQueueBridge(game,base);
  installShadowProbes(game,base);
  auditNativeImports(game);
  auto source=reinterpret_cast<SourceFn>(dlsym(game,"glShaderSource"));
  bool shaderHook=replaceSlot(base+0x838340,source,&wetSource,sourceOriginal);
  runtimeLog("Wet shader source hook: %s",shaderHook?"installed":"rejected");
 }
 runtimeLog("Native road wet blend: %s",ok?"installed":"rejected");
}
}

extern "C" __attribute__((visibility("default"))) EGLBoolean gfxSwapBuffers(EGLDisplay display,EGLSurface surface) {
 static Host host;
 static const bool started=[](){ runtimeLog("GTA97 SSR refined bridge entered; original swap=%s",host.swap?"resolved":"missing"); return true; }();
 (void)started;
 static thread_local bool reported=false;
 if(!reported && host.swap) {
  const char* shader=gfx_wet_fragment_shader();
  __android_log_print(ANDROID_LOG_INFO,"GTA79","Bridge active; wet shader source %s",shader && *shader ? "available" : "missing");
  reported=true;
 }
 if(!host.swap) return EGL_FALSE;
 if(eglGetCurrentContext()==EGL_NO_CONTEXT || eglGetCurrentDisplay()!=display || eglGetCurrentSurface(EGL_DRAW)!=surface) return host.swap(display,surface);
 static thread_local void* game=nullptr;
 if(!game) game=dlopen("libGame.so",RTLD_NOW|RTLD_NOLOAD);
 if(game) {
  enableNativeGraphics(game);
  installRoadBlend(game);
  static thread_local bool roadReported=false;
  if(!roadReported) {
   void* roads=dlsym(game,"_ZN9CRenderer11RenderRoadsEv");
   void* shaderBuilder=dlsym(game,"_ZN8RQShader11BuildSourceEjPPKcS2_");
   __android_log_print(ANDROID_LOG_INFO,"GTA80","Road renderer symbol: %s; shader builder symbol: %s",roads?"resolved":"missing",shaderBuilder?"resolved":"missing");
   const char* required[] = {"_Z17BuildVertexSourcej","_Z16BuildPixelSourcej","_Z22emu_CustomShaderCreatePKcS0_","_Z19emu_CustomShaderSetPv","_Z19emu_GetCustomShaderv","_Z23emu_CustomShaderUniformPvjiPf","_ZN10CCullZones9CamNoRainEv","_ZN10CCullZones12PlayerNoRainEv","_ZN5CGame25CanSeeOutSideFromCurrAreaEv","_Z18UseAdvancedShadowsi","_ZN11CWaterLevel11RenderWaterEv","gGameState","_Z22emu_CustomShaderDeletePv","_ZN11CWaterLevel14PreRenderWaterEv","_ZN8CMirrors17RenderReflectionsEv","_ZN8CCoronas17RenderReflectionsEv","_ZN8CWeather17RenderRainStreaksEv","_ZN8CWeather8WetRoadsE","_ZN8CCoronas19RenderSunReflectionEv","_Z23emu_BindAltRenderTargetv","_Z24emu_FlushAltRenderTargetv","_Z26emu_BindShadowRenderTargetv","_Z23emu_ResolveShadowTargetf","_Z13emu_SetEnvMapPvfi","_ZN9CRenderer23ConstructReflectionListEv"};
   unsigned resolved=0;
   const char* extra[]={"_ZN6CWorld19FindGroundZForCoordEff","_ZN8CShadows19RenderStaticShadowsEb","_ZN8CShadows19RenderStoredShadowsEb","_Z17BuildVertexSourcej","_Z16BuildPixelSourcej","glBindFramebuffer","glBlitFramebuffer","glFramebufferTexture2D"};
   for(auto name:extra){void* ptr=dlsym(game,name);Dl_info di{};if(ptr&&dladdr(ptr,&di))runtimeLog("ABI %s offset=0x%llx",name,(unsigned long long)(reinterpret_cast<uintptr_t>(ptr)-reinterpret_cast<uintptr_t>(di.dli_fbase)));else runtimeLog("ABI %s unresolved",name);}
   for(const char* name:required) {
    if(dlsym(game,name)) ++resolved;
    else __android_log_print(ANDROID_LOG_WARN,"GTA80","Missing host interface: %s",name);
   }
   __android_log_print(ANDROID_LOG_INFO,"GTA80","Host graphics ABI: %u/%u interfaces resolved",resolved,static_cast<unsigned>(sizeof(required)/sizeof(required[0])));
   roadReported=true;
  }
  // Read-only runtime state probe; no unverified shader activation.
  static thread_local int lastState=-2147483647;
  static const void* state=dlsym(game,"gGameState");
  if(state) {
   int current;
   std::memcpy(&current,state,sizeof(current));
   if(current!=lastState) {
    __android_log_print(ANDROID_LOG_INFO,"GTA79_GFX","gGameState=%d",current);
    lastState=current;
   }
  }
  static const void* rain=dlsym(game,"_ZN8CWeather4RainE");
  static const void* wet=dlsym(game,"_ZN8CWeather8WetRoadsE");
  if(rain && wet) {
   float r,w;
   std::memcpy(&r,rain,sizeof(r));
   std::memcpy(&w,wet,sizeof(w));
   // Synchronize weather only. Swap is also called for menus and interiors.
   // Never draw a fullscreen rain overlay without a validated world render pass.
   // Read-only area and cull-zone queries; never modify native weather.
   using Query = bool (*)();
   static const auto outside = reinterpret_cast<Query>(dlsym(game,"_ZN5CGame25CanSeeOutSideFromCurrAreaEv"));
   static const auto cameraDry = reinterpret_cast<Query>(dlsym(game,"_ZN10CCullZones9CamNoRainEv"));
   static const auto playerDry = reinterpret_cast<Query>(dlsym(game,"_ZN10CCullZones12PlayerNoRainEv"));
   if(std::isfinite(r) && std::isfinite(w)) {
    // Fail closed if the area interface is unavailable.
    const bool outdoor = outside && outside();
    const bool rainAllowed = outdoor && cameraDry && playerDry && !cameraDry() && !playerDry();
    gfx_sync_host_weather(rainAllowed ? r : 0.0f, outdoor ? w : 0.0f);
    static thread_local auto next=std::chrono::steady_clock::now();
    auto now=std::chrono::steady_clock::now();
    if(now>=next) { next=now+std::chrono::seconds(10); runtimeLog("SSR status depthCopies=%u ready=%d",depthCopies.load(),int(depthReady)); runtimeLog("shadow calls static=%u stored=%u",staticShadowCalls.load(),storedShadowCalls.load()); runtimeLog("rain=%.3f wet=%.3f outdoor=%d allowed=%d roads=%u draws=%u shaders=%u modified=%u uniforms=%u wetDraws=%u uvShaders=%u queuedRanges=%u queuedDraws=%u wetUniformDraws=%u sceneCaptures=%u sceneBindings=%u queueFlushes=%u",r,w,outdoor,rainAllowed,roadCalls.load(),drawCalls.load(),shaderCalls.load(),shaderChanged.load(),uniformHits.load(),wetDraws.load(),uvShaders.load(),queuedRanges.load(),queuedDraws.load(),wetUniformDraws.load(),sceneCaptures.load(),sceneBindings.load(),queueFlushes.load()); }
   }
  }
  reportFramebuffers();
  if(nativeWet && std::isfinite(*nativeWet) && *nativeWet>0.02f) captureScene(surface); else sceneReady=false;
  // Retain engine handle for cached symbols.
 }
 return host.swap(display,surface);
}
