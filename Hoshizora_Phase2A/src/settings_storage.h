#pragma once
#include "protocol.h"
#include <cstring>
#include <cstddef>

namespace rgb {
inline uint32_t SettingsChecksum(const void* bytes,size_t size){
    uint32_t hash=2166136261u;const auto* p=static_cast<const uint8_t*>(bytes);
    for(size_t i=0;i<size;++i){hash^=p[i];hash*=16777619u;}return hash;
}
struct DiskHeader {uint32_t magic=Magic,version=Version,size=sizeof(Settings),checksum=0;};
struct DiskSettings {DiskHeader header{};Settings value{};};
// Exact v2 disk layout. Never reinterpret old bytes as a newer Settings struct.
struct LegacyProfileV2 {int32_t effect,red,green,blue,brightness,speed,sensitivity,direction;};
struct LegacySettingsV2 {
    uint32_t enabled,performance,synchronized,targetMask,space;
    LegacyProfileV2 global,gpu,ram,pcb;
    int32_t gpuX,gpuY,ramX,ramY,pcbX,pcbY;
    uint32_t pcbZoneMask;
};
static_assert(sizeof(LegacySettingsV2)==176);
// Version 3 has exactly the current RGB prefix, before MoonSettings.
constexpr size_t LegacySettingsV3Size=208;
static_assert(offsetof(Settings,moon)==LegacySettingsV3Size);
static_assert(offsetof(Settings,moonExtra)==928);
static_assert(offsetof(Settings,moonExtra)+offsetof(MoonExtended,cacheEnabled)==5056);
static_assert(offsetof(Settings,moonRoute)==18936);
constexpr size_t LegacySettingsV7Size=offsetof(Settings,strimer);
static_assert(LegacySettingsV7Size==19068);
struct LegacyStrimerSettingsV8 {uint32_t mode;Profile studio;};
static_assert(sizeof(LegacyStrimerSettingsV8)==44);
constexpr size_t LegacySettingsV8Size=offsetof(Settings,strimer)+sizeof(LegacyStrimerSettingsV8);
static_assert(LegacySettingsV8Size==19112);
struct LegacyStrimerSettingsV9 {uint32_t mode;Profile studio;uint32_t audioReactiveMeteor;};
static_assert(sizeof(LegacyStrimerSettingsV9)==48);
constexpr size_t LegacySettingsV9Size=offsetof(Settings,strimer)+sizeof(LegacyStrimerSettingsV9);
static_assert(LegacySettingsV9Size==19116);
constexpr size_t LegacySettingsV10Size=offsetof(Settings,strimer)+offsetof(StrimerSettings,studioMatrixMode);
static_assert(LegacySettingsV10Size==19464);
inline Profile MigrateProfile(const LegacyProfileV2& p){
    Profile out{p.effect,p.red,p.green,p.blue,p.brightness,p.speed,p.sensitivity,p.direction};
    // Music B previously used the chosen color; A/C/D previously used rainbow.
    out.musicRainbow=p.effect==11?0:1;return out;
}
inline bool DecodeSettings(const void* bytes,size_t size,Settings& result,bool& migrated){
    migrated=false;if(size<sizeof(DiskHeader))return false;
    DiskHeader header;std::memcpy(&header,bytes,sizeof(header));
    if(header.magic!=Magic||size!=sizeof(header)+header.size)return false;
    const auto* payload=static_cast<const uint8_t*>(bytes)+sizeof(header);
    if(header.checksum!=SettingsChecksum(payload,header.size))return false;
    Settings value;
    if(header.version==Version&&header.size==sizeof(Settings))std::memcpy(&value,payload,sizeof(value));
    else if(header.version==10&&header.size==LegacySettingsV10Size){std::memcpy(&value,payload,LegacySettingsV10Size);migrated=true;}
    else if(header.version==9&&header.size==LegacySettingsV9Size){std::memcpy(&value,payload,LegacySettingsV9Size);migrated=true;}
    else if(header.version==8&&header.size==LegacySettingsV8Size){std::memcpy(&value,payload,LegacySettingsV8Size);migrated=true;}
    else if(header.version==7&&header.size==LegacySettingsV7Size){std::memcpy(&value,payload,LegacySettingsV7Size);migrated=true;}
    else if(header.version==6&&header.size==18936){std::memcpy(&value,payload,18936);migrated=true;}
    else if(header.version==5&&header.size==5056){std::memcpy(&value,payload,5056);value.moonExtra.boot.effect=10;migrated=true;}
    else if(header.version==4&&header.size==928){std::memcpy(&value,payload,928);value.moonExtra.sync=value.moonExtra.merge=value.moon.preset;for(int i=0;i<10;i++)value.moonExtra.ports[i].regions[5]=value.moon.ports[i];migrated=true;}
    else if(header.version==3&&header.size==LegacySettingsV3Size){
        std::memcpy(&value,payload,LegacySettingsV3Size);migrated=true;
        // Moon remains detached until the user explicitly applies a hub mode.
    }
    else if(header.version==2&&header.size==sizeof(LegacySettingsV2)){
        LegacySettingsV2 old;std::memcpy(&old,payload,sizeof(old));
        value.enabled=old.enabled;value.performance=old.performance;value.synchronized=old.synchronized;
        value.targetMask=old.targetMask;value.space=old.space;
        value.global=MigrateProfile(old.global);value.gpu=MigrateProfile(old.gpu);
        value.ram=MigrateProfile(old.ram);value.pcb=MigrateProfile(old.pcb);
        value.gpuX=old.gpuX;value.gpuY=old.gpuY;value.ramX=old.ramX;value.ramY=old.ramY;
        value.pcbX=old.pcbX;value.pcbY=old.pcbY;value.pcbZoneMask=old.pcbZoneMask;
        migrated=true;
    } else return false;
    // Retire the host Merge experiment without discarding independent RGB,
    // native hub presets, per-effect caches, fan settings or boot policy.
    if(value.moon.mode==4){
        if(header.version!=7||value.moon.perPort!=2||value.moon.preset.effect>9||value.moon.preset.effect<0){migrated=false;return false;}
        value.moon.mode=1;migrated=true;
    }
    if(!ValidSettings(value)){migrated=false;return false;}
    const MoonRoute retired{};if(std::memcmp(&value.moonRoute,&retired,sizeof(retired))){value.moonRoute=retired;migrated=true;}
    if(migrated)InitializeMoonCaches(value.moon,value.moonExtra);result=value;return true;
}
}
