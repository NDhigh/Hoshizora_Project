#pragma once
#include "pilot_channel.h"
namespace hoshizora {
// Generic transport-facing LightingAdapter. Manufacturer encoding lives only
// in the worker's adapter module, never in the renderer or Studio controls.
class AdapterProxy final:public LightingAdapter {
 pilot::Client&client_;pilot::Request request_;
public:
 pilot::Reply reply{};
 AdapterProxy(pilot::Client&client,pilot::Request request):client_(client),request_(request){}
 const char* AdapterId()const override{return request_.adapter;}
 void BeginRequest(uint64_t id)override{request_.correlation=id;}
 bool Preview(const DeviceRecord&,const LightingOutput&output,std::string&why)override{
  request_.operation=pilot::Operation::Preview;request_.output=output;bool ok=client_.Exchange(request_,reply);why=ok?pilot::Narrow(reply.detail):"Private adapter channel failed";return ok&&reply.ok;
 }
 SubmitResult Submit(const DeviceRecord&,const LightingOutput&output)override{
  request_.output=output;if(!client_.Exchange(request_,reply))return SubmitResult::Failed;
  return reply.ok?SubmitResult::Accepted:SubmitResult::Failed;
 }
};
}
