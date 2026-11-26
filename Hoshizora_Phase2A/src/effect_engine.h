#pragma once
#include "protocol.h"
#include "frame_bridge.h"
#include <array>
#include <cmath>
namespace rgb {
using ColorStrip=std::array<uint8_t,300>;
inline bool MusicEffect(int id){return id==10||id==11||id==14||id==15;}
inline const Profile& DeviceProfile(const Settings&s,int kind){return kind==1?s.gpu:(kind==2?s.ram:(kind==16?s.global:s.pcb));}
inline bool DeviceEnabled(const Settings&s,int kind){return s.enabled&&(kind==8?(MoonHostMode(s.moon.mode)&&s.moon.enabled):(kind==16?(s.strimer.mode==static_cast<uint32_t>(StrimerMode::Studio)?s.strimer.studio.enabled!=0:(s.strimer.mode==static_cast<uint32_t>(StrimerMode::FollowCenter)&&(s.synchronized||s.space))):DeviceProfile(s,kind).enabled));}
inline const Profile& OutputProfile(const Settings&s,int kind){if(kind==16&&s.strimer.mode==static_cast<uint32_t>(StrimerMode::Studio))return s.strimer.studio;return kind==8||kind==16||((s.targetMask&kind)&&(s.synchronized||s.space))?s.global:DeviceProfile(s,kind);}
inline int RenderEffect(const Settings&s,int kind){return OutputProfile(s,kind).effect;}
inline bool WantsEffect(const Settings&s,int id){return (DeviceEnabled(s,1)&&RenderEffect(s,1)==id)||(DeviceEnabled(s,2)&&RenderEffect(s,2)==id)||(DeviceEnabled(s,4)&&RenderEffect(s,4)==id)||(DeviceEnabled(s,16)&&RenderEffect(s,16)==id);}
inline BridgeColor Hue(double h){h-=std::floor(h);double x=h*6;int sector=static_cast<int>(x);uint8_t up=static_cast<uint8_t>((x-sector)*255),down=255-up;switch(sector){case 0:return {255,up,0};case 1:return {down,255,0};case 2:return {0,255,up};case 3:return {0,down,255};case 4:return {up,0,255};default:return {255,0,down};}}
class EffectEngine {
    double started=0,last=0,smoothed=0,strimerEnv=0,strimerSlowAvg=0;bool initialized=false,wasLinked=false;
    double phases[5]{},globalPhase=0,strimerMeteorMotion=0;int effects[5]{-1,-1,-1,-1,-1},globalEffect=-1;
public:
    BridgeFrame bridge;ColorStrip pcb{},moon{},strimer{},strimerPalette{};double level=0,strimerFastAudio=0,strimerDriveLevel=0,strimerDrivePulse=0;
    void Reset(double time){started=last=time;initialized=true;smoothed=0;strimerEnv=0;strimerSlowAvg=0;for(int i=0;i<5;i++){phases[i]=0;effects[i]=-1;}globalPhase=0;globalEffect=-1;strimerMeteorMotion=0;wasLinked=false;strimerPalette={};level=strimerFastAudio=strimerDriveLevel=strimerDrivePulse=0;}
    static double AudioLevel(double rms,int sensitivity){double s=std::clamp(sensitivity,0,100)/100.;return std::pow(std::clamp((rms<0.0003?0:rms)*(1+31*s*s),0.,1.),0.75);}
    void Render(const Settings&s,double time,double rms,int temperature,const ColorStrip* screen=nullptr,double peak=-1.){
        if(!initialized)Reset(time);double dt=std::clamp(time-last,0.,0.25);last=time;
        double tau=rms>smoothed?.012:.24;smoothed+=(rms-smoothed)*(1-std::exp(-dt/tau));
        // Strimer fast-attack / smooth-release envelope reacts within one 16 ms frame
        // without frame-to-frame micro-flicker, keeping 240 ms decay on GPU/RAM/PCB unchanged.
        const double instant=peak>=0.?std::max(rms*1.20,peak*.56):rms;
        const double strimerTau=instant>strimerEnv?.006:.095;
        strimerEnv+=(instant-strimerEnv)*(1.-std::exp(-dt/strimerTau));
        const double avgTau=instant>strimerSlowAvg?.040:.26;
        strimerSlowAvg+=(instant-strimerSlowAvg)*(1.-std::exp(-dt/avgTau));
        bool linked=s.synchronized||s.space;level=0;strimerFastAudio=0;strimerDriveLevel=0;strimerDrivePulse=0;
        if(globalEffect!=s.global.effect||(linked&&!wasLinked)){globalPhase=0;globalEffect=s.global.effect;}
        else globalPhase+=dt*(0.12+0.16*s.global.speed);
        constexpr int kinds[]{1,2,4,8,16};
        for(int group=0;group<5;group++){
            int kind=kinds[group];const auto& p=OutputProfile(s,kind);
            if(effects[group]!=p.effect){phases[group]=0;effects[group]=p.effect;if(kind==16)strimerMeteorMotion=0;}
            const bool useFastStrimerEnvelope=(kind==16&&s.strimer.mode==static_cast<uint32_t>(StrimerMode::Studio)&&(s.strimer.studioMatrixMode!=0||StrimerMeteorUsesAudio(s)));
            double amplitude=useFastStrimerEnvelope?AudioLevel(strimerEnv,p.sensitivity):AudioLevel(smoothed,p.sensitivity);
            const bool gatedMeteor=kind==16&&DeviceEnabled(s,kind)&&StrimerMeteorUsesAudio(s);
            if(gatedMeteor){
                level=std::max(level,amplitude);
                constexpr double activityThreshold=0.035;
                if(amplitude<=activityThreshold)strimerMeteorMotion=0;
                else {
                    const double target=std::clamp((amplitude-activityThreshold)/(1.-activityThreshold),0.,1.);
                    constexpr double attackSeconds=0.08;
                    strimerMeteorMotion+=(target-strimerMeteorMotion)*(1.-std::exp(-dt/attackSeconds));
                }
                phases[group]+=dt*(0.12+0.16*p.speed)*strimerMeteorMotion;
            }else{
                phases[group]+=dt*(0.12+0.16*p.speed);
                if(kind==16)strimerMeteorMotion=0;
            }
            // Rejoining a running link uses the same clock immediately.
            double phase=kind==8||(kind==16&&s.strimer.mode==static_cast<uint32_t>(StrimerMode::FollowCenter))||(linked&&(s.targetMask&kind))?globalPhase:phases[group];
            const int activeEff=DeviceEnabled(s,kind)?RenderEffect(s,kind):0;
            if(DeviceEnabled(s,kind)&&MusicEffect(RenderEffect(s,kind)))level=std::max(level,amplitude);
            if(kind==16){
                strimerFastAudio=amplitude;
                strimerDrivePulse=std::clamp(AudioLevel(std::max(0.,instant-strimerSlowAvg*.72),p.sensitivity),0.,1.);
            }
            double strimerMaxIntensity=0.;
            for(int i=0;i<100;i++){
                double x=i/99.;if(s.space){int px=kind==1?s.gpuX:(kind==2?s.ramX:s.pcbX),py=kind==1?s.gpuY:(kind==2?s.ramY:s.pcbY);if(kind==16){int sx=0,sy=0,n=0;for(int device:{1,2,4})if(s.targetMask&device){const int dx=device==1?s.gpuX:(device==2?s.ramX:s.pcbX),dy=device==1?s.gpuY:(device==2?s.ramY:s.pcbY);sx+=dx;sy+=dy;++n;}if(n){px=sx/n;py=sy/n;}}x=(px+(i-50)*.25+py*.35)/100.;}
                if(p.effect==4&&p.direction)x=1-x;BridgeColor color{static_cast<uint8_t>(p.red),static_cast<uint8_t>(p.green),static_cast<uint8_t>(p.blue)};double intensity=1;
                switch(activeEff){
                case 0:intensity=0;break;case 1:break;
                case 2:intensity=.04+.96*(.5-.5*std::cos(phase*6.283185307));break;
                case 3:color=Hue(phase*.25);break;
                case 4:color=Hue(x-phase*.25);break;
                case 5:color=Hue(x*.35+phase*.2);intensity=.2+.8*(.5+.5*std::sin((x-phase)*6.283185307));break;
                case 6:intensity=std::fmod(phase,1.)<.45?1:.02;break;
                case 7:{double f=std::fmod(phase,2.);intensity=(f<.12||(f>.23&&f<.30))?1:.02;break;}
                case 8:intensity=std::pow(std::max(0.,std::sin(i*12.9898+phase*2.7)),12.);break;
                case 9:if(screen)color={(*screen)[i*3],(*screen)[i*3+1],(*screen)[i*3+2]};else intensity=0;break;
                case 10:if(p.musicRainbow)color=Hue(.33-x*.33);intensity=amplitude*(x<amplitude?1:.06);break;
                case 11:if(p.musicRainbow)color=Hue(x*.65+(time-started)*.08);intensity=amplitude;break;
                case 13:color=temperature<=40?BridgeColor{20,255,212}:(temperature>=75?BridgeColor{255,0,0}:Hue((1-(temperature-40)/35.)*.33));break;
                case 14:if(p.musicRainbow)color=Hue((time-started)*.08+x*.4);intensity=amplitude;break;
                case 15:if(p.musicRainbow)color=Hue(x*.7+(time-started)*.06);intensity=amplitude*(.35+.65*(.5+.5*std::cos((x-.5)*6.283185307)));break;
                case 16:{double d=x-std::fmod(phase*.4,1.);d-=std::floor(d);intensity=std::exp(-d*6);color=Hue(x+phase*.1);break;}
                case 17:intensity=.03+.97*std::pow(.5+.5*std::sin((x-phase)*6.283185307),3);break;
                default:intensity=0;break;
                }
                double deviceBrightness=kind==16&&s.strimer.mode==static_cast<uint32_t>(StrimerMode::FollowCenter)?static_cast<double>(s.strimer.studio.brightness)/100.:1.;
                double masterScale=std::clamp(p.brightness/100.*deviceBrightness,0.,1.);
                if(kind==16){
                    strimerMaxIntensity=std::max(strimerMaxIntensity,intensity);
                    strimerPalette[i*3]=static_cast<uint8_t>(std::lround(color.r*masterScale));
                    strimerPalette[i*3+1]=static_cast<uint8_t>(std::lround(color.g*masterScale));
                    strimerPalette[i*3+2]=static_cast<uint8_t>(std::lround(color.b*masterScale));
                }
                double brightness=std::clamp(intensity*masterScale,0.,1.);
                color={static_cast<uint8_t>(std::lround(color.r*brightness)),static_cast<uint8_t>(std::lround(color.g*brightness)),static_cast<uint8_t>(std::lround(color.b*brightness))};
                if(group<2)bridge.colors[i][group]=color;else{auto& output=group==2?pcb:(group==3?moon:strimer);output[i*3]=color.r;output[i*3+1]=color.g;output[i*3+2]=color.b;}
            }
            if(kind==16){
                if(MusicEffect(activeEff))strimerDriveLevel=amplitude;
                else if(activeEff==13)strimerDriveLevel=std::clamp((temperature-35)/45.,0.25,1.);
                else if(activeEff==16&&s.strimer.audioReactiveMeteor!=0)strimerDriveLevel=std::max(amplitude,.15*strimerMaxIntensity);
                else if(activeEff>1)strimerDriveLevel=std::clamp(strimerMaxIntensity,0.,1.);
                else strimerDriveLevel=activeEff==1?1.:0.;
            }
        }
        wasLinked=linked;
    }
};
}
