#include "../src/mooncenter_protocol.h"
#include <cstdio>
#include <algorithm>

namespace {
unsigned checks=0;
bool Check(bool value,const char*label){++checks;if(!value)std::printf("FAIL: %s\n",label);return value;}
bool Sum(const rgb::moon::Packet&p){unsigned sum=0;for(unsigned i=0;i<p[3];i++)sum+=p[i];return p[p[3]]==(sum&255);}
}
int main(){
    using rgb::MoonPreset;using namespace rgb::moon;bool ok=true;
    const auto identity=Command(0);
    ok&=Check(identity[0]==0&&identity[1]==82&&identity[2]==66&&identity[3]==6&&identity[4]==0&&identity[5]==0&&identity[6]==154,"metadata query golden bytes");
    const auto topology=Command(1,{255});
    ok&=Check(topology[3]==7&&topology[5]==1&&topology[6]==255&&topology[7]==155,"topology query golden bytes");
    const auto owner=Command(0xFD,{1});
    ok&=Check(owner[3]==7&&owner[5]==0xFD&&owner[6]==1&&owner[7]==153,"LED-only ownership golden bytes");
    ok&=Check(Command(0xFD,std::vector<uint8_t>(58))==Packet{},"oversized payload rejected");
    MoonPreset preset; preset.effect=14;preset.speed=6;preset.direction=0;preset.brightness=255;
    for(int i=0;i<12;i++)preset.colors[i]=i*20;
    auto native=Preset(preset,254,254,true);
    ok&=Check(native[3]==60&&native[5]==3&&native[6]==254&&native[7]==254,"native has52parameter bytes");
    ok&=Check(native[8]==14&&native[9]==6&&native[10]==0&&native[11]==255,"native preset scalar fields");
    for(int i=0;i<12;i++)ok&=Check(native[12+i]==i*20,"native colors exact");
    ok&=Check(std::all_of(native.begin()+24,native.begin()+60,[](uint8_t b){return b==0;})&&Sum(native),"native padding and checksum");
    const auto dark=Preset(preset,0,9,false);
    ok&=Check(dark[6]==0&&dark[7]==9&&dark[11]==0&&Sum(dark),"individual disabled port preserves format");
    ok&=Check(Frames({}).empty()&&Frames({1,2}).empty()&&Frames(std::vector<uint8_t>(15303)).empty(),"invalid RGB stream sizes");
    std::vector<uint8_t> rgb(63);for(unsigned i=0;i<rgb.size();i++)rgb[i]=static_cast<uint8_t>(i);
    const auto packets=Frames(rgb);ok&=Check(packets.size()==2,"21LEDs need2reports");
    for(unsigned n=0;n<packets.size();n++){
        const auto&p=packets[n];unsigned sum=0;for(unsigned j=1;j<64;j++)sum+=p[j];
        ok&=Check(p[0]==0&&p[1]==0x88&&p[2]==2&&p[3]==n+1&&p[64]==(sum&255),"stream header and checksum");
    }
    ok&=Check(std::equal(rgb.begin(),rgb.begin()+60,packets[0].begin()+4),"first20LED payload");
    ok&=Check(packets[1][4]==60&&packets[1][5]==61&&packets[1][6]==62&&std::all_of(packets[1].begin()+7,packets[1].begin()+64,[](uint8_t b){return !b;}),"lastLED and zero padding");
    const auto largest=Frames(std::vector<uint8_t>(15300,255));
    ok&=Check(largest.size()==255&&largest.back()[2]==255&&largest.back()[3]==255,"maximum packet index does not wrap");
    Packet reply{};reply[1]=0x52;reply[2]=0x42;reply[3]=14;
    ok&=Check(QueryReply(reply,0),"verified metadata response header");reply[3]=57;reply[5]=1;reply[6]=255;
    ok&=Check(QueryReply(reply,1),"verified topology response header");reply[6]=0;
    ok&=Check(!QueryReply(reply,1),"wrong topology scope rejected");reply[6]=255;reply[4]=1;
    ok&=Check(!QueryReply(reply,1),"unexpected response status rejected");reply[4]=0;reply[3]=7;
    ok&=Check(!QueryReply(reply,1),"request echo is not a topology response");
    uint32_t leds[10]{12,10,10,10,10,36,10,10,10,18};
    uint32_t order[10]{5,9,6,0,1,8,3,2,4,7};uint8_t direction[10]{0,0,0,1,1,1,0,0,0,0};
    std::array<uint8_t,300> frame{};for(unsigned i=0;i<100;i++){frame[i*3]=static_cast<uint8_t>(i);frame[i*3+1]=static_cast<uint8_t>(255-i);frame[i*3+2]=17;}
    ok&=Check(ValidLayout(leds,order,direction),"real hub layout valid");
    auto mapped=MapFrame(frame,leds,order,direction,true);
    ok&=Check(mapped.size()==136*3&&Frames(mapped).size()==7,"real hub stream136LEDs7reports");
    ok&=Check(mapped[0]==50*99/135&&mapped[1]==255-50*99/135,"physical port1 follows logical rank5");
    ok&=Check(mapped[(12+10+10)*3]==9*99/135&&mapped[(12+10+10+9)*3]==0,"physical port4 logical rank0 reversed");
    auto black=MapFrame(frame,leds,order,direction,false);
    ok&=Check(black.size()==mapped.size()&&std::all_of(black.begin(),black.end(),[](uint8_t b){return !b;}),"disabled hub sends black at unchanged layout");
    order[0]=order[1];ok&=Check(!ValidLayout(leds,order,direction)&&MapFrame(frame,leds,order,direction,true).empty(),"duplicate order rejected");order[0]=5;
    direction[0]=2;ok&=Check(!ValidLayout(leds,order,direction),"unknown flow direction rejected");direction[0]=0;
    leds[0]=256;ok&=Check(!ValidLayout(leds,order,direction),"invalid port count rejected");leds[0]=12;
    std::fill(std::begin(leds),std::end(leds),0);ok&=Check(!ValidLayout(leds,order,direction),"empty layout rejected");
    leds[0]=1;mapped=MapFrame(frame,leds,order,direction,true);
    ok&=Check(mapped.size()==3&&mapped[0]==0&&mapped[1]==255&&mapped[2]==17,"singleLED no division by zero");
    rgb::MoonAsyncPort layers;layers.category=3;
    for(int r=0;r<6;r++){auto&p=layers.regions[r];p.effect=r;p.speed=r+1;p.direction=r%2;p.brightness=20+r;for(int c=0;c<12;c++)p.colors[c]=r*30+c;}
    auto async=Async(layers,7,1,true);
    ok&=Check(async[5]==3&&async[6]==253&&async[7]==7&&async[8]==3&&Sum(async),"regional Async envelope and checksum");
    for(int i=0;i<6;i++)ok&=Check(async[9+i]==i,"all six effect IDs retain their positions");
    for(int i=0;i<3;i++){int region=i==0?0:i+2;ok&=Check(async[15+i]==region+1&&async[18+i]==region%2&&async[21+i]==20+region,"category3 uses regions 0,3,4 scalars");for(int c=0;c<12;c++)ok&=Check(async[24+i*12+c]==region*30+c,"category3 RGB layout");}
    async=Async(layers,9,0,false);ok&=Check(async[8]==4&&async[15]==6&&async[16]==6&&async[17]==6,"ordinary fans force whole-fan region5");
    ok&=Check(async[21]==0&&async[22]==0&&async[23]==0,"Async off zeros each active region brightness");
    rgb::MoonControl ctrl{1,9,0,0};auto cmd=ControlPacket(ctrl);ok&=Check(cmd[5]==5&&cmd[6]==9&&cmd[7]==1&&Sum(cmd),"physical fan identification");
    ctrl={2,2,3,9};cmd=ControlPacket(ctrl);ok&=Check(cmd[5]==2&&cmd[6]==2&&cmd[7]==3&&cmd[8]==9,"order is a zero-based per-port setting");
    ctrl.value=10;ok&=Check(!ValidControl(ctrl)&&ControlPacket(ctrl)==Packet{},"invalid order cannot emit a packet");
    ctrl={2,10,0,1};ok&=Check(!ValidControl(ctrl),"invalid port rejected");ctrl={5,0,0,0};ok&=Check(!ValidControl(ctrl),"invalid stable value rejected");
    ctrl={3,0,0,0};ok&=Check(ControlPacket(ctrl)[5]==0xFC,"Auto Detect uses OEM save/restart command");
    ctrl={8,0,0,0};ok&=Check(ControlPacket(ctrl)[5]==0xFA,"reset distinct from save and auto detect");
    rgb::MoonFanSettings fan;ok&=Check(rgb::ValidMoonFan(fan)&&rgb::CurveDuty(fan,60)==60&&rgb::CurveDuty(fan,53)==50&&rgb::CurveDuty(fan,110)==100,"fan curve interpolates and clamps");
    fan.temperature[1]=fan.temperature[0];ok&=Check(!rgb::ValidMoonFan(fan),"duplicate temperatures rejected before division");
    ok&=Check(!Effects[0].speed&&!Effects[0].direction&&Effects[0].colors==1&&Effects[1].colors==0&&Effects[9].colors==2,"effect controls follow OEM capability table");
    std::printf("Mooncenter protocol/mapping: %u checks, %s\n",checks,ok?"PASS":"FAIL");return ok?0:1;
}
