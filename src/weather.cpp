#include <cmath>
#include <algorithm>
namespace {
thread_local float wetness=0.f;
thread_local float rain=0.f;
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
// Call on the render thread with validated host values. No engine memory writes.
extern "C" __attribute__((visibility("default"))) int gfx_sync_host_weather(float hostRain,float hostWetness) {
 if(!std::isfinite(hostRain)||!std::isfinite(hostWetness)||hostRain<0.f||hostRain>1.f||hostWetness<0.f||hostWetness>1.f) return 0;
 rain=hostRain;
 wetness=hostWetness;
 return 1;
}
