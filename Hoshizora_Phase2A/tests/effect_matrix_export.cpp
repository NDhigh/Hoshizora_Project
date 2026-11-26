#include "../src/hoshizora_capabilities.h"
#include <cstdio>
#include <vector>
#include <string>
int main(int argc,char**argv){if(argc!=2)return 2;FILE*f=fopen(argv[1],"wb");if(!f)return 3;using namespace hoshizora;
 struct Row{const char*name;LightingCapabilities caps;};std::vector<Row> rows;
 auto add=[&](const char*name,uint32_t flags,unsigned zones,unsigned hz){LightingCapabilities c;c.flags=flags;c.zones=zones;c.maxUpdatesPerSecond=hz;rows.push_back({name,c});};
 add("RGB single zone",OnOff|Rgb|SingleColor|BrightnessContinuous,1,30);add("RGB eight zones",OnOff|Rgb|MultiZoneRGB|BrightnessContinuous,8,30);
 add("White continuous",OnOff|BrightnessContinuous,1,20);add("White discrete",OnOff|BrightnessDiscrete,1,10);rows.back().caps.stepCount=5;rows.back().caps.brightnessSteps={0,64,128,192,255,0,0,0};
 add("Per key RGB",OnOff|Rgb|PerKeyRGB,64,30);add("Matrix 8x8",OnOff|Rgb|Matrix2D,64,30);rows.back().caps.matrixWidth=rows.back().caps.matrixHeight=8;
 add("Unknown capability",0,0,0);add("Pilot static only",OnOff|Rgb|SingleColor|BrightnessContinuous,1,0);
 fputs("# Effect capability matrix (generated from production planner)\n\nAll results are software plans with synthetic required inputs available. Physical support is NOT VERIFIED unless a separate device/operation report establishes it. The static-only row applies to the current scoped bridges, not a general limitation of the hardware.\n\n| Legacy ID / Effect |",f);for(auto&r:rows)fprintf(f," %s |",r.name);fputs("\n|---|",f);for(size_t i=0;i<rows.size();i++)fputs("---|",f);fputc('\n',f);
 for(const auto&e:Effects){fprintf(f,"| %d / %ls |",e.legacyV7,e.name);for(const auto&r:rows){auto p=PlanEffect(e.id,r.caps,AudioInput|ScreenInput|SensorInput);fprintf(f," %s |",p.support==Support::Full?"FULL / HOST":p.support==Support::Adapted?"ADAPTED / HOST":"UNSUPPORTED");}fputc('\n',f);}
 fputs("\nMatrix mapping is row-major 1D adaptation, not a 2D-specific effect. Single-zone spatial effects sample a color and are adapted. Discrete brightness uses scheduler quantization/hysteresis. No firmware-native equivalence mask is set for these profiles: similar effect names do not establish equivalence.\n",f);fclose(f);return 0;
}
