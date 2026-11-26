#pragma once
// Pure fixed-memory 2D Strimer Plus V2 matrix renderer (6 strips x 27 LEDs x 2 channels).
// Features a bounded FIFO signal queue and sequential strip launcher so bursts of
// Windows audio fire shooting stars smoothly one signal at a time without USB HID congestion.

#include "lianli_strimer_protocol.h"
#include "effect_engine.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace hoshizora::pilot::strimer {

struct StrimerMatrixInput {
 uint8_t matrixMode=0;   // 0 = 1D Hoshizora strip, else NativeEffects mode (e.g. 37 = Drizzling)
 int studioEffect=14;    // Active HOSHIZORA Studio effect id
 int speed=5;            // 1..5
 int direction=0;        // 0 = forward, 1 = reversed
 int ch2PortCount=6;     // 4 (2x8-Pin) or 6 (3x8-Pin / 12VHPWR)
 uint32_t channelMask=3; // bit 0=Ch1 (24-Pin), bit 1=Ch2 (GPU)
 double dt=0.020;        // Elapsed frame seconds
 double time=0.0;        // Monotonic elapsed seconds
 double driveLevel=1.0;  // Studio instantaneous energy [0..1]
 double drivePulse=0.0;  // Studio transient/beat burst [0..1]
 double audioLevel=0.0;  // Fast-attack audio envelope [0..1]
 bool audioDriven=false; // True when Music A/B/C/D or audio-reactive NewStart drives motion
};

class StrimerMatrixEngine {
public:
 static constexpr int MaxQueuedSignals=4;
 static constexpr int MaxDrops=24;
 static constexpr unsigned MaxActivePerChannel=5;
 static constexpr double MaxSignalAgeSec=0.28;

private:
 struct MeteorDrop {
  bool active=false;
  uint8_t strip=0;
  float pos=0.f;
  float speedMul=1.f;
  float tailLen=5.5f;
  float energy=1.f;
 };
 struct QueuedSignal {
  float energy=0.f;
  double timeSec=0.0;
 };
 static constexpr float Pi=3.14159265358979323846f;

 uint32_t rngState_=0x6D2B79F5u;
 double matrixPhase_=0.0;
 double spawnAccum_=0.0;
 double enqueueCooldown_=0.0;
 double sustainCooldown_=0.0;
 double launchCooldown_=0.0;
 float prevAudioLevel_=0.f;
 uint8_t lastMatrixMode_=0;
 uint8_t stripCursor_=0;
 uint8_t nextChannelToggle_=0;
 uint8_t queueHead_=0;
 uint8_t queueCount_=0;
 std::array<QueuedSignal,MaxQueuedSignals> signalQueue_{};
 uint8_t bulletStackCount_[PortCount]{};
 double bulletLaunchTimer_[2]{};
 std::array<MeteorDrop,MaxDrops> drops_[2]{};
 std::array<float,MaxLedsPerPort> twinkle_[PortCount]{};

 float NextRand01(){
  rngState_^=rngState_<<13;
  rngState_^=rngState_>>17;
  rngState_^=rngState_<<5;
  return static_cast<float>(rngState_&0x00FFFFFFu)/16777216.f;
 }

 static std::array<float,3> SamplePalette(const rgb::ColorStrip& palette,double u){
  u=std::clamp(u,0.0,1.0);
  const double pos=u*99.0;
  const int i0=std::clamp(static_cast<int>(pos),0,99);
  const int i1=std::min(99,i0+1);
  const float t=static_cast<float>(pos-i0);
  return {
   (palette[i0*3]*(1.f-t)+palette[i1*3]*t)/255.f,
   (palette[i0*3+1]*(1.f-t)+palette[i1*3+1]*t)/255.f,
   (palette[i0*3+2]*(1.f-t)+palette[i1*3+2]*t)/255.f
  };
 }

 static std::array<float,3> PaletteForCell(const rgb::ColorStrip& palette,unsigned strip,unsigned stripCount,float u,bool shiftStrip){
  if(!shiftStrip)return SamplePalette(palette,u);
  const double stripOffset=(stripCount>1?(static_cast<double>(strip)/(stripCount-1)-0.5)*0.12:0.0);
  double wrapped=std::fmod(u+stripOffset+1.0,1.0);
  return SamplePalette(palette,wrapped);
 }

 static void Map1D(const rgb::ColorStrip& src,int ch2PortCount,std::array<PortFrame,PortCount>& out){
  constexpr unsigned ch1Len=PortsPerChannel*MaxLedsPerPort;
  for(unsigned port=0;port<PortsPerChannel;port++)for(unsigned led=0;led<MaxLedsPerPort;led++){
   const unsigned sample=(port*MaxLedsPerPort+led)*99/(ch1Len-1);
   for(unsigned ch=0;ch<3;ch++)out[port][led*3+ch]=src[sample*3+ch];
  }
  const unsigned ch2Ports=(ch2PortCount==4)?4u:PortsPerChannel;
  const unsigned ch2Len=std::max(2u,ch2Ports*MaxLedsPerPort);
  for(unsigned sub=0;sub<PortsPerChannel;sub++){
   const unsigned port=PortsPerChannel+sub;
   const unsigned clamped=std::min(sub,ch2Ports-1);
   for(unsigned led=0;led<MaxLedsPerPort;led++){
    const unsigned sample=(clamped*MaxLedsPerPort+led)*99/(ch2Len-1);
    for(unsigned ch=0;ch<3;ch++)out[port][led*3+ch]=src[sample*3+ch];
   }
  }
 }

 static float SmoothPulse(float d,float width){
  if(d<0.f)d=-d;
  if(d>=width)return 0.f;
  const float x=1.f-d/width;
  return x*x*(3.f-2.f*x);
 }

 static uint8_t Quantize(float v){
  return static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(v*255.f)),0,255));
 }

 void EnqueueSignal(float energy,double timeSec){
  energy=std::clamp(energy,0.35f,1.f);
  if(queueCount_<MaxQueuedSignals){
   const int idx=(queueHead_+queueCount_)%MaxQueuedSignals;
   signalQueue_[idx]={energy,timeSec};
   ++queueCount_;
  }else{
   // Overwrite oldest entry so rapid bursts always reflect the latest audio instead of stale beats.
   signalQueue_[queueHead_]={energy,timeSec};
   queueHead_=static_cast<uint8_t>((queueHead_+1)%MaxQueuedSignals);
  }
 }

 bool PopSignal(QueuedSignal& out,double nowSec,double maxAgeSec){
  while(queueCount_>0){
   out=signalQueue_[queueHead_];
   queueHead_=static_cast<uint8_t>((queueHead_+1)%MaxQueuedSignals);
   --queueCount_;
   if(nowSec>=out.timeSec&&(nowSec-out.timeSec)<=maxAgeSec)return true;
  }
  return false;
 }

 static unsigned NextInterleavedStrip(uint8_t cursor,unsigned stripCount){
  if(stripCount==0)return 0;
  if(stripCount==4){
   static constexpr unsigned order4[]{0,2,1,3};
   return order4[cursor%4];
  }
  static constexpr unsigned order6[]{0,3,1,4,2,5};
  return order6[cursor%6]%stripCount;
 }

 void SpawnDropOnStrip(int channel,unsigned strip,float energy,float tailLen){
  auto& pool=drops_[channel];
  int freeIdx=-1;
  for(int i=0;i<MaxDrops;i++)if(!pool[i].active){freeIdx=i;break;}
  if(freeIdx<0)return;
  MeteorDrop& m=pool[freeIdx];
  m.active=true;
  m.strip=static_cast<uint8_t>(strip);
  m.pos=-0.8f;
  m.speedMul=0.92f+0.16f*NextRand01();
  m.tailLen=tailLen;
  m.energy=std::clamp(energy,0.35f,1.f);
 }

 void ResetMatrixState(){
  matrixPhase_=0.0;
  spawnAccum_=0.0;
  enqueueCooldown_=0.0;
  sustainCooldown_=0.0;
  launchCooldown_=0.0;
  prevAudioLevel_=0.f;
  stripCursor_=0;
  nextChannelToggle_=0;
  queueHead_=0;
  queueCount_=0;
  signalQueue_.fill({});
  for(auto& c : drops_)for(auto& d : c)d={};
  for(auto& row : twinkle_)row.fill(0.f);
  for(auto& b : bulletStackCount_)b=0;
  bulletLaunchTimer_[0]=bulletLaunchTimer_[1]=0.0;
 }

public:
 void Reset(){lastMatrixMode_=0;ResetMatrixState();}
 unsigned QueuedCount()const{return queueCount_;}
 unsigned ActiveDropCount(int channel=0)const{
  unsigned n=0;for(const auto& d : drops_[channel&1])if(d.active)++n;return n;
 }

 void Render(const rgb::ColorStrip& rawOutputStrip,const rgb::ColorStrip& studioPalette,const StrimerMatrixInput& in,std::array<PortFrame,PortCount>& out){
  if(in.matrixMode==0){
   if(lastMatrixMode_!=0)Reset();
   Map1D(rawOutputStrip,in.ch2PortCount,out);
   return;
  }
  if(in.studioEffect==0){
   if(lastMatrixMode_!=0)Reset();
   for(auto& pf : out)pf.fill(0);
   return;
  }
  if(lastMatrixMode_!=in.matrixMode){
   ResetMatrixState();
   lastMatrixMode_=in.matrixMode;
  }

  const float dt=static_cast<float>(std::clamp(in.dt,0.001,0.25));
  const int speedIdx=std::clamp(in.speed,1,5);
  const float speedNorm=speedIdx/5.f;
  const float drive=static_cast<float>(std::clamp(in.driveLevel,0.0,1.0));
  const float pulse=static_cast<float>(std::clamp(in.drivePulse,0.0,1.0));
  const float activeAudio=static_cast<float>(std::clamp(in.audioLevel,0.0,1.0));
  const bool audio=in.audioDriven;
  const unsigned ch2Count=(in.ch2PortCount==4)?4u:PortsPerChannel;

  // Bounded signal queue + sequential dispatcher for shooting stars & sparkles (modes 37, 32, 41)
  enqueueCooldown_=std::max(0.0,enqueueCooldown_-dt);
  sustainCooldown_=std::max(0.0,sustainCooldown_-dt);
  launchCooldown_=std::max(0.0,launchCooldown_-dt);

  const bool queuedParticleMode=(in.matrixMode==37||in.matrixMode==32);
  if(queuedParticleMode){
   const bool useCh1=(in.channelMask&1u)!=0;
   const bool useCh2=(in.channelMask&2u)!=0;
   const bool dualChannel=(useCh1&&useCh2);
   const double beatGateCooldown=0.115-0.008*speedIdx;
   if(audio){
    const float rise=activeAudio-prevAudioLevel_;
    if((pulse>0.095f||(rise>0.070f&&activeAudio>0.075f))&&enqueueCooldown_<=0.0){
     const float e=std::clamp(0.58f+0.42f*std::max(activeAudio,pulse),0.50f,1.f);
     EnqueueSignal(e,in.time);
     enqueueCooldown_=beatGateCooldown;
     sustainCooldown_=0.22-0.022*speedIdx;
    }else if(activeAudio>0.140f&&queueCount_==0&&sustainCooldown_<=0.0){
     const float e=std::clamp(0.48f+0.52f*activeAudio,0.45f,1.f);
     EnqueueSignal(e,in.time);
     sustainCooldown_=0.24-0.024*speedIdx;
    }
   }else{
    if((pulse>0.12f&&enqueueCooldown_<=0.0)||(queueCount_==0&&sustainCooldown_<=0.0)){
     EnqueueSignal(std::clamp(0.55f+0.45f*drive,0.45f,1.f),in.time);
     enqueueCooldown_=0.12;
     sustainCooldown_=0.26-0.026*speedIdx;
    }
   }

   // Discard stale queued signals when audio goes silent so silent pauses stop crisply.
   const double signalTtl=(audio&&activeAudio<0.035f&&pulse<0.045f)?0.16:MaxSignalAgeSec;
   while(queueCount_>0){
    const QueuedSignal& front=signalQueue_[queueHead_];
    if(in.time>=front.timeSec&&(in.time-front.timeSec)<=signalTtl)break;
    queueHead_=static_cast<uint8_t>((queueHead_+1)%MaxQueuedSignals);
    --queueCount_;
   }

   // Sequential dequeue: emit 1 strip per launch window alternating Ch1 <-> Ch2 (when both on).
   static constexpr double LaunchDelaysSingle[]{0.195,0.165,0.140,0.115,0.095};
   static constexpr double LaunchDelaysDual[]{0.155,0.130,0.105,0.088,0.072};
   const double baseLaunchDelay=dualChannel?LaunchDelaysDual[speedIdx-1]:LaunchDelaysSingle[speedIdx-1];
   if(queueCount_>0&&launchCooldown_<=0.0){
    const unsigned a0=ActiveDropCount(0),a1=ActiveDropCount(1);
    int chosenCh=-1;
    if(dualChannel){
     const int pref=static_cast<int>(nextChannelToggle_&1u);
     const int alt=1-pref;
     if((pref==0?a0:a1)<MaxActivePerChannel)chosenCh=pref;
     else if((alt==0?a0:a1)<MaxActivePerChannel)chosenCh=alt;
     nextChannelToggle_=static_cast<uint8_t>((pref+1)&1u);
    }else if(useCh1&&a0<MaxActivePerChannel){
     chosenCh=0;
    }else if(useCh2&&a1<MaxActivePerChannel){
     chosenCh=1;
    }
    if(chosenCh>=0){
     QueuedSignal sig{};
     if(PopSignal(sig,in.time,signalTtl)){
      const unsigned strips=(chosenCh==0)?PortsPerChannel:ch2Count;
      unsigned targetStrip=NextInterleavedStrip(stripCursor_,strips);
      for(unsigned a=0;a<strips;a++){
       const unsigned cand=NextInterleavedStrip(static_cast<uint8_t>(stripCursor_+a),strips);
       bool crowded=false;
       for(const auto& d : drops_[chosenCh])if(d.active&&d.strip==cand&&d.pos<5.5f){crowded=true;break;}
       if(!crowded){targetStrip=cand;break;}
      }
      const float tailLen=(in.matrixMode==32)?(6.8f+1.6f*sig.energy):(5.4f+1.8f*sig.energy);
      SpawnDropOnStrip(chosenCh,targetStrip,sig.energy,tailLen);
      if(!dualChannel||(chosenCh==1))stripCursor_=static_cast<uint8_t>((stripCursor_+1)%PortsPerChannel);
      launchCooldown_=(queueCount_>=2)?std::max(0.055,baseLaunchDelay*0.78):baseLaunchDelay;
     }
    }else{
     // Channel capacity reached: pause briefly rather than stacking overlapping drops on one strip
     launchCooldown_=0.025;
    }
   }

   static constexpr float SpeedLedsPerSec[]{17.5f,21.0f,24.5f,28.0f,32.0f};
   const float travelSpeed=SpeedLedsPerSec[speedIdx-1]*(audio?(0.90f+0.20f*std::max(drive,pulse*0.7f)):(0.90f+0.18f*drive));
   for(int ch=0;ch<2;ch++)for(auto& d : drops_[ch]){
    if(!d.active)continue;
    d.pos+=travelSpeed*d.speedMul*dt;
    if(d.pos>static_cast<float>(MaxLedsPerPort)+d.tailLen+1.5f)d.active=false;
   }
  }
  prevAudioLevel_=activeAudio;

  // Continuous matrix phase with bounded motion delta (prevents teleport spikes)
  const float motionFactor=audio
   ? (0.04f+1.85f*drive+1.35f*pulse)
   : (0.45f+0.85f*drive+0.80f*pulse);
  matrixPhase_+=dt*(0.50f+1.45f*speedNorm)*motionFactor;

  // Controlled Twinkle sparkle queue/rate (limits dirty strips per frame)
  if(in.matrixMode==41){
   const float decay=std::exp(-dt*(audio?5.0f:3.8f));
   for(unsigned p=0;p<PortCount;p++)for(unsigned l=0;l<MaxLedsPerPort;l++){
    twinkle_[p][l]*=decay;
    if(twinkle_[p][l]<0.015f)twinkle_[p][l]=0.f;
   }
   const float sparkleRate=audio
    ? ((activeAudio>0.04f||pulse>0.06f)?(6.f+28.f*std::max(activeAudio,pulse))*(0.55f+0.6f*speedNorm):0.f)
    : (8.f+14.f*speedNorm)*std::max(0.30f,drive);
   spawnAccum_+=dt*sparkleRate;
   int spawned=0;
   while(spawnAccum_>=1.0&&spawned<2){
    const unsigned p0=NextInterleavedStrip(stripCursor_,PortsPerChannel);
    const unsigned l0=static_cast<unsigned>(NextRand01()*MaxLedsPerPort)%MaxLedsPerPort;
    const unsigned p1=PortsPerChannel+NextInterleavedStrip(stripCursor_,ch2Count);
    const unsigned l1=static_cast<unsigned>(NextRand01()*MaxLedsPerPort)%MaxLedsPerPort;
    stripCursor_=static_cast<uint8_t>((stripCursor_+1)%PortsPerChannel);
    const float peak=std::clamp(0.55f+0.45f*std::max(activeAudio,pulse),0.40f,1.f);
    twinkle_[p0][l0]=std::max(twinkle_[p0][l0],peak);
    twinkle_[p1][l1]=std::max(twinkle_[p1][l1],peak);
    spawnAccum_-=1.0;++spawned;
   }
   if(spawned==2&&spawnAccum_>2.0)spawnAccum_=2.0;
  }

  // Bullet Stack accumulation per channel
  if(in.matrixMode==36){
   const double fillInterval=1.0/((3.0+5.0*speedNorm)*(audio?std::max(0.10f,drive*1.9f+pulse*1.8f):(0.5+0.9*drive)));
   for(int ch=0;ch<2;ch++){
    const unsigned strips=(ch==0)?PortsPerChannel:ch2Count;
    const unsigned base=ch*PortsPerChannel;
    bulletLaunchTimer_[ch]+=dt;
    if(bulletLaunchTimer_[ch]>=fillInterval){
     bulletLaunchTimer_[ch]=0.0;
     bool allFull=true;
     for(unsigned s=0;s<strips;s++)if(bulletStackCount_[base+s]<MaxLedsPerPort){allFull=false;break;}
     if(allFull)for(unsigned s=0;s<strips;s++)bulletStackCount_[base+s]=0;
     else{
      for(unsigned s=0;s<strips;s++){
       if(bulletStackCount_[base+s]<MaxLedsPerPort&&(s==0||bulletStackCount_[base+s]<=bulletStackCount_[base+s-1]))
        bulletStackCount_[base+s]++;
      }
     }
    }
   }
  }

  const float silenceGate=audio?(drive<0.015f?drive/0.015f:1.f):1.f;
  const float steadyLevel=audio?std::clamp(drive,0.0f,1.0f):std::clamp(drive,0.06f,1.0f);

  // Render Channel 1 (0..5) & Channel 2 (6..11, mirroring/clamping when ch2PortCount == 4)
  for(int ch=0;ch<2;ch++){
   const unsigned stripCount=(ch==0)?PortsPerChannel:ch2Count;
   for(unsigned sub=0;sub<PortsPerChannel;sub++){
    const unsigned port=static_cast<unsigned>(ch*PortsPerChannel)+sub;
    const unsigned strip=std::min(sub,stripCount-1);
    const float stripNorm=(stripCount>1)?static_cast<float>(strip)/(stripCount-1):0.5f;
    const unsigned dispStrip=in.direction?(stripCount-1-strip):strip;

    for(unsigned led=0;led<MaxLedsPerPort;led++){
     const unsigned dLed=in.direction?(MaxLedsPerPort-1-led):led;
     const float u=static_cast<float>(led)/(MaxLedsPerPort-1);
     const float du=static_cast<float>(dLed)/(MaxLedsPerPort-1);
     auto baseRgb=PaletteForCell(studioPalette,strip,stripCount,u,true);
     float br=0.f,headBoost=0.f;

     switch(in.matrixMode){
     case 37: // Drizzling: queued shooting stars glide continuously with sub-pixel anti-aliased heads
     case 32: { // Meteor: sequenced full-strip comet tails
      for(const auto& d : drops_[ch]){
       if(!d.active||d.strip!=strip)continue;
       const float dist=d.pos-static_cast<float>(dLed);
       constexpr float leadSpan=1.65f;
       if(dist>=-leadSpan&&dist<=d.tailLen){
        float g=0.f;
        if(dist<0.f){
         const float u=std::clamp((dist+leadSpan)/leadSpan,0.f,1.f);
         g=0.5f-0.5f*std::cos(Pi*u);
        }else{
         g=std::exp(-dist*(3.0f/d.tailLen));
        }
        g*=d.energy;
        if(g>br)br=g;
        headBoost=std::max(headBoost,SmoothPulse(dist,1.35f)*0.20f*d.energy);
       }
      }
      break;
     }
     case 36: { // Bullet Stack: flying incoming bullet + landed LED pile
      const unsigned landed=bulletStackCount_[ch*PortsPerChannel+strip];
      const unsigned farStart=MaxLedsPerPort-landed;
      if(dLed>=farStart){
       br=0.88f*steadyLevel;
      }else{
       const float bulletFrac=static_cast<float>(std::fmod(matrixPhase_*4.5f,1.0));
       const float target=static_cast<float>(farStart);
       const float bPos=bulletFrac*target;
       const float pulseLed=SmoothPulse(static_cast<float>(dLed)-bPos,1.6f);
       br=pulseLed*steadyLevel;
       if(pulseLed>0.7f)headBoost=0.14f*(pulseLed-0.7f);
      }
      break;
     }
     case 35: { // Voice: symmetric center-outward audio VU equalizer across strips
      const float stripWeight=1.f-std::fabs(stripNorm-0.5f)*0.40f;
      const float levelSignal=audio?std::max(activeAudio,steadyLevel):steadyLevel;
      const float halfWidth=std::clamp(levelSignal*stripWeight*13.8f,0.f,13.5f);
      const float distCenter=std::fabs(static_cast<float>(led)-13.f);
      if(distCenter<=halfWidth){
       br=0.75f+0.25f*(1.f-distCenter/std::max(1.f,halfWidth));
      }else if(distCenter-halfWidth<1.2f&&halfWidth>0.5f){
       br=std::clamp(1.f-(distCenter-halfWidth)/1.2f,0.f,1.f);
       headBoost=0.16f*br;
      }
      br*=silenceGate;
      break;
     }
     case 34: { // Ripple: concentric 2D diamonds expanding from center strip pair + center LED
      const float rPhase=static_cast<float>(std::fmod(matrixPhase_*0.75,1.0));
      const float distU=std::fabs(static_cast<float>(led)-13.f)/13.f;
      const float distS=std::fabs(stripNorm-0.5f)*2.f;
      const float radius=(distU*0.72f+distS*0.28f);
      const float ring1=SmoothPulse(radius-rPhase,0.22f);
      const float ring2=SmoothPulse(radius-std::fmod(rPhase+0.5f,1.f),0.22f)*0.65f;
      br=std::max(ring1,ring2)*steadyLevel;
      break;
     }
     case 33: { // Shock Wave: center outward dual shock fronts with fading trail
      const float wPos=static_cast<float>(std::fmod(matrixPhase_*0.95,1.0))*14.f;
      const float centerDist=in.direction?(13.f-std::fabs(static_cast<float>(led)-13.f)):std::fabs(static_cast<float>(led)-13.f);
      const float d1=centerDist-wPos;
      const float front=(d1<=0.f&&d1>=-6.f)?std::exp(d1*0.45f):SmoothPulse(d1,1.3f);
      br=std::clamp(front,0.f,1.f)*steadyLevel;
      if(std::fabs(d1)<0.8f)headBoost=0.14f*br;
      break;
     }
     case 40: { // Cross Over: opposing streams crossing between paired strips (0/1,2/3,4/5)
      const bool even=(strip%2)==0;
      const float crossU=even?du:(1.f-du);
      const float cPos=static_cast<float>(std::fmod(matrixPhase_*0.75,1.0));
      const float p1=SmoothPulse(crossU-cPos,0.28f);
      const float bg=0.12f;
      br=std::max(bg,p1)*steadyLevel;
      if(std::fabs(du-0.5f)<0.08f&&p1>0.5f)headBoost=0.15f;
      break;
     }
     case 42: { // Contest: continuous snake weaving down strip 0 -> 1 -> ... -> 5
      const unsigned segLen=MaxLedsPerPort;
      const unsigned totalLen=stripCount*segLen;
      const unsigned serpLed=(strip%2==0)?dLed:(MaxLedsPerPort-1-dLed);
      const unsigned serpIndex=dispStrip*segLen+serpLed;
      const float head=static_cast<float>(std::fmod(matrixPhase_*22.0,static_cast<double>(totalLen)));
      float d=head-static_cast<float>(serpIndex);
      if(d<0.f)d+=static_cast<float>(totalLen);
      br=(d<18.f)?std::exp(-d*0.14f):0.f;
      br*=steadyLevel;
      break;
     }
     case 43: { // Parallel: symmetric counter-moving pairs across strip mirror
      const unsigned m=(strip<stripCount/2)?dLed:(MaxLedsPerPort-1-dLed);
      const float pos=static_cast<float>(std::fmod(matrixPhase_*0.85,1.0))*static_cast<float>(MaxLedsPerPort);
      const float dist=std::fabs(static_cast<float>(m)-pos);
      br=SmoothPulse(dist,4.5f)*steadyLevel;
      break;
     }
     case 39: { // Color Transfer: sweeping multi-strip color wave
      const float sweep=static_cast<float>(std::fmod(matrixPhase_*0.65,1.0));
      const float band=SmoothPulse(std::fmod(sweep-stripNorm*0.55f-du*0.35f+2.f,1.f),0.45f);
      br=(0.18f+0.82f*band)*steadyLevel;
      break;
     }
     case 38: { // Fade Out: symmetric outer-to-inner strip swell
      const float distS=std::fabs(stripNorm-0.5f)*2.f;
      const float wave=0.5f+0.5f*std::sin((static_cast<float>(matrixPhase_)*1.8f-distS*1.5f)*Pi);
      br=(0.06f+0.94f*wave*wave)*steadyLevel;
      break;
     }
     case 41: // Twinkle
      br=twinkle_[port][led];
      if(br>0.65f)headBoost=(br-0.65f)*0.30f;
      break;
     case 24: { // Wave: dual wave crests with strip stagger
      const float w=0.5f+0.5f*std::sin((du*2.f-static_cast<float>(matrixPhase_)*0.9f+stripNorm*0.35f)*2.f*Pi);
      br=(0.08f+0.92f*std::pow(w,2.f))*steadyLevel;
      break;
     }
     case 25: { // Snooker: opposing balls colliding at center
      const float tri=1.f-std::fabs(std::fmod(static_cast<float>(matrixPhase_*0.95),2.f)-1.f);
      const float bPos=tri*13.f;
      const float dL=SmoothPulse(static_cast<float>(led)-bPos,2.2f);
      const float dR=SmoothPulse(static_cast<float>(MaxLedsPerPort-1-led)-bPos,2.2f);
      br=std::max(dL,dR)*steadyLevel;
      if(tri>0.85f&&std::fabs(static_cast<float>(led)-13.f)<2.f)headBoost=0.22f*br;
      break;
     }
     case 26: { // Mixing: colliding edge streams blooming across center
      const float p=static_cast<float>(std::fmod(matrixPhase_*0.8,1.0));
      const float dCenter=std::fabs(static_cast<float>(led)-13.f)/13.f;
      const float ring=(p<0.5f)?SmoothPulse((1.f-dCenter)-p*2.f,0.3f):SmoothPulse(dCenter-(p-0.5f)*2.f,0.45f);
      br=(0.12f+0.88f*ring)*steadyLevel;
      break;
     }
     case 27: { // Ping-Pong: bouncing bright cursor over soft Studio bed
      const float tri=1.f-std::fabs(std::fmod(static_cast<float>(matrixPhase_*0.85),2.f)-1.f);
      const float pos=tri*(MaxLedsPerPort-1);
      const float spot=SmoothPulse(static_cast<float>(dLed)-pos,2.6f);
      br=std::max(0.16f*steadyLevel,spot*steadyLevel);
      if(spot>0.75f)headBoost=0.18f*spot;
      break;
     }
     case 29: { // Paint: brushing fill across strips
      const float p=static_cast<float>(std::fmod(matrixPhase_*0.55,2.0));
      const float threshold=(p<1.f)?p:(2.f-p);
      br=(du<=threshold?1.f:SmoothPulse(du-threshold,0.12f)*0.5f)*steadyLevel;
      break;
     }
     case 28: { // Runway: staggered chevron dashes strip-by-strip
      const float r=static_cast<float>(std::fmod(matrixPhase_*1.1-stripNorm*0.45+4.0,1.0));
      br=SmoothPulse(du-r,0.22f)*steadyLevel;
      if(br>0.8f)headBoost=0.15f;
      break;
     }
     case 30: { // Tide: symmetrical center tide
      const float depth=0.5f+0.5f*std::sin(static_cast<float>(matrixPhase_)*Pi);
      const float distC=std::fabs(static_cast<float>(led)-13.f)/13.f;
      br=(distC<=depth?1.f:SmoothPulse(distC-depth,0.18f))*steadyLevel;
      break;
     }
     case 31: { // Blow Up: expanding burst from LED center outward
      const float p=static_cast<float>(std::fmod(matrixPhase_*0.9,1.0));
      const float distC=std::fabs(static_cast<float>(led)-13.f)/13.f;
      br=SmoothPulse(distC-p,0.26f)*steadyLevel;
      break;
     }
     case 2: { // Breathing: smooth Studio-modulated breath
      const float b=0.05f+0.95f*(0.5f-0.5f*std::cos(static_cast<float>(matrixPhase_)*Pi));
      br=b*steadyLevel;
      break;
     }
     default: { // Rainbow (5), Rainbow Morph (4), Static Color (1), etc.
      const float shift=std::fmod(du-static_cast<float>(matrixPhase_)*0.25f+4.f,1.f);
      const float mod=(in.matrixMode==5||in.matrixMode==4)?(0.65f+0.35f*std::sin(shift*2.f*Pi)):1.f;
      br=mod*steadyLevel;
      break;
     }
     }

     br=std::clamp(br+headBoost*1.3f,0.f,1.f);
     out[port][led*3]=Quantize(std::clamp(baseRgb[0]*br,0.f,1.f));
     out[port][led*3+1]=Quantize(std::clamp(baseRgb[1]*br,0.f,1.f));
     out[port][led*3+2]=Quantize(std::clamp(baseRgb[2]*br,0.f,1.f));
    }
   }
  }
 }
};

}
