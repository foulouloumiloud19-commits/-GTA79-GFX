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
void main(){
 vec4 base=texture(uBaseColor,vUV);
 vec3 n=normalize(vWorldNormal);
 float mask=texture(uRoadMask,vUV).r*smoothstep(0.65,0.95,n.z);
 float wet=clamp(uWetness,0.0,1.0)*mask;
 vec2 p=vWorldPosition.xy;
 float pattern=sin(p.x*1.7)*sin(p.y*2.1);
 float puddle=smoothstep(0.42,0.85,uWetness+pattern*0.13)*mask;
 float wave=sin(length(fract(p*2.8)-0.5)*40.0-uTime*9.0);
 vec2 ripple=vec2(wave,cos(wave*2.0))*0.003*puddle*uRain;
 vec3 viewDir=normalize(uCamera-vWorldPosition);
 float fresnel=0.04+0.96*pow(1.0-clamp(dot(n,viewDir),0.0,1.0),5.0);
 vec3 reflected=texture(uReflection,clamp(vUV+ripple,0.0,1.0)).rgb;
 vec3 color=base.rgb*(1.0-0.25*wet);
 color=mix(color,reflected,clamp(wet*(0.15+0.65*puddle)*fresnel,0.0,0.8));
 vec3 h=normalize(viewDir+normalize(uSunDirection));
 color+=vec3(1.0,0.93,0.8)*pow(max(dot(n,h),0.0),96.0)*wet*0.2;
 fragColor=vec4(color,base.a);
}
)GLSL";
}
