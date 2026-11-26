// Service state checks only: rejected retired requests never access hardware.
#define wmain RetirementServiceEntryUnused
#include "../src/service.cpp"
#undef wmain
int main(){
    int checks=0,failures=0;auto check=[&](bool ok,const char*text){checks++;if(!ok){failures++;printf("FAIL %s\n",text);}};
    current={};current.moon.mode=2;current.global.effect=14;current.global.sensitivity=20;current.pcb.enabled=0;
    const auto before=current;Request q{};q.command=Command::MoonRoute;q.control.port=1;q.control.field=3;
    auto response=Handle(q);check(!response.ok,"retired assignment command rejected");
    check(!memcmp(&before,&current,sizeof(before)),"rejected route leaves Luma Sync and all RGB profiles unchanged");
    q.command=Command::MoonApply;q.settings=current;q.settings.moon.mode=4;q.settings.moon.perPort=2;q.settings.moon.preset.effect=2;
    response=Handle(q);check(!response.ok,"retired PC Merge apply rejected before hardware access");
    check(!memcmp(&before,&current,sizeof(before)),"rejected host mode preserves running configuration");
    q.command=Command::IdentifyRgb;q.control.port=3;response=Handle(q);check(!response.ok,"retired slot-cluster identification rejected");
    Settings legacy=current;legacy.moonRoute.gpuPort=legacy.moonRoute.ramPort=1;legacy.moonRoute.layoutValid=1;
    check(RefreshRoute(legacy)&&legacy.moonRoute.gpuPort==-1&&legacy.moonRoute.ramPort==-1&&!legacy.moonRoute.layoutValid,"reserved virtual fields are cleared");
    check(!RefreshRoute(legacy),"clearing inactive virtual fields is idempotent");
    legacy.global.effect=9;check(WantsImmerse(legacy),"normal RGB Immerse retains its actual dependency");
    printf("Mooncenter retired feature: %d checks, %d failures\n",checks,failures);return failures?1:0;
}
