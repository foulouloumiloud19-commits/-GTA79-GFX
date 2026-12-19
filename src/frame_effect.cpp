#include <GLES3/gl3.h>
#include <EGL/egl.h>
#include <cmath>
#include <cstring>
#include <chrono>
namespace {
GLuint shader(GLenum type,const char* source) {
 GLuint s=glCreateShader(type); if(!s)return 0;
 glShaderSource(s,1,&source,nullptr);glCompileShader(s);
 GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
 if(!ok){glDeleteShader(s);return 0;}return s;
}
}
extern "C" void gfx_frame_effect(float wet,float rain) {
 if(!std::isfinite(wet)||(wet<=0.01f && rain<=0.01f)||wet>1.f||!std::isfinite(rain)||rain<0.f||rain>1.f||eglGetCurrentContext()==EGL_NO_CONTEXT)return;
 const char* version=reinterpret_cast<const char*>(glGetString(GL_VERSION));
 if(!version || !std::strstr(version,"OpenGL ES 3"))return;
 GLint fb=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fb);if(fb!=0)return;
 static thread_local EGLContext context=EGL_NO_CONTEXT;
 static thread_local GLuint p=0,a=0;
 static thread_local GLint wetLocation=-1,rainLocation=-1,timeLocation=-1;
 EGLContext current=eglGetCurrentContext();
 if(context!=current){context=current;p=0;a=0;wetLocation=-1;}
 if(p && !glIsProgram(p))p=0;
 if(a && !glIsVertexArray(a))a=0;
 if(!p){
 GLuint v=shader(GL_VERTEX_SHADER,"#version 300 es\nvoid main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));gl_Position=vec4(p*2.0-1.0,0,1);}");
 GLuint f=shader(GL_FRAGMENT_SHADER,"#version 300 es\nprecision highp float;uniform float wet;uniform float rain;uniform float t;out vec4 color;void main(){vec2 q=gl_FragCoord.xy;float col=floor((q.x+q.y*0.17)/19.0);float h=fract(sin(col*127.1)*43758.5453);float x=fract((q.x+q.y*0.17)/19.0);float y=fract(q.y/110.0+t*(3.0+h*2.0)+h);float streak=(1.0-smoothstep(0.015,0.065,abs(x-0.5)))*smoothstep(0.0,0.1,y)*(1.0-smoothstep(0.22,0.42,y))*step(0.28,h)*rain;float a=wet*0.025; color=vec4(mix(vec3(0.08,0.13,0.19),vec3(0.70,0.78,0.85),streak),max(a,streak*0.55));}");
 if(!v||!f){if(v)glDeleteShader(v);if(f)glDeleteShader(f);return;}
 p=glCreateProgram();glAttachShader(p,v);glAttachShader(p,f);glLinkProgram(p);glDeleteShader(v);glDeleteShader(f);
 GLint ok=0;glGetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){glDeleteProgram(p);p=0;return;}
 wetLocation=glGetUniformLocation(p,"wet");rainLocation=glGetUniformLocation(p,"rain");timeLocation=glGetUniformLocation(p,"t");
 }
 if(!a)glGenVertexArrays(1,&a);
 if(!a)return;
 GLint old=0,vao=0,src=0,dst=0,sa=0,da=0,eq=0,eqa=0;
 glGetIntegerv(GL_CURRENT_PROGRAM,&old);glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);
 glGetIntegerv(GL_BLEND_SRC_RGB,&src);glGetIntegerv(GL_BLEND_DST_RGB,&dst);glGetIntegerv(GL_BLEND_SRC_ALPHA,&sa);glGetIntegerv(GL_BLEND_DST_ALPHA,&da);glGetIntegerv(GL_BLEND_EQUATION_RGB,&eq);glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&eqa);
 GLenum caps[]={GL_BLEND,GL_DEPTH_TEST,GL_STENCIL_TEST,GL_CULL_FACE,GL_SCISSOR_TEST,GL_RASTERIZER_DISCARD};
 GLboolean states[6],mask[4];glGetBooleanv(GL_COLOR_WRITEMASK,mask);
 for(int i=0;i<6;++i){states[i]=glIsEnabled(caps[i]);glDisable(caps[i]);}
 glBindVertexArray(a);
 glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_FALSE);glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
 glUseProgram(p);glUniform1f(wetLocation,wet);glUniform1f(rainLocation,rain);static const auto start=std::chrono::steady_clock::now();glUniform1f(timeLocation,std::fmod(std::chrono::duration<float>(std::chrono::steady_clock::now()-start).count(),600.f));glDrawArrays(GL_TRIANGLES,0,3);
 glUseProgram(static_cast<GLuint>(old));glBindVertexArray(static_cast<GLuint>(vao));
 glBlendFuncSeparate(src,dst,sa,da);glBlendEquationSeparate(eq,eqa);glColorMask(mask[0],mask[1],mask[2],mask[3]);
 for(int i=0;i<6;++i){if(states[i])glEnable(caps[i]);else glDisable(caps[i]);}
}
