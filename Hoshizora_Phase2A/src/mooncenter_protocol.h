#pragma once
#include "protocol.h"
#include <array>
#include <vector>
#include <cstring>
#include "mooncenter_effect_catalog.h"
namespace rgb::moon {
using Packet=std::array<uint8_t,65>;
inline Packet Command(uint8_t command,const std::vector<uint8_t>&payload={}){
    Packet p{};if(payload.size()>57)return p;p[1]=0x52;p[2]=0x42;p[3]=static_cast<uint8_t>(6+payload.size());p[5]=command;
    for(size_t i=0;i<payload.size();i++)p[6+i]=payload[i];unsigned sum=0;for(unsigned i=0;i<p[3];i++)sum+=p[i];p[p[3]]=sum&255;return p;
}
inline Packet Preset(const MoonPreset&s,uint8_t order,uint8_t port,bool enabled){
    std::vector<uint8_t> v(54,0);v[0]=order;v[1]=port;v[2]=static_cast<uint8_t>(s.effect);v[3]=static_cast<uint8_t>(s.speed);v[4]=static_cast<uint8_t>(s.direction);v[5]=enabled?static_cast<uint8_t>(s.brightness):0;
    for(int i=0;i<12;i++)v[6+i]=static_cast<uint8_t>(s.colors[i]);return Command(3,v);
}
// Sync_light.yibu_effect_send: six effect IDs, then three selected regions'
// speed/direction/brightness and RGB blocks. These are not three 16-byte presets.
inline Packet Async(const MoonAsyncPort&s,uint8_t port,unsigned type,bool enabled){
    unsigned category=LayeredType(type)?s.category:4;
    constexpr int rows[4][3]{{0,1,5},{0,2,5},{0,3,4},{5,5,5}};
    std::vector<uint8_t> v(54,0);v[0]=253;v[1]=port;v[2]=static_cast<uint8_t>(category);
    for(int i=0;i<6;i++)v[3+i]=static_cast<uint8_t>(s.regions[i].effect);
    for(int i=0;i<3;i++){const auto&r=s.regions[rows[category-1][i]];
        v[9+i]=static_cast<uint8_t>(r.speed);v[12+i]=static_cast<uint8_t>(r.direction);v[15+i]=enabled?static_cast<uint8_t>(r.brightness):0;
        for(int c=0;c<12;c++)v[18+i*12+c]=static_cast<uint8_t>(r.colors[c]);}
    return Command(3,v);
}
inline bool ValidControl(const MoonControl&c){
    switch(static_cast<MoonAction>(c.action)){
    case MoonAction::Read:case MoonAction::Restore:case MoonAction::AutoDetect:case MoonAction::Pair:case MoonAction::Unpair:case MoonAction::Reset:return true;
    case MoonAction::Identify:return c.port<10;
    case MoonAction::PortSetting:return c.port<10&&c.field<4&&c.value<=(c.field==0?120u:(c.field==1?4u:(c.field==2?1u:9u)));
    case MoonAction::BootMode:case MoonAction::Stable:return c.value==1||c.value==255;
    default:return false;}
}
inline Packet ControlPacket(const MoonControl&c){
    if(!ValidControl(c))return {};
    switch(static_cast<MoonAction>(c.action)){
    case MoonAction::Identify:return Command(5,{static_cast<uint8_t>(c.port),1});
    case MoonAction::PortSetting:return Command(2,{static_cast<uint8_t>(c.port),static_cast<uint8_t>(c.field),static_cast<uint8_t>(c.value)});
    case MoonAction::AutoDetect:return Command(0xFC);
    case MoonAction::BootMode:return Command(0x0B,{static_cast<uint8_t>(c.value)});
    case MoonAction::Stable:return Command(0x0C,{static_cast<uint8_t>(c.value)});
    case MoonAction::Pair:return Command(9);
    case MoonAction::Unpair:return Command(10);
    case MoonAction::Reset:return Command(0xFA);
    default:return {};}
}
inline std::vector<Packet> Frames(const std::vector<uint8_t>&rgb){
    if(rgb.empty()||rgb.size()>255*60||rgb.size()%3)return {};
    size_t count=(rgb.size()+59)/60;std::vector<Packet> packets(count);
    for(size_t n=0;n<count;n++){auto&p=packets[n];p[1]=0x88;p[2]=static_cast<uint8_t>(count);p[3]=static_cast<uint8_t>(n+1);size_t bytes=std::min(size_t(60),rgb.size()-n*60);std::memcpy(p.data()+4,rgb.data()+n*60,bytes);unsigned sum=0;for(int j=1;j<64;j++)sum+=p[j];p[64]=sum&255;}return packets;
}
// Reports returned by firmware 2.4.9 have fixed historical length fields (14/57).
// They do not use the outgoing packet's length/checksum convention. Windows has
// already enforced the HID report length before this function is called.
inline bool QueryReply(const Packet&p,uint8_t command){
    return p[0]==0&&p[1]==0x52&&p[2]==0x42&&p[4]==0&&p[5]==command&&
        ((command==0&&p[3]==14)||(command==1&&p[3]==57&&p[6]==255));
}
inline bool ValidLayout(const uint32_t*leds,const uint32_t*order,const uint8_t*direction){
    unsigned seen=0,total=0;
    for(unsigned i=0;i<10;i++){
        if(leds[i]>255||order[i]>=10||direction[i]>1||(seen&(1u<<order[i])))return false;
        seen|=1u<<order[i];total+=leds[i];
    }
    return total>0;
}
// HID payload order remains physical port order. Chase position follows the
// logical port ordering and reverses LEDs only on ports marked reverse by hub.
inline std::vector<uint8_t> MapFrame(const std::array<uint8_t,300>&frame,
        const uint32_t*leds,const uint32_t*order,const uint8_t*direction,bool enabled){
    if(!ValidLayout(leds,order,direction))return {};
    unsigned total=0,offset[10]{};
    for(unsigned port=0;port<10;port++){
        total+=leds[port];
        for(unsigned other=0;other<10;other++)if(order[other]<order[port])offset[port]+=leds[other];
    }
    std::vector<uint8_t> rgb;rgb.reserve(total*3);
    for(unsigned port=0;port<10;port++)for(unsigned led=0;led<leds[port];led++){
        const unsigned pos=offset[port]+(direction[port]?leds[port]-1-led:led);
        const unsigned index=total>1?pos*99/(total-1):0;
        for(unsigned ch=0;ch<3;ch++)rgb.push_back(enabled?frame[index*3+ch]:0);
    }
    return rgb;
}
}
