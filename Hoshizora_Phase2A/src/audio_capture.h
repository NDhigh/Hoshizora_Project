#pragma once
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <mmreg.h>
#include <vector>
#include <string>
#include <memory>
#include <cmath>
#include <algorithm>
#include <cstring>
namespace rgb {
// Same-thread WASAPI clients. Polling drains each endpoint buffer every frame;
// the format is the actual shared mix format, never a guessed PCM conversion.
class AudioCapture {
    struct Endpoint {
        std::wstring id;IAudioClient* client{};IAudioCaptureClient* capture{};WAVEFORMATEX* format{};bool floating{};
        ~Endpoint(){if(client)client->Stop();if(capture)capture->Release();if(client)client->Release();if(format)CoTaskMemFree(format);}
    };
    IMMDeviceEnumerator* enumerator{};std::vector<std::unique_ptr<Endpoint>> endpoints;ULONGLONG refreshed{},lastAudioTick{};
public:
    float rms=0,peak=0;uint64_t packets=0,samples=0;unsigned activeEndpoints=0;
    ~AudioCapture(){Stop();}
    static float Decode(const uint8_t* p,int bits,bool floating){
        if(floating&&bits==32){float value;memcpy(&value,p,4);return std::isfinite(value)?std::clamp(value,-1.f,1.f):0;}
        if(floating&&bits==64){double value;memcpy(&value,p,8);return std::isfinite(value)?static_cast<float>(std::clamp(value,-1.,1.)):0;}
        if(bits==8)return (static_cast<int>(*p)-128)/128.f;
        if(bits==16){int16_t value;memcpy(&value,p,2);return value/32768.f;}
        if(bits==24){int32_t value=p[0]|(p[1]<<8)|(p[2]<<16);if(value&0x800000)value|=~0xffffff;return value/8388608.f;}
        if(bits==32){int32_t value;memcpy(&value,p,4);return static_cast<float>(value/2147483648.);}
        return 0;
    }
    bool Start(){
        if(!enumerator&&FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,__uuidof(IMMDeviceEnumerator),reinterpret_cast<void**>(&enumerator))))return false;
        Refresh();return !endpoints.empty();
    }
    void Stop(){endpoints.clear();if(enumerator)enumerator->Release();enumerator=nullptr;refreshed=0;lastAudioTick=0;rms=peak=0;activeEndpoints=0;}
    void Refresh(){
        if(!enumerator)return;refreshed=GetTickCount64();IMMDeviceCollection* collection=nullptr;
        if(FAILED(enumerator->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,&collection)))return;
        UINT count=0;collection->GetCount(&count);std::vector<std::wstring> present;
        for(UINT i=0;i<std::min(count,16u);i++){
            IMMDevice* device=nullptr;LPWSTR id=nullptr;if(FAILED(collection->Item(i,&device)))continue;
            if(SUCCEEDED(device->GetId(&id))){
                present.emplace_back(id);bool known=false;for(auto& e:endpoints)if(e->id==id)known=true;
                if(!known){
                    auto e=std::make_unique<Endpoint>();e->id=id;
                    HRESULT hr=device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(&e->client));
                    if(SUCCEEDED(hr))hr=e->client->GetMixFormat(&e->format);
                    bool supported=false;
                    if(SUCCEEDED(hr)){
                        auto* f=e->format;WORD tag=f->wFormatTag;
                        if(tag==WAVE_FORMAT_EXTENSIBLE&&f->cbSize>=22){auto* x=reinterpret_cast<WAVEFORMATEXTENSIBLE*>(f);const GUID base{0,0,0x10,{0x80,0,0,0xaa,0,0x38,0x9b,0x71}};GUID g=x->SubFormat;DWORD subtype=g.Data1;g.Data1=0;if(IsEqualGUID(g,base))tag=static_cast<WORD>(subtype);}
                        e->floating=tag==WAVE_FORMAT_IEEE_FLOAT;
                        supported=f->nChannels>0&&f->nChannels<=32&&f->nBlockAlign==f->nChannels*f->wBitsPerSample/8&&
                            ((e->floating&&(f->wBitsPerSample==32||f->wBitsPerSample==64))||(tag==WAVE_FORMAT_PCM&&(f->wBitsPerSample==8||f->wBitsPerSample==16||f->wBitsPerSample==24||f->wBitsPerSample==32)));
                        // Keep a tight 20 ms shared loopback buffer so 60 Hz host effects
                        // react cleanly to transient beats without draining stale queues.
                        if(supported)hr=e->client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK,200000,0,f,nullptr);
                    }
                    if(SUCCEEDED(hr)&&supported)hr=e->client->GetService(__uuidof(IAudioCaptureClient),reinterpret_cast<void**>(&e->capture));
                    if(SUCCEEDED(hr)&&supported)hr=e->client->Start();
                    if(SUCCEEDED(hr)&&supported)endpoints.push_back(std::move(e));
                }CoTaskMemFree(id);
            }device->Release();
        }
        collection->Release();
        endpoints.erase(std::remove_if(endpoints.begin(),endpoints.end(),[&](const auto& e){return std::find(present.begin(),present.end(),e->id)==present.end();}),endpoints.end());
        activeEndpoints=static_cast<unsigned>(endpoints.size());
    }
    void Poll(){
        if(!enumerator)return;
        LARGE_INTEGER qpFreq{},qpNow{};QueryPerformanceFrequency(&qpFreq);QueryPerformanceCounter(&qpNow);
        const ULONGLONG nowMs=(qpFreq.QuadPart>0)?static_cast<ULONGLONG>((static_cast<uint64_t>(qpNow.QuadPart)*1000ULL)/static_cast<uint64_t>(qpFreq.QuadPart)):GetTickCount64();
        if(GetTickCount64()-refreshed>=2000)Refresh();
        float nextRms=0,nextPeak=0;bool gotData=false;
        for(auto i=endpoints.begin();i!=endpoints.end();){
            auto& e=**i;double square=0;uint64_t total=0;float maximum=0;bool failed=false;
            for(int n=0;n<128;n++){
                UINT32 next=0;HRESULT hr=e.capture->GetNextPacketSize(&next);if(FAILED(hr)){failed=true;break;}if(!next)break;
                BYTE* data=nullptr;UINT32 frames=0;DWORD flags=0;hr=e.capture->GetBuffer(&data,&frames,&flags,nullptr,nullptr);if(FAILED(hr)){failed=true;break;}
                const size_t count=static_cast<size_t>(frames)*e.format->nChannels;const int step=e.format->wBitsPerSample/8;
                if(!(flags&AUDCLNT_BUFFERFLAGS_SILENT)&&data)for(size_t s=0;s<count;s++){float value=Decode(data+s*step,e.format->wBitsPerSample,e.floating);square+=value*value;maximum=std::max(maximum,std::abs(value));}
                total+=count;++packets;samples+=count;hr=e.capture->ReleaseBuffer(frames);if(FAILED(hr)){failed=true;break;}
            }
            if(total){gotData=true;nextRms=std::max(nextRms,static_cast<float>(std::sqrt(square/total)));nextPeak=std::max(nextPeak,maximum);}
            if(failed)i=endpoints.erase(i);else ++i;
        }
        if(gotData){rms=nextRms;peak=nextPeak;lastAudioTick=nowMs;}
        else if(endpoints.empty()||nowMs-lastAudioTick>=22){rms=0;peak=0;}
        activeEndpoints=static_cast<unsigned>(endpoints.size());
    }
};
}
