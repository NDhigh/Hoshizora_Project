#pragma once
#include "hoshizora_registry.h"
#include <vector>
#include <cstdio>

namespace hoshizora {
// Public report deliberately omits physicalId, raw interface/parent paths,
// serials, user directory, machine name and account information. No network.
inline std::string JsonText(const std::string&s){std::string o="\"";for(unsigned char c:s){if(c=='"'||c=='\\'){o+='\\';o+=(char)c;}else if(c<32){char b[7];snprintf(b,7,"\\u%04x",c);o+=b;}else o+=(char)c;}return o+'"';}
inline std::string CompatibilityReport(const std::vector<DeviceRecord>&devices){
 std::string out="{\"schema\":1,\"product\":\"HOSHIZORA\",\"version\":\"0.3.0-beta.12\",\"privacy\":\"Local export only. Raw identities/serials/user paths omitted. No automatic upload.\",\"devices\":[";
 for(size_t i=0;i<devices.size();i++){if(i)out+=',';const auto&d=devices[i];out+="{\"reportDevice\":"+std::to_string(i+1)+",\"adapterId\":"+JsonText(d.adapterId)+",\"adapterVersion\":"+JsonText(d.adapterVersion)+",\"protocolFamily\":"+JsonText(d.protocolFamily)+",\"publicIdentity\":"+JsonText(d.publicIdentity)+",\"support\":"+JsonText(SupportLabel(d.support))+",\"capabilitySource\":"+std::to_string((int)d.capabilitySource)+",\"capabilityFlags\":"+std::to_string(d.lighting.flags)+",\"zones\":"+std::to_string(d.lighting.zones)+",\"maxUpdatesPerSecond\":"+std::to_string(d.lighting.maxUpdatesPerSecond)+",\"identityVerified\":"+(d.identityVerified?"true":"false")+",\"opticallyVerified\":"+(d.opticallyVerified?"true":"false")+",\"mockEvidence\":"+(d.evidence==EvidenceLevel::MockVerified?"true":"false")+"}";}
 return out+"]}\n";
}
}
