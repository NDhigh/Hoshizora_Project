#include "../src/mooncenter_import.h"
#include <iostream>
#include <sstream>
#include <cstring>
#include <cstdlib>

namespace {
int checks=0;
void require(bool ok,const char* label){++checks;if(!ok){std::cerr<<"FAIL: "<<label<<"\n";std::exit(1);}}
std::string row(int speed=3,int brightness=153){return "["+std::to_string(speed)+",1,"+std::to_string(brightness)+",255,0,0,0,255,0,0,0,255,255,255,255]";}
std::string config(){std::string rows="[";for(int i=0;i<30;i++){if(i)rows+=",";rows+=row(i%6+1,i+100);}rows+="]";return "{\"ver\":7,\"fan_dan_sync_chuji\":"+rows+",\"fan_qun_async\":"+rows+",\"fan_dan\":[[[[9,8,7]]]]}";}
std::string memory(int page=0,int model=1,int effect=2,int category=4,int off=0){
    std::ostringstream s;s<<"{\"ver\":14,\"fan_argb_button_model_index\":"<<model<<",\"fan_basic_effect\":14,\"fan_advanced_effect\":["<<page<<",9,"<<effect<<",0,0,0,0,0,0,0,0,0,0,"<<off<<"],\"MCU_C_FLAG\":[0,1],\"gaoji_ten_dengxiao_leixing\":[";
    for(int i=0;i<10;++i){if(i)s<<',';s<<'['<<category<<",3,5]";}s<<"],\"ARGB_TEN_MODEL1\":[";
    for(int p=0;p<10;p++){if(p)s<<',';s<<'[';for(int r=0;r<6;r++){if(r)s<<',';s<<'['<<(p+5)<<",3,1,153,255,0,0,0,255,0,0,0,255,255,255,255]";}s<<']';}s<<"]}";return s.str();
}
}
int main(int argc,char**argv){
    using namespace rgb;MoonSettings out;std::wstring message;const auto cfg=config();
    require(ParseMoonSettings(memory(),cfg,out,message),"shared import");
    require(out.mode==1&&out.perPort==0&&out.portMask==1023&&out.preset.effect==14&&out.preset.speed==3&&out.preset.brightness==114,"shared native index and parameter mapping");
    require(out.preset.colors[0]==255&&out.preset.colors[1]==0&&out.preset.colors[10]==255,"four colors preserved");
    require(ParseMoonSettings(memory(2),cfg,out,message)&&out.perPort==2&&out.preset.effect==2&&out.preset.brightness==102,"merged import");
    require(ParseMoonSettings(memory(3),cfg,out,message)&&out.perPort==2&&message.find(L"non-lighting")!=std::wstring::npos,"fan page selects explicitly labeled stored merged draft");
    require(ParseMoonSettings(memory(4),cfg,out,message)&&out.perPort==2,"settings page does not misuse selected port index9");
    require(ParseMoonSettings(memory(0,0),cfg,out,message)&&out.perPort==2,"system page stored merged fallback");
    require(ParseMoonSettings(memory(1),cfg,out,message)&&out.perPort==1&&out.ports[0].effect==5&&out.ports[9].effect==14,"ten classic per-port presets");
    require(ParseMoonSettings(memory(0,1,2,4,1),cfg,out,message)&&out.enabled==0,"saved LED power off");
    auto unchanged=out;
    auto reject=[&](std::string m,std::string c,const char* label){require(!ParseMoonSettings(m,c,out,message),label);require(!std::memcmp(&out,&unchanged,sizeof(out)),"failure leaves draft unchanged");};
    reject(memory(1,1,2,3),cfg,"regional layered preset refused");
    reject(memory(0,2),cfg,"canvas preset refused");
    reject(memory(0)+"extra",cfg,"trailing data rejected");
    reject(memory(),"{\"ver\":7,\"ver\":7}","duplicate root key rejected");
    reject(memory(),"{\"ver\":7,\"unknown\":{\"x\":0,\"x\":1}}","duplicate skipped key rejected");
    reject(memory(),"{\"ver\":7,\"unknown\":1e999}","nonfinite number rejected");
    reject(memory(),"{\"ver\":7,\"unknown\":01}","invalid JSON number rejected");
    reject(memory(),"{\"ver\":7,\"unknown\":\"\\uD800\"}","unpaired surrogate rejected");
    reject(memory(),"{\"ver\":7,\"unknown\":\"\xFF\"}","invalid UTF8 rejected");
    reject(memory(),std::string(1024*1024+1,' '),"oversized config rejected");
    std::string deep="{\"ver\":7,\"unknown\":"+std::string(25,'[')+"0"+std::string(25,']')+"}";
    reject(memory(),deep,"excessive nesting rejected");
    auto wrongVersion=memory();wrongVersion.replace(wrongVersion.find("14"),2,"15");reject(wrongVersion,cfg,"unknown schema rejected");
    auto badRange=cfg;badRange.replace(badRange.find("[3,1,114"),8,"[0,1,114");reject(memory(),badRange,"zero native speed rejected");
    auto fractional=memory();fractional.replace(fractional.find("\"fan_basic_effect\":14"),21,"\"fan_basic_effect\":1.5");reject(fractional,cfg,"fractional effect rejected");
    require(ParseMoonSettings("\xEF\xBB\xBF"+memory(),cfg,out,message),"UTF8 BOM accepted");
    std::string history="[";for(int region=0;region<6;region++){if(region)history+=",";history+="[";for(int effect=0;effect<30;effect++){if(effect)history+=",";history+="[";for(int port=0;port<10;port++){if(port)history+=",";history+=row(port%6+1,region*20+effect);}history+="]";}history+="]";}history+="]";
    auto complete=cfg;complete.replace(complete.find("[[[[9,8,7]]]]"),std::strlen("[[[[9,8,7]]]]"),history);MoonExtended extra;
    require(ParseMoonSettings(memory(1,1,2,3),complete,out,message,&extra),"all regional and per-effect histories import");
    require(extra.cacheEnabled&&extra.syncCache[14].brightness==114&&extra.mergeCache[9].brightness==109,"Sync and Merge caches use separate wire IDs");
    require(extra.asyncCache[9][5][14].brightness==114&&extra.asyncCache[9][5][14].speed==4,"Async cache indices are port-region-effect");
    auto sentinel=extra;auto preserved=out;require(!ParseMoonSettings(memory(1),cfg,out,message,&extra),"incomplete effect history rejected");
    require(!std::memcmp(&sentinel,&extra,sizeof(extra))&&!std::memcmp(&preserved,&out,sizeof(out)),"failed full import is transactional");
    if(argc>1&&!std::strcmp(argv[1],"--live-read")){
        MoonStatus status;status.connected=1;status.leds[0]=123;status.order[0]=7;
        require(ImportMoonSettings(out,status,message),"real PC config read-only import");
        require(ValidMoonSettings(out)&&status.imported==1&&status.connected==1&&status.leds[0]==123&&status.order[0]==7,"import preserves live topology");
        MoonExtended extended;require(ImportMoonSettings(out,status,message,&extended),"extended live PC import");
        require(ValidMoonExtended(extended)&&extended.asyncEnabled&&!extended.fan.managed,"all regional drafts imported without fan ownership");
        std::wcout<<L"Live draft: mode="<<out.mode<<L" grouping="<<out.perPort<<L" effect="<<out.preset.effect<<L" speed="<<out.preset.speed<<L" brightness="<<out.preset.brightness<<L"\n"<<message<<L"\n";
    }
    std::cout<<"PASS Mooncenter import "<<checks<<" checks\n";return 0;
}
