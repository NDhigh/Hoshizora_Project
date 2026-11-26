#include "../src/pilot_metrics.h"
#include <iostream>
int main(){using namespace hoshizora::pilot;auto before=SampleProcess(0);Sleep(100);auto during=SampleProcess(3);auto after=SampleProcess(5);
 bool ok=before.valid&&during.valid&&after.valid&&before.phase==0&&during.phase==3&&after.phase==5&&during.timeMs>=before.timeMs+90&&after.cpu100ns>=before.cpu100ns&&before.privateBytes&&before.workingSetBytes&&before.handles&&before.threads;
 std::cout<<(ok?"PASS":"FAIL")<<" actual Windows process counters carry baseline/during/after phases and validity; no device open or write.\n";return ok?0:1;
}
