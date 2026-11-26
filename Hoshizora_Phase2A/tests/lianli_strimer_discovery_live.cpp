#include "../src/pilot_catalog.h"
#include <algorithm>
#include <iostream>

int main(){
 std::wstring error;const auto raw=hoshizora::pilot::Discover(error,hoshizora::pilot::strimer::VendorId,hoshizora::pilot::strimer::ProductId,hoshizora::pilot::strimer::UsagePage,hoshizora::pilot::strimer::Usage);
 std::wcout<<L"Exact HID matches="<<raw.size()<<L" error="<<error<<L"\n";
 for(const auto&id:raw)std::wcout<<L"verified="<<id.descriptorVerified<<L" usage="<<std::hex<<id.usagePage<<L":"<<id.usage<<std::dec<<L" report="<<id.inputBytes<<L"/"<<id.outputBytes<<L"/"<<id.featureBytes<<L" instance="<<id.instance<<L" parent="<<id.parent<<L" path="<<id.path<<L"\n";
 error.clear();const auto candidates=hoshizora::pilot::DiscoverCandidates(error);
 const auto found=std::find_if(candidates.begin(),candidates.end(),[](const auto&c){return c.record.adapterId=="hoshizora.lianli.strimer.static";});
 if(found==candidates.end()){std::wcerr<<L"Strimer candidate not found. "<<error<<L"\n";return 2;}
 const auto&id=found->identity;
 const bool valid=hoshizora::pilot::strimer::ExactIdentity(id)&&found->record.connection==hoshizora::ConnectionState::DetectedUnsupported&&
  !found->record.ownsLighting&&found->record.support==hoshizora::SupportClass::Experimental&&found->record.lighting.zones==1&&found->regionNames.size()==12;
 std::wcout<<L"Strimer candidate: "<<found->record.name.c_str()<<L"\n"
  <<L"VID/PID="<<std::hex<<id.vid<<L":"<<id.pid<<L" Usage="<<id.usagePage<<L":"<<id.usage<<std::dec
  <<L" reports input/output/feature="<<id.inputBytes<<L"/"<<id.outputBytes<<L"/"<<id.featureBytes<<L" ports="<<found->regionNames.size()<<L"\n";
 std::cout<<"Metadata-only discovery; no feature query, color report or hardware write. "<<(valid?"PASS":"FAIL")<<"\n";
 return valid?0:1;
}
