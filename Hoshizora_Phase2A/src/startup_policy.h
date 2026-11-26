#pragma once
#include <windows.h>
namespace hoshizora {
struct StartupState { DWORD type=SERVICE_DEMAND_START;bool delayed=false; };
inline bool operator==(const StartupState&a,const StartupState&b){return a.type==b.type&&a.delayed==b.delayed;}
struct StartupResult { bool ok=false,changed=false,rolledBack=false;DWORD error=ERROR_SUCCESS; };
// Service configuration only. This transaction has no Start/Stop/Apply method.
// API implementations are Windows SCM or an offline fake in tests.
template<class Api> StartupResult ConfigureServiceStartup(Api& api,bool enabled){
 StartupState before;if(!api.Read(before))return {false,false,false,api.Error()};
 const StartupState wanted{static_cast<DWORD>(enabled?SERVICE_AUTO_START:SERVICE_DEMAND_START),enabled};
 if(before==wanted)return {true,false,false,ERROR_SUCCESS};
 bool ok=api.SetType(wanted.type)&&api.SetDelayed(wanted.delayed);
 StartupState observed;if(ok)ok=api.Read(observed)&&observed==wanted;
 if(ok)return {true,true,false,ERROR_SUCCESS};
 DWORD error=api.Error();if(error==ERROR_SUCCESS)error=ERROR_INVALID_DATA;
 // Windows ignores delayed-auto-start unless the type is AUTO_START. Restore
 // that type first when needed, then the flag and original type. No Start/Stop.
 bool restored=true;
 if(before.delayed)restored=api.SetType(SERVICE_AUTO_START)&&restored;
 restored=api.SetDelayed(before.delayed)&&restored;
 restored=api.SetType(before.type)&&restored;
 StartupState final;restored=api.Read(final)&&final==before&&restored;
 return {false,true,restored,error};
}
}
