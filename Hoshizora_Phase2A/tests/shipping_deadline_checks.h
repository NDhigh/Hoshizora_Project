// Included inside the shipping GUI self-test function. No physical SDK path.
{
 Reply raw;raw.hidDiagnosticsAvailable=true;raw.hidTransferCount=2;
 auto&tx=raw.hidTransfers[0];tx.write=tx.apiInvoked=true;tx.payloadBytes=65;tx.bytes[1]=0x14;
 auto&rx=raw.hidTransfers[1];rx.apiInvoked=rx.transferredKnown=true;rx.transferredBytes=rx.payloadBytes=3;rx.bytes[1]=0x14;rx.bytes[2]=2;rx.bytes[64]=0xaa;
 const auto serialized=HardwareHidDiagnosticsJson(raw);
 check(serialized.find("\"transferredBytes\":null")!=std::string::npos&&serialized.find("\"hex\":\"001402\"")!=std::string::npos&&serialized.find("aa\"")==std::string::npos,"raw HID JSON preserves unknown TX completion and excludes bytes outside completed RX span");
}
{
 Reply state;state.controllerStateReadRequested=true;state.controllerStateReadCount=1;state.ok=state.transportAccepted=true;
 auto&s=state.controllerStateReads[0];s.correlation=7;s.attempted=true;s.transportCompletedMs=100;s.startedMs=101;s.completedMs=600;s.firstHidTransfer=7;s.hidTransferCount=2;wcscpy_s(s.detail,L"Read failed; no retry");
 const auto serialized=HardwareControllerStateJson(state);
 check(serialized.find("\"requested\":true")!=std::string::npos&&serialized.find("\"attempted\":true,\"succeeded\":false")!=std::string::npos&&serialized.find("\"transportCompletedMs\":100")!=std::string::npos&&serialized.find("\"firstHidTransfer\":7")!=std::string::npos&&state.ok&&state.transportAccepted,"controller-state JSON separates failed query from accepted Lighting and retains pre-query transport time");
}
{
 auto client=std::make_shared<Client>();std::wstring why;Request q;q.operation=Operation::OpenSession;q.session=q.epoch=990;q.correlation=1;q.deadline=GetTickCount64()+60000;q.allowWrite=1;q.readControllerState=1;q.output.kind=OutputKind::RgbFrame;q.output.count=3;q.output.bytes[0]=51;
 Reply reply;bool opened=client->Open(true,why,true)&&client->Exchange(q,reply)&&reply.ok;
 DeviceRecord d;d.deviceId=d.physicalId="timed:shipping";d.adapterId=q.adapter;d.adapterVersion="test";d.connection=ConnectionState::Available;d.ownsLighting=true;d.lighting.flags=OnOff|Rgb|SingleColor|BrightnessContinuous;d.lighting.zones=1;
 auto adapter=std::make_shared<runtime::WorkerAdapter>(client,q);runtime::LightingSession timed;
 bool started=opened&&timed.Bind(d,adapter,{d.physicalId,d.adapterId,"test","mock",990})&&timed.Open()&&timed.Start(pilotProfile,1,15000);
 // No GUI message pump: neither a WM_TIMER nor agent action can complete OFF.
 const auto limit=GetTickCount64()+22000;while(started&&!timed.Timing().terminal&&GetTickCount64()<limit)Sleep(10);
 auto t=timed.Timing();check(started&&t.terminal&&t.automatic&&t.deadlineMet&&t.offAccepted,"15-second runtime deadline completes with no GUI message pump");
 check(t.releaseAcknowledged&&t.resourcesReleased&&t.workerExited&&timed.Inspect(0).attempts==2,"timed shipping worker acknowledges Release, exits, and receives exactly Start plus OFF");
 auto terminal=adapter->Inspect();uint64_t initialSubmit=0,initialComplete=0,offSubmit=0,offComplete=0,releaseAck=0,exitAt=0,prior=0;bool monotonic=true;
 check(terminal.controllerStateReadRequested&&!terminal.controllerStateReadCount&&!terminal.hidTransferCount,"explicit mock request retains requested flag but performs no controller-state or HID queries");
 for(unsigned i=0;i<terminal.eventCount;i++){const auto&e=terminal.events[i];monotonic&=e.timestampMs>=prior&&e.correlation!=0;prior=e.timestampMs;
  if(e.kind==RuntimeEventKind::LightingCommandSubmitted)initialSubmit=e.timestampMs;
  if(e.kind==RuntimeEventKind::TransportCompleted&&e.result==0)initialComplete=e.timestampMs;
  if(e.kind==RuntimeEventKind::OffCommandSubmitted)offSubmit=e.timestampMs;
  if(e.kind==RuntimeEventKind::OffTransportCompleted&&e.result==0)offComplete=e.timestampMs;
  if(e.kind==RuntimeEventKind::ReleaseAcknowledged)releaseAck=e.timestampMs;
  if(e.kind==RuntimeEventKind::WorkerExited)exitAt=e.timestampMs;
 }
 check(terminal.session==q.session&&terminal.epoch==q.epoch&&!terminal.eventDropped&&monotonic&&initialSubmit&&initialComplete>=initialSubmit&&offSubmit>=t.deadlineMs&&offComplete>=offSubmit&&releaseAck>=offComplete&&exitAt>=releaseAck,"worker trace retains correlated initial/OFF/release/exit boundaries after terminal cleanup");
 check(t.deadlineArmedMs>=t.transportCompletedMs&&t.deadlineReachedMs>=t.deadlineMs&&offSubmit-t.deadlineMs<=t.toleranceMs,"actual worker OFF API invocation meets tolerance separately from dispatcher dispatch");
 check(t.transportCompletedMs==initialComplete&&t.deadlineMs==initialComplete+15000,"deadline uses correlated worker transport boundary rather than reply/diagnostic completion");
 fprintf(log,"TIMED_JSON {\"durationMs\":%u,\"toleranceMs\":%u,\"requestAcceptedMs\":%llu,\"dispatchMs\":%llu,\"transportCompletedMs\":%llu,\"deadlineMs\":%llu,\"stopRequestedMs\":%llu,\"offSubmittedMs\":%llu,\"offCompletedMs\":%llu,\"releaseRequestedMs\":%llu,\"releaseCompletedMs\":%llu,\"deadlineMet\":%s,\"releaseAck\":%s,\"workerExited\":%s}\n",t.durationMs,t.toleranceMs,t.requestAcceptedMs,t.firstDispatchMs,t.transportCompletedMs,t.deadlineMs,t.stopRequestedMs,t.offSubmittedMs,t.offCompletedMs,t.releaseRequestedMs,t.releaseCompletedMs,t.deadlineMet?"true":"false",t.releaseAcknowledged?"true":"false",t.workerExited?"true":"false");
}
{
 Client client;std::wstring why;Request q;q.operation=Operation::OpenSession;q.session=q.epoch=991;q.correlation=1;q.deadline=GetTickCount64()+800;q.allowWrite=1;
 Reply reply;bool opened=client.Open(true,why,true)&&client.Exchange(q,reply)&&reply.ok;Sleep(1100);
 Request late=q;late.operation=Operation::Frame;late.correlation=2;late.output.kind=OutputKind::RgbFrame;late.output.count=3;
 bool refused=opened&&client.Exchange(late,reply)&&!reply.ok&&reply.leaseExpired&&reply.logicalCommands==0;
 check(refused,"Frame received after lease expiry is refused even when pipe read began before deadline");
 bool ack=client.Close(&reply);check(opened&&ack&&reply.leaseExpired&&reply.releaseAcknowledged&&reply.workerExited,"expired lease acknowledges correlated Release in bounded tombstone window");
}
