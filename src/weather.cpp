#include <cmath>
#include <algorithm>
namespace {
float wetness=0.f;
float rain=0.f;
}
extern "C" __attribute__((visibility("default"))) void gfx_set_rain(float value) {
 if(std::isfinite(value)) rain=std::clamp(value,0.f,1.f);
}
extern "C" __attribute__((visibility("default"))) float gfx_update_wetness(float seconds) {
 if(!std::isfinite(seconds)||seconds<0.f) return wetness;
 wetness=std::clamp(wetness+seconds*(0.12f*rain-0.04f*(1.f-rain)),0.f,1.f);
 return wetness;
}
extern "C" __attribute__((visibility("default"))) float gfx_puddle_amount() {
 return std::clamp((wetness-0.42f)/0.58f,0.f,1.f);
}
