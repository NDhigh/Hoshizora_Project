#pragma once

#include "hoshizora_registry.h"
#include "lianli_strimer_protocol.h"
#include "pilot_identity.h"
#include "protocol.h"
#include <cwctype>
#include <string>

namespace hoshizora::pilot {
namespace strimer {
inline bool ExactIdentity(const Identity&id){
 if(!id.descriptorVerified||id.vid!=VendorId||id.pid!=ProductId||id.usagePage!=UsagePage||id.usage!=Usage||
    id.inputBytes!=InputReportBytes||id.outputBytes!=OutputReportBytes||id.featureBytes!=FeatureReportBytes||id.path.empty()||id.instance.empty()||id.parent.empty())return false;
 auto path=id.path;for(auto&c:path)c=static_cast<wchar_t>(towlower(c));return path.find(L"&mi_01#")!=std::wstring::npos;
}
}
class StrimerTransport {
public:
 virtual ~StrimerTransport()=default;
 virtual bool IsHardware()const{return false;}
 virtual bool Ready()const=0;
 virtual bool SetFeature(const strimer::FeatureReport&)=0;
 virtual bool WriteOutput(const strimer::OutputReport&)=0;
 virtual bool GetInput(strimer::InputReport&)=0;
 virtual void Close()=0;
};

class StrimerProtocolController {
 StrimerTransport& transport_;
 bool ConfigureColor(unsigned port,const std::array<uint8_t,3>&rgb,uint8_t brightness,std::wstring&why);
 void PaceWrite()const;
public:
 explicit StrimerProtocolController(StrimerTransport&transport):transport_(transport){}
 bool IsHardware()const{return transport_.IsHardware();}
 bool QueryChannel2PortCount(unsigned&count,std::wstring&why);
 bool QueryFirmwareVersion(unsigned&major,unsigned&minor,std::wstring&why);
 bool SetMotherboardSync(bool enable,std::wstring&why);
 bool ApplyNativeSettings(const rgb::StrimerSettings&settings,bool clearMbSync,std::wstring&why);
 bool ApplyStatic(unsigned port,const std::array<uint8_t,3>&rgb,std::wstring&why);
 bool ApplyOff(unsigned port,std::wstring&why);
 bool ApplyStaticPortsGroup(uint16_t portMask,const std::array<uint8_t,3>&rgb,std::wstring&why);
 bool ApplyOffPortsGroup(uint16_t portMask,std::wstring&why);
 bool ApplyPortsFrameDelta(const std::array<strimer::PortFrame,strimer::PortCount>&frames,uint16_t enableMask,uint16_t dirtyMask,bool configure,std::wstring&why,bool commitEnable=true);
 bool ApplyPortsFrameGroup(const std::array<strimer::PortFrame,strimer::PortCount>&frames,uint16_t portMask,bool configure,std::wstring&why);
 bool ApplyStaticChannel1Group(const std::array<uint8_t,3>&rgb,std::wstring&why);
 bool ApplyOffChannel1Group(std::wstring&why);
 bool ApplyChannel1FrameGroup(const std::array<strimer::PortFrame,strimer::PortsPerChannel>&frames,bool configure,std::wstring&why);
};

class StrimerLightingAdapter final:public LightingAdapter {
 StrimerProtocolController&controller_;std::string physical_;unsigned region_=strimer::PortCount;uint32_t portMask_=0;
 bool authorized_=false,used_=false,submitted_=false,offUsed_=false;
public:
 explicit StrimerLightingAdapter(StrimerProtocolController&controller):controller_(controller){}
 static constexpr const char* Version="0.2.0";
 const char*AdapterId()const override{return "hoshizora.lianli.strimer.static";}
 static LightingCapabilities Capabilities(){LightingCapabilities c;c.flags=OnOff|SingleColor|Rgb|BrightnessContinuous;c.zones=1;c.maxUpdatesPerSecond=0;return c;}
 void AuthorizeOnce(const std::string&physical,unsigned region){physical_=physical;region_=region;portMask_=strimer::PortMaskForRegion(region);authorized_=portMask_!=0;used_=submitted_=offUsed_=false;}
 void Revoke(){authorized_=false;submitted_=false;}
 bool Preview(const DeviceRecord&,const LightingOutput&,std::string&why)override;
 SubmitResult Submit(const DeviceRecord&,const LightingOutput&)override;
 bool BaselineOff(unsigned port,std::wstring&why);
};

class LianLiStrimerHidTransport final:public StrimerTransport {
 void*device_=reinterpret_cast<void*>(static_cast<intptr_t>(-1));
 void*writeEvent_=nullptr;
public:
 LianLiStrimerHidTransport()=default;~LianLiStrimerHidTransport()override{Close();}
 LianLiStrimerHidTransport(const LianLiStrimerHidTransport&)=delete;
 LianLiStrimerHidTransport&operator=(const LianLiStrimerHidTransport&)=delete;
 bool OpenExact(const Identity&,std::wstring&why);
 bool IsHardware()const override{return true;}
 bool Ready()const override;
 bool SetFeature(const strimer::FeatureReport&)override;
 bool WriteOutput(const strimer::OutputReport&)override;
 bool GetInput(strimer::InputReport&)override;
 void Close()override;
};
}
