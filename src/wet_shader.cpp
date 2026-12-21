// Host supplies world-space positions, normals, road mask and reflection color.
// This shader does not capture reflections or hook a game engine.
extern "C" __attribute__((visibility("default"))) const char* gfx_wet_fragment_shader() {
return R"GLSL(#version 300 es
precision highp float;
in vec3 vWorldPosition;
in vec3 vWorldNormal;
in vec2 vUV;
uniform sampler2D uBaseColor;
uniform sampler2D uRoadMask;
uniform sampler2D uReflection;
uniform vec3 uCamera;
uniform vec3 uSunDirection;
uniform float uWetness;
uniform float uRain;
uniform float uTime;
out vec4 fragColor;
float hash2(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
float noise2(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*(3.0-2.0*f);return mix(mix(hash2(i),hash2(i+vec2(1,0)),f.x),mix(hash2(i+vec2(0,1)),hash2(i+vec2(1,1)),f.x),f.y);}
void main(){
 vec4 base=texture(uBaseColor,vUV);
 vec3 n=normalize(vWorldNormal);
 float mask=texture(uRoadMask,vUV).r*smoothstep(0.65,0.95,n.z);
 float wet=clamp(uWetness,0.0,1.0)*mask;
 vec2 p=vWorldPosition.xy;
 float pattern=0.7*noise2(p*0.65)+0.3*noise2(p*2.4);
 float puddle=smoothstep(0.48,0.62,uWetness*0.7+pattern*0.45)*mask*smoothstep(0.15,0.5,uWetness);
 vec2 cell=floor(p*2.8);float age=fract(uTime*0.9+hash2(cell));float dist=length(fract(p*2.8)-0.5);float wave=sin((dist-age*0.65)*55.0)*exp(-abs(dist-age*0.65)*24.0)*(1.0-age);
 vec2 ripple=vec2(wave,cos(wave*2.0))*0.003*puddle*uRain;
 vec3 viewDir=normalize(uCamera-vWorldPosition);
 float fresnel=0.04+0.96*pow(1.0-clamp(dot(n,viewDir),0.0,1.0),5.0);
 vec3 reflected=texture(uReflection,clamp(vUV+ripple,0.0,1.0)).rgb;
 // Procedural ripple highlight, independent of external ripple textures.
 float ring=pow(max(wave,0.0),3.0)*puddle*clamp(uRain,0.0,1.0);
 vec3 color=base.rgb*(1.0-0.25*wet);
 color=mix(color,reflected,clamp(wet*(0.15+0.65*puddle)*fresnel,0.0,0.8));
 vec3 h=normalize(viewDir+normalize(uSunDirection));
 color+=vec3(1.0,0.93,0.8)*pow(max(dot(n,h),0.0),96.0)*wet*0.2;
 color+=vec3(0.16,0.19,0.22)*ring*(0.25+0.75*fresnel);
 fragColor=vec4(clamp(color,0.0,1.0),base.a);
}
)GLSL";
}

// Explicit legacy variant; host must supply matching vertex varyings and textures.
extern "C" __attribute__((visibility("default"))) const char* gfx_wet_fragment_shader_es2() {
return R"GLSL(#version 100
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
varying vec3 vWorldPosition;
varying vec3 vWorldNormal;
varying vec2 vUV;
uniform sampler2D uBaseColor;
uniform sampler2D uRoadMask;
uniform sampler2D uReflection;
uniform vec3 uCamera;
uniform vec3 uSunDirection;
uniform float uWetness;
uniform float uRain;
uniform float uTime;

float hash2(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
float noise2(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*(3.0-2.0*f);return mix(mix(hash2(i),hash2(i+vec2(1,0)),f.x),mix(hash2(i+vec2(0,1)),hash2(i+vec2(1,1)),f.x),f.y);}
void main(){
 vec4 base=texture2D(uBaseColor,vUV);
 vec3 n=normalize(vWorldNormal);
 float mask=texture2D(uRoadMask,vUV).r*smoothstep(0.65,0.95,n.z);
 float wet=clamp(uWetness,0.0,1.0)*mask;
 vec2 p=vWorldPosition.xy;
 float pattern=0.7*noise2(p*0.65)+0.3*noise2(p*2.4);
 float puddle=smoothstep(0.48,0.62,uWetness*0.7+pattern*0.45)*mask*smoothstep(0.15,0.5,uWetness);
 vec2 cell=floor(p*2.8);float age=fract(uTime*0.9+hash2(cell));float dist=length(fract(p*2.8)-0.5);float wave=sin((dist-age*0.65)*55.0)*exp(-abs(dist-age*0.65)*24.0)*(1.0-age);
 vec2 ripple=vec2(wave,cos(wave*2.0))*0.003*puddle*uRain;
 vec3 viewDir=normalize(uCamera-vWorldPosition);
 float fresnel=0.04+0.96*pow(1.0-clamp(dot(n,viewDir),0.0,1.0),5.0);
 vec3 reflected=texture2D(uReflection,clamp(vUV+ripple,0.0,1.0)).rgb;
 // Procedural ripple highlight, independent of external ripple textures.
 float ring=pow(max(wave,0.0),3.0)*puddle*clamp(uRain,0.0,1.0);
 vec3 color=base.rgb*(1.0-0.25*wet);
 color=mix(color,reflected,clamp(wet*(0.15+0.65*puddle)*fresnel,0.0,0.8));
 vec3 h=normalize(viewDir+normalize(uSunDirection));
 color+=vec3(1.0,0.93,0.8)*pow(max(dot(n,h),0.0),96.0)*wet*0.2;
 color+=vec3(0.16,0.19,0.22)*ring*(0.25+0.75*fresnel);
 gl_FragColor=vec4(clamp(color,0.0,1.0),base.a);
}
)GLSL";
}
