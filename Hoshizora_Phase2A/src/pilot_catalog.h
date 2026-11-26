#pragma once
#include "pilot_identity.h"
#include "hoshizora_registry.h"
#include "lianli_strimer_backend.h"
namespace hoshizora::pilot {
struct Candidate {Identity identity;DeviceRecord record;std::wstring readScope,trialScope;unsigned defaultRegion=6;std::vector<std::wstring> regionNames;};
inline std::string Text8(const std::wstring&w){int n=WideCharToMultiByte(CP_UTF8,0,w.data(),(int)w.size(),nullptr,0,nullptr,nullptr);std::string s(n,' ');WideCharToMultiByte(CP_UTF8,0,w.data(),(int)w.size(),s.data(),n,nullptr,nullptr);return s;}
// Adapter provider registration point, not a global device whitelist. Other
// standard/vendor providers return the same Candidate and LightingAdapter data.
inline std::vector<Candidate> DiscoverCandidates(std::wstring&error){
 std::vector<Candidate> out;for(const auto&id:Discover(error)){
  Candidate c;c.identity=id;auto&d=c.record;d.deviceId=Text8(id.Id());d.physicalId=d.deviceId;d.adapterId="hoshizora.asrock.static";d.adapterVersion="0.1.0";d.protocolFamily="ASRock HID65";d.publicIdentity="USB VID_26CE&PID_01A2";d.name="ASRock HID lighting candidate";d.identityVerified=id.descriptorVerified;d.support=SupportClass::Experimental;d.capabilitySource=CapabilitySource::BackendImplementation;d.lighting.flags=OnOff|SingleColor|Rgb|BrightnessContinuous;d.lighting.zones=1;d.lighting.maxUpdatesPerSecond=0;d.connection=ConnectionState::DetectedUnsupported;
  c.readScope=L"Open this exact HID interface exclusively and query configuration tables 2, 3 and 1 with known 0x14 reports. Then release the handle. No RGB, fan, topology or boot-memory command.";
  c.trialScope=L"Query those tables, send one static RGB command to one returned zone, hold for 15 seconds, then submit OFF to that same zone and release the handle. The current live effect cannot be read back: OFF is an agreed baseline, not an exact restoration of the previous effect. No fan, firmware, boot-memory, reset or topology commands.";
  c.regionNames={L"RGB header 1",L"RGB header 2",L"ARGB header 1",L"ARGB header 2",L"PCH",L"IO cover",L"PCB (mapping unverified)",L"ARGB3 / Audio"};out.push_back(std::move(c));
 }
 std::wstring moonError;for(const auto&id:Discover(moonError,0x1a86,0xfe05,0xff00)){
  Candidate c;c.identity=id;c.defaultRegion=0;c.regionNames={L"All connected hub RGB outputs"};auto&d=c.record;d.deviceId=Text8(id.Id());d.physicalId=d.deviceId;d.adapterId="hoshizora.coolmoon.static";d.adapterVersion="0.1.0";d.protocolFamily="Coolmoon V10 HID65";d.publicIdentity="USB VID_1A86&PID_FE05";d.name="Coolmoon HID lighting candidate";d.identityVerified=id.descriptorVerified;d.support=SupportClass::Experimental;d.capabilitySource=CapabilitySource::BackendImplementation;d.lighting.flags=OnOff|SingleColor|Rgb|BrightnessContinuous;d.lighting.zones=1;d.lighting.maxUpdatesPerSecond=0;d.connection=ConnectionState::DetectedUnsupported;
  c.readScope=L"Open this exact interface exclusively, query device information (0x00) and port metadata (0x01), then close it. No lighting, fan, count/order/topology, boot-memory, reset or pairing command.";
  c.trialScope=L"Query metadata and require V10 firmware 2.4.9. Change RGB ownership to native lighting (0xFD), send a native Static Color preset (0x03) to ALL connected hub RGB outputs, hold 15 seconds, then send brightness-zero Static Color to that same lighting group and release the handle. This includes fan/case lighting connected to the hub; PWM/fan control is NOT changed. Original live colors/phase cannot be read back; OFF is an agreed baseline. No boot memory, topology, LED count/order, reset, firmware or pairing operation.";out.push_back(std::move(c));
 }if(!moonError.empty()&&error.empty())error=moonError;
 std::wstring strimerError;for(const auto&id:Discover(strimerError,strimer::VendorId,strimer::ProductId,strimer::UsagePage,strimer::Usage)){
  if(!strimer::ExactIdentity(id))continue;
  Candidate c;c.identity=id;c.defaultRegion=0;
  for(unsigned port=0;port<strimer::PortCount;port++)c.regionNames.push_back(L"Channel "+std::to_wstring(port/strimer::PortsPerChannel+1)+L" · port "+std::to_wstring(port%strimer::PortsPerChannel+1)+L" (index "+std::to_wstring(port)+L")");
  c.regionNames.push_back(L"Channel 1 · all 6 ports / 12 LED strips (group)");
  auto&d=c.record;d.deviceId=Text8(id.Id());d.physicalId=d.deviceId;d.adapterId="hoshizora.lianli.strimer.static";d.adapterVersion=StrimerLightingAdapter::Version;
  d.protocolFamily="Lian Li Strimer HID report 0xE0";d.publicIdentity="USB VID_0CF2&PID_A200 / HID MI_01";d.name="Lian Li Strimer Plus V2 (12 logical ports)";
  d.identityVerified=true;d.support=SupportClass::Experimental;d.capabilitySource=CapabilitySource::BackendImplementation;d.lighting=StrimerLightingAdapter::Capabilities();d.connection=ConnectionState::DetectedUnsupported;
  c.readScope=L"Open only the exact Strimer Plus V2 HID MI_01 interface (VID_0CF2/PID_A200, Usage Page 0xFF72/Usage 0x00A1, report sizes 65/255/7). Send the vendor-documented channel-2 port-count query (feature report 0xE0 0x50 0x01), read the returned 4-or-6 port capacity, then release the interface. No lighting, firmware, port-settings, fan or PWM report. This query does not identify which physical output has a cable attached.";
  c.trialScope=L"Open only the exact Strimer Plus V2 HID MI_01 interface and query channel-2 port capacity. A single selected port sends to only that port. For the Channel 1 group, stage static effect/color settings on ports 1–6, then send one native multi-port enable report (0x2C, mask 0x003F) to the controller; hold 15 seconds from that accepted group-enable report, then stage native brightness-Off/black and submit the same group enable before release. The six settings/color frames are transported sequentially; activation uses one controller multi-port command. If any red staging write fails, do not enable the red group and make one bounded OFF staging/enable attempt; never retry red. The pre-existing effect/color and physical cable-to-port mapping are not readable; OFF is a baseline, not restoration. No Channel 2 port, firmware, topology, fan, PWM, driver or profile operation.";
  out.push_back(std::move(c));
 }if(!strimerError.empty()&&error.empty())error=strimerError;
 // Installed provider previews are deliberately unbound, not detected devices.
 for(int kind:{1,2}){
  Candidate c;c.identity.vid=c.identity.pid=0;c.identity.instance=L"unbound-provider-preview";c.defaultRegion=0;c.regionNames={L"No RGB controller bound"};
  auto&d=c.record;d.deviceId=d.physicalId=kind==1?"provider:colorful":"provider:lexar";d.adapterId=kind==1?"hoshizora.colorful.static":"hoshizora.lexar.static";d.adapterVersion="0.1.0";
  d.name=kind==1?"Colorful adapter preview (not detected)":"Lexar adapter preview (not detected)";d.publicIdentity="Unbound adapter provider; no device identity";d.protocolFamily="iGame SDK lighting ABI";
  d.support=SupportClass::Experimental;d.capabilitySource=CapabilitySource::BackendImplementation;d.lighting.flags=OnOff|Rgb|SingleColor|BrightnessContinuous;d.lighting.zones=1;d.connection=ConnectionState::DetectedUnsupported;out.push_back(std::move(c));
 }
 return out;
}
}
