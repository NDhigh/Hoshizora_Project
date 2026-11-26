#pragma once
// Display-only state. It never owns a hardware connection or changes a profile.
namespace hoshi {
struct CommandEvidence {
 bool attempted=false, replied=false, accepted=false;
 unsigned command=0;
 SYSTEMTIME when{};
 std::wstring message;
 void Begin(unsigned id){attempted=true;replied=accepted=false;command=id;message=L"Waiting for service response";GetLocalTime(&when);}
 void Complete(bool transport,bool ok,const std::wstring& detail){replied=transport;accepted=transport&&ok;message=detail;}
 std::wstring Label() const {
  if(!attempted)return L"No hardware command sent in this session";
  if(!replied)return L"Command not confirmed by service";
  return accepted?L"Service accepted command · optical result unverified":L"Service rejected command · inspect response";
 }
};
inline bool ReadOnlyCommand(rgb::Command c){return c==rgb::Command::Status||c==rgb::Command::Diagnostics;}
}
