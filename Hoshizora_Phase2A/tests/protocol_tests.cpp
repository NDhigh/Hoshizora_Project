#include "../src/protocol.h"
#include "../src/settings_storage.h"
#include <cstdio>
#include <limits>
int failures=0;
#define CHECK(x) do{if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);failures++;}}while(0)
int wmain(){
    using namespace rgb;Settings s;CHECK(ValidSettings(s));
    for(int mode=0;mode<=17;mode++){s.global.effect=mode;CHECK(ValidSettings(s)==(mode!=12));}
    s.global.effect=18;CHECK(!ValidSettings(s));s.global.effect=-1;CHECK(!ValidSettings(s));s={};
    s.global.red=256;CHECK(!ValidSettings(s));s.global.red=-1;CHECK(!ValidSettings(s));s={};
    s.ram.brightness=101;CHECK(!ValidSettings(s));s={};s.gpu.sensitivity=101;CHECK(!ValidSettings(s));s={};
    s.global.speed=6;CHECK(!ValidSettings(s));s.global.speed=0;CHECK(!ValidSettings(s));s={};s.global.direction=2;CHECK(!ValidSettings(s));s={};
    s.targetMask=0;CHECK(!ValidSettings(s));s.targetMask=8;CHECK(!ValidSettings(s));s.targetMask=4;CHECK(ValidSettings(s));s.targetMask=7;CHECK(ValidSettings(s));s={};
    s.pcbZoneMask=0;CHECK(!ValidSettings(s));s={};s.pcb.effect=12;CHECK(!ValidSettings(s));s={};
    s.gpuX=101;CHECK(!ValidSettings(s));s={};s.ramY=-1;CHECK(!ValidSettings(s));s={};
    s.enabled=2;CHECK(!ValidSettings(s));s={};s.space=2;CHECK(!ValidSettings(s));
    s={};s.pcb.enabled=0;CHECK(ValidSettings(s));s.pcb.enabled=2;CHECK(!ValidSettings(s));
    s={};s.ram.musicRainbow=0;CHECK(ValidSettings(s));s.ram.musicRainbow=-1;CHECK(!ValidSettings(s));s.ram.musicRainbow=2;CHECK(!ValidSettings(s));
    // Decode the actual old layout and preserve each profile's first 8 fields.
    struct LegacyDisk {DiskHeader header;LegacySettingsV2 value;};
    LegacyDisk old{};old.header.version=2;old.header.size=sizeof(old.value);
    old.value={1,0,1,7,0,{14,244,246,250,100,1,60,1},{1,255,0,0,50,3,50,0},{11,236,170,153,80,3,50,0},{1,236,72,153,0,3,50,0},50,75,70,25,25,40,64};
    old.header.checksum=SettingsChecksum(&old.value,sizeof(old.value));
    Settings decoded;bool migrated=false;CHECK(DecodeSettings(&old,sizeof(old),decoded,migrated));CHECK(migrated);
    CHECK(decoded.global.effect==14&&decoded.global.sensitivity==60&&decoded.global.musicRainbow==1);
    CHECK(decoded.pcb.brightness==0&&decoded.pcb.enabled==1&&decoded.pcbZoneMask==64);
    CHECK(decoded.ram.musicRainbow==0&&decoded.ram.red==236&&decoded.ram.green==170);
    CHECK(decoded.targetMask==7&&decoded.gpuX==50&&decoded.ramY==25);
    CHECK(decoded.moon.mode==0);
    struct V3Disk {DiskHeader header;uint8_t value[LegacySettingsV3Size];};
    V3Disk v3{};v3.header.version=3;v3.header.size=LegacySettingsV3Size;
    decoded.pcb.enabled=0;decoded.global.musicRainbow=0;
    std::memcpy(v3.value,&decoded,LegacySettingsV3Size);v3.header.checksum=SettingsChecksum(v3.value,sizeof(v3.value));
    Settings fromV3;CHECK(DecodeSettings(&v3,sizeof(v3),fromV3,migrated)&&migrated);
    CHECK(!std::memcmp(&fromV3,&decoded,LegacySettingsV3Size)&&fromV3.moon.mode==0);
    v3.value[3]^=1;CHECK(!DecodeSettings(&v3,sizeof(v3),fromV3,migrated));
    struct V4Disk {DiskHeader header;uint8_t value[928];};V4Disk v4{};v4.header.version=4;v4.header.size=928;
    decoded.moon.mode=2;decoded.moon.perPort=2;decoded.moon.preset.effect=8;decoded.moon.ports[3].colors[0]=17;
    std::memcpy(v4.value,&decoded,928);v4.header.checksum=SettingsChecksum(v4.value,928);Settings fromV4;
    CHECK(DecodeSettings(&v4,sizeof(v4),fromV4,migrated)&&migrated);CHECK(!std::memcmp(&fromV4,&decoded,928));
    CHECK(fromV4.moonExtra.merge.effect==8&&fromV4.moonExtra.ports[3].regions[5].colors[0]==17&&!fromV4.moonExtra.fan.managed);
    struct V5Disk {DiskHeader header;uint8_t value[5056];};V5Disk v5{};v5.header.version=5;v5.header.size=5056;
    std::memcpy(v5.value,&fromV4,5056);v5.header.checksum=SettingsChecksum(v5.value,5056);Settings fromV5;
    CHECK(DecodeSettings(&v5,sizeof(v5),fromV5,migrated)&&migrated);CHECK(!std::memcmp(&fromV5,&fromV4,5056)&&fromV5.moonExtra.cacheEnabled);
    CHECK(fromV5.moonExtra.asyncCache[3][5][fromV5.moonExtra.ports[3].regions[5].effect].colors[0]==17);
    auto invalidExtra=fromV5.moonExtra;invalidExtra.boot.effect=1;CHECK(!ValidMoonExtended(invalidExtra));invalidExtra=fromV5.moonExtra;invalidExtra.asyncCache[9][5][14].speed=0;CHECK(!ValidMoonExtended(invalidExtra));
    for(int i=0;i<=MoonNativeEffectMaximum;++i){MoonSettings m;m.preset.effect=i;CHECK(ValidMoonSettings(m));}
    MoonSettings bad;bad.mode=5;CHECK(!ValidMoonSettings(bad));bad.mode=4;CHECK(!ValidMoonSettings(bad));bad.perPort=2;CHECK(!ValidMoonSettings(bad));bad.preset.effect=10;CHECK(!ValidMoonSettings(bad));bad={};bad.portMask=0;CHECK(!ValidMoonSettings(bad));
    bad={};bad.preset.effect=15;CHECK(!ValidMoonSettings(bad));bad={};bad.ports[9].colors[11]=256;CHECK(!ValidMoonSettings(bad));
    DiskSettings disk{};disk.value=decoded;disk.value.pcb.enabled=0;disk.value.global.musicRainbow=0;
    disk.header.checksum=SettingsChecksum(&disk.value,sizeof(disk.value));
    CHECK(DecodeSettings(&disk,sizeof(disk),decoded,migrated)&&!migrated);
    CHECK(!decoded.pcb.enabled&&!decoded.global.musicRainbow);
    Settings sentinel=decoded;
    CHECK(!DecodeSettings(&disk,sizeof(disk)-1,decoded,migrated));CHECK(!std::memcmp(&sentinel,&decoded,sizeof(decoded)));
    disk.header.version=99;CHECK(!DecodeSettings(&disk,sizeof(disk),decoded,migrated));disk.header.version=Version;
    disk.value.ram.red^=1;CHECK(!DecodeSettings(&disk,sizeof(disk),decoded,migrated));
    old.value.gpu.speed=0;old.header.checksum=SettingsChecksum(&old.value,sizeof(old.value));CHECK(!DecodeSettings(&old,sizeof(old),decoded,migrated));
    CHECK(static_cast<int>(Effect::MusicA)==10);CHECK(static_cast<int>(Effect::MusicB)==11);
    CHECK(sizeof(Request)<32768);CHECK(sizeof(Response)<65536);
    struct V6Disk {DiskHeader header;uint8_t value[18936];};V6Disk v6{};v6.header.version=6;v6.header.size=18936;
    Settings prior{};InitializeMoonCaches(prior.moon,prior.moonExtra);prior.global.musicRainbow=0;prior.pcb.enabled=0;
    prior.moonExtra.asyncCache[8][4][13].colors[7]=49;
    std::memcpy(v6.value,&prior,18936);v6.header.checksum=SettingsChecksum(v6.value,18936);Settings fromV6;
    CHECK(DecodeSettings(&v6,sizeof(v6),fromV6,migrated)&&migrated);CHECK(!std::memcmp(&fromV6,&prior,18936));
    CHECK(fromV6.moonRoute.gpuPort==-1&&fromV6.moonRoute.ramPort==-1&&!fromV6.moonRoute.layoutValid);
    fromV6.moonRoute.gpuPort=10;CHECK(!ValidSettings(fromV6));fromV6.moonRoute.gpuPort=-2;CHECK(!ValidSettings(fromV6));
    fromV6.moonRoute.gpuPort=fromV6.moonRoute.ramPort=1;CHECK(ValidSettings(fromV6));fromV6.moonRoute.layoutValid=1;CHECK(!ValidSettings(fromV6));
    for(int i=0;i<10;i++){fromV6.moonRoute.order[i]=i;fromV6.moonRoute.leds[i]=10;}CHECK(ValidSettings(fromV6));
    fromV6.moonRoute.direction[0]=2;CHECK(!ValidSettings(fromV6));
    struct V7Disk {DiskHeader header;uint8_t value[LegacySettingsV7Size];};
    V7Disk retired{};retired.header.version=7;retired.header.size=LegacySettingsV7Size;
    Settings retiredValue=prior;retiredValue.moon.mode=4;retiredValue.moon.perPort=2;retiredValue.moon.preset.effect=2;
    retiredValue.moonRoute.gpuPort=retiredValue.moonRoute.ramPort=1;
    auto prepareV7=[&](){std::memcpy(retired.value,&retiredValue,LegacySettingsV7Size);retired.header.checksum=SettingsChecksum(retired.value,LegacySettingsV7Size);};
    prepareV7();Settings replacement;CHECK(DecodeSettings(&retired,sizeof(retired),replacement,migrated)&&migrated);
    CHECK(replacement.moon.mode==1&&replacement.moonRoute.gpuPort==-1&&replacement.moonRoute.ramPort==-1);
    Settings expected=retiredValue;expected.moon.mode=1;expected.moonRoute={};CHECK(!std::memcmp(&replacement,&expected,sizeof(expected)));
    retiredValue.moon.mode=2;prepareV7();
    CHECK(DecodeSettings(&retired,sizeof(retired),replacement,migrated)&&migrated&&replacement.moon.mode==2);
    CHECK(!std::memcmp(&replacement,&retiredValue,offsetof(Settings,moonRoute)));
    retiredValue.moon.mode=4;retiredValue.moon.perPort=0;prepareV7();
    CHECK(!DecodeSettings(&retired,sizeof(retired),replacement,migrated));
    // Strimer v10 Native / MotherboardSync validation & V9 migration
    Settings sv9Source{};sv9Source.strimer.mode=1;sv9Source.strimer.studio.effect=16;sv9Source.strimer.audioReactiveMeteor=1;
    struct V9Disk {DiskHeader header;uint8_t value[LegacySettingsV9Size];};V9Disk v9{};v9.header.version=9;v9.header.size=LegacySettingsV9Size;
    std::memcpy(v9.value,&sv9Source,LegacySettingsV9Size);v9.header.checksum=SettingsChecksum(v9.value,LegacySettingsV9Size);
    Settings fromV9{};CHECK(DecodeSettings(&v9,sizeof(v9),fromV9,migrated)&&migrated);
    CHECK(fromV9.strimer.mode==1&&fromV9.strimer.audioReactiveMeteor==1&&fromV9.strimer.channelMask==3&&ValidSettings(fromV9));
    // V10 -> V11 migration & studioMatrixMode validation
    Settings sv10Source{};sv10Source.strimer.mode=static_cast<uint32_t>(StrimerMode::Studio);sv10Source.strimer.studio.effect=14;sv10Source.strimer.channelMask=2;
    struct V10Disk {DiskHeader header;uint8_t value[LegacySettingsV10Size];};V10Disk v10{};v10.header.version=10;v10.header.size=LegacySettingsV10Size;
    std::memcpy(v10.value,&sv10Source,LegacySettingsV10Size);v10.header.checksum=SettingsChecksum(v10.value,LegacySettingsV10Size);
    Settings fromV10{};CHECK(DecodeSettings(&v10,sizeof(v10),fromV10,migrated)&&migrated);
    CHECK(fromV10.strimer.mode==1&&fromV10.strimer.studio.effect==14&&fromV10.strimer.channelMask==2&&fromV10.strimer.studioMatrixMode==0&&ValidSettings(fromV10));
    Settings sn{};sn.strimer.mode=static_cast<uint32_t>(StrimerMode::Native);sn.strimer.scope[1]=1;sn.strimer.complete[0].mode=33;sn.strimer.individual[8].mode=32;CHECK(ValidSettings(sn));
    sn.strimer.studioMatrixMode=37;CHECK(ValidSettings(sn));
    sn.strimer.studioMatrixMode=24;CHECK(ValidSettings(sn));
    sn.strimer.studioMatrixMode=99;CHECK(!ValidSettings(sn));
    sn.strimer.studioMatrixMode=256u+37u;CHECK(!ValidSettings(sn));
    sn.strimer.studioMatrixMode=0;
    sn.strimer.complete[0].mode=5;CHECK(!ValidSettings(sn));sn.strimer.complete[0].mode=33;
    sn.strimer.individual[8].mode=33;CHECK(!ValidSettings(sn));sn.strimer.individual[8].mode=32;
    sn.strimer.channelMask=0;CHECK(!ValidSettings(sn));sn.strimer.channelMask=3;sn.strimer.mode=4;CHECK(!ValidSettings(sn));
    printf("Protocol validation: %s (%d failures)\n",failures?"FAIL":"PASS",failures);return failures?1:0;
}
