#pragma once
#include "ui_appearance.h"
#include <cstring>
#include <memory>
#include <objbase.h>
namespace hoshi {
// At most one reduced source and one viewport bitmap. No animation timer or GPU dependency.
class BackgroundCache {
 std::unique_ptr<Gdiplus::Bitmap> source,canvas,embeddedSky;
 bool embeddedSkyProbed=false,priorIncludeDim=true,priorIncludeBlur=true,priorIncludeThemeTint=true;
 AppearanceSettings prior{};std::wstring path,message;uint64_t stamp=0;
 unsigned decodes=0,builds=0;uint32_t automatic=0x8B5CF6;int cw=0,ch=0;
 static uint64_t Stamp(const std::wstring&p){WIN32_FILE_ATTRIBUTE_DATA d{};if(!GetFileAttributesExW(p.c_str(),GetFileExInfoStandard,&d))return 0;return (uint64_t(d.ftLastWriteTime.dwHighDateTime)<<32)^d.ftLastWriteTime.dwLowDateTime^d.nFileSizeLow;}
 static void Glow(Gdiplus::Graphics&g,float x,float y,float w,float h,Gdiplus::Color c){using namespace Gdiplus;GraphicsPath p;p.AddEllipse(x,y,w,h);PathGradientBrush b(&p);b.SetCenterColor(c);Color edge(0,c.GetR(),c.GetG(),c.GetB());int n=1;b.SetSurroundColors(&edge,&n);g.FillPath(&b,&p);}
 static void BoxBlur(Gdiplus::Bitmap&b,int radius){
  using namespace Gdiplus;Rect r(0,0,b.GetWidth(),b.GetHeight());BitmapData data{};
  if(r.Width<=0||r.Height<=0||radius<=0)return;
  if(b.LockBits(&r,ImageLockModeRead|ImageLockModeWrite,PixelFormat32bppPARGB,&data)!=Ok)return;
  int w=r.Width,h=r.Height;std::vector<BYTE> temp((size_t)w*h*4);auto*base=(BYTE*)data.Scan0;
  for(int y=0;y<h;y++)for(int c=0;c<4;c++){int sum=0;auto*row=base+y*data.Stride;for(int k=-radius;k<=radius;k++)sum+=row[std::clamp(k,0,w-1)*4+c];for(int x=0;x<w;x++){temp[((size_t)y*w+x)*4+c]=(BYTE)(sum/(radius*2+1));sum+=row[std::min(w-1,x+radius+1)*4+c]-row[std::max(0,x-radius)*4+c];}}
  for(int x=0;x<w;x++)for(int c=0;c<4;c++){int sum=0;for(int k=-radius;k<=radius;k++)sum+=temp[((size_t)std::clamp(k,0,h-1)*w+x)*4+c];for(int y=0;y<h;y++){base[y*data.Stride+x*4+c]=(BYTE)(sum/(radius*2+1));sum+=temp[((size_t)std::min(h-1,y+radius+1)*w+x)*4+c]-temp[((size_t)std::max(0,y-radius)*w+x)*4+c];}}
  b.UnlockBits(&data);
 }
 static void Blur(Gdiplus::Bitmap&b,int radius){
  using namespace Gdiplus;
  const int w=(int)b.GetWidth(),h=(int)b.GetHeight();
  if(w<=2||h<=2||radius<=0)return;
  const int dw=std::max(1,w/2),dh=std::max(1,h/2),dr=std::max(1,radius/2);
  Bitmap half(dw,dh,PixelFormat32bppPARGB);
  {
   Graphics dg(&half);
   dg.SetCompositingMode(CompositingModeSourceCopy);
   dg.SetInterpolationMode(InterpolationModeBilinear);
   dg.DrawImage(&b,Rect(0,0,dw,dh));
  }
  BoxBlur(half,dr);
  BoxBlur(half,std::max(1,dr*2/3));
  {
   Graphics ug(&b);
   ug.SetCompositingMode(CompositingModeSourceCopy);
   ug.SetInterpolationMode(InterpolationModeBilinear);
   ug.DrawImage(&half,Rect(0,0,w,h));
  }
 }
 static std::unique_ptr<Gdiplus::Bitmap> LoadEmbeddedCosmicSky(){
  HMODULE mod=GetModuleHandleW(nullptr);
  HRSRC res=FindResourceW(mod,MAKEINTRESOURCEW(201),RT_RCDATA);
  if(!res)return nullptr;
  DWORD sz=SizeofResource(mod,res);HGLOBAL hg=LoadResource(mod,res);
  const void* ptr=hg?LockResource(hg):nullptr;
  if(!ptr||!sz)return nullptr;
  HGLOBAL mem=GlobalAlloc(GMEM_MOVEABLE,sz);
  if(!mem)return nullptr;
  void* dst=GlobalLock(mem);
  if(!dst){GlobalFree(mem);return nullptr;}
  std::memcpy(dst,ptr,sz);
  GlobalUnlock(mem);
  IStream* stream=nullptr;
  if(CreateStreamOnHGlobal(mem,TRUE,&stream)!=S_OK||!stream){GlobalFree(mem);return nullptr;}
  auto bmp=std::unique_ptr<Gdiplus::Bitmap>(Gdiplus::Bitmap::FromStream(stream,FALSE));
  stream->Release();
  if(!bmp||bmp->GetLastStatus()!=Gdiplus::Ok||bmp->GetWidth()==0||bmp->GetHeight()==0)return nullptr;
  const UINT sw=bmp->GetWidth(),sh=bmp->GetHeight();
  const double ratio=std::min(1.,1920./std::max(sw,sh));
  const int rw=std::max(1,(int)(sw*ratio)),rh=std::max(1,(int)(sh*ratio));
  auto pre=std::make_unique<Gdiplus::Bitmap>(rw,rh,PixelFormat32bppPARGB);
  {
   Gdiplus::Graphics g(pre.get());
   g.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
   g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
   if(g.DrawImage(bmp.get(),Gdiplus::Rect(0,0,rw,rh))!=Gdiplus::Ok)return nullptr;
  }
  return pre;
 }
 Gdiplus::Bitmap* EnsureEmbeddedSky(){
  if(!embeddedSkyProbed){
   embeddedSkyProbed=true;
   embeddedSky=LoadEmbeddedCosmicSky();
  }
  return embeddedSky.get();
 }
 static bool SameKey(const AppearanceSettings&a,const AppearanceSettings&b,bool includeDim,bool includeBlur,bool includeThemeTint){
  const bool fa=Focus(a),fb=Focus(b);
  if(fa!=fb)return false;
  if(fa)return true;
  if(includeBlur&&a.blur!=b.blur)return false;
  if(includeDim&&a.dim!=b.dim)return false;
  if(a.wallpaper!=b.wallpaper)return false;
  if(a.wallpaper.empty())return includeThemeTint?(a.theme==b.theme):true;
  return a.fit==b.fit&&a.focalX==b.focalX&&a.focalY==b.focalY;
 }
 void Load(const std::wstring&p,uint64_t version){
  source.reset();path=p;stamp=version;message.clear();automatic=0x8B5CF6;
  if(p.empty())return;ImageInfo info;if(!ValidateImage(p,info,message))return;
  Gdiplus::Bitmap full(p.c_str(),FALSE);++decodes;if(full.GetLastStatus()!=Gdiplus::Ok||full.GetWidth()!=info.width||full.GetHeight()!=info.height){message=L"Wallpaper decode failed; procedural sky is shown.";return;}
  double ratio=std::min(1.,1920./std::max(info.width,info.height));int w=std::max(1,(int)(info.width*ratio)),h=std::max(1,(int)(info.height*ratio));
  auto reduced=std::make_unique<Gdiplus::Bitmap>(w,h,PixelFormat32bppPARGB);
  {Gdiplus::Graphics g(reduced.get());g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);if(g.DrawImage(&full,Gdiplus::Rect(0,0,w,h))!=Gdiplus::Ok){message=L"Wallpaper could not be decoded; safe sky fallback.";return;}}
  unsigned rr=0,gg=0,bb=0,count=0;for(int y=0;y<8;y++)for(int x=0;x<8;x++){Gdiplus::Color c;reduced->GetPixel((w-1)*x/7,(h-1)*y/7,&c);rr+=c.GetR();gg+=c.GetG();bb+=c.GetB();++count;}
  automatic=((96+rr/count*159/255)<<16)|((96+gg/count*159/255)<<8)|(96+bb/count*159/255);source=std::move(reduced);
 }
 void Sky(Gdiplus::Graphics&g,int w,int h,int theme,bool applyTint=true){using namespace Gdiplus;
  if(auto* art=EnsureEmbeddedSky()){
   const float sw=(float)art->GetWidth(),sh=(float)art->GetHeight();
   const float ratio=std::max(w/sw,h/sh),dw=sw*ratio,dh=sh*ratio;
   g.SetInterpolationMode(InterpolationModeBilinear);
   g.DrawImage(art,RectF((w-dw)*.5f,(h-dh)*.35f,dw,dh));
   if(applyTint&&theme==1){
    LinearGradientBrush tint(Rect(0,0,w,h),Color(72,6,142,214),Color(48,14,116,184),LinearGradientModeForwardDiagonal);
    g.FillRectangle(&tint,0,0,w,h);
   }else if(applyTint&&theme==2){
    LinearGradientBrush tint(Rect(0,0,w,h),Color(78,168,85,247),Color(52,192,38,211),LinearGradientModeForwardDiagonal);
    g.FillRectangle(&tint,0,0,w,h);
   }
   // Subtle center stage readability vignette preserving crisp planet/cloud flanks
   Glow(g,w*.18f,h*.08f,w*.78f,h*.84f,Color(54,4,6,18));
   return;
  }
  // High-detail procedural cosmic nebula fallback (for tests without linked RC resources)
  Color top=theme==2?Rgb(0x160936):(theme==1?Rgb(0x061938):Rgb(0x060A22));
  Color mid=theme==2?Rgb(0x231356):(theme==1?Rgb(0x0F2B5E):Rgb(0x111848));
  Color bottom=Rgb(0x050716);
  LinearGradientBrush gradient(Rect(0,0,w,h),top,bottom,LinearGradientModeVertical);
  Color colors[3]{top,mid,bottom};REAL pos[3]{0.f,0.52f,1.f};gradient.SetInterpolationColors(colors,pos,3);
  g.FillRectangle(&gradient,0,0,w,h);
  Glow(g,w*.14f,-h*.18f,w*.80f,h*.92f,theme==2?Color(165,168,85,247):Color(145,124,58,237));
  Glow(g,-w*.16f,h*.36f,w*.72f,h*.80f,Color(115,56,189,248));
  Glow(g,w*.48f,h*.38f,w*.76f,h*.78f,theme==1?Color(115,56,189,248):Color(125,168,85,247));
  const float px=w*.38f,py=-h*.02f,pr=w*.26f;
  Glow(g,px-pr*.18f,py-pr*.18f,pr*1.36f,pr*1.36f,Color(130,56,189,248));
  {
   GraphicsPath pp;pp.AddEllipse(px,py,pr,pr);
   PathGradientBrush pgb(&pp);pgb.SetCenterColor(Color(220,46,28,110));
   Color edge(245,56,189,248);int n=1;pgb.SetSurroundColors(&edge,&n);
   g.FillPath(&pgb,&pp);
  }
  Pen ringOuter(Color(165,125,211,252),3.2f),ringMid(Color(135,192,132,252),2.0f),ringInner(Color(110,56,189,248),1.4f);
  const auto saved=g.Save();g.TranslateTransform(px+pr*.5f,py+pr*.5f);g.RotateTransform(-15.f);
  g.DrawEllipse(&ringOuter,-pr*.92f,-pr*.18f,pr*1.84f,pr*.36f);
  g.DrawEllipse(&ringMid,-pr*.80f,-pr*.14f,pr*1.60f,pr*.28f);
  g.DrawEllipse(&ringInner,-pr*.68f,-pr*.11f,pr*1.36f,pr*.22f);
  g.Restore(saved);
  // Illuminated horizon cloud banks + stars
  for(int c=0;c<7;c++){
   Glow(g,-w*.04f+c*w*.04f,h*(0.52f+c*0.055f),w*.24f,h*.34f,Color(72,167,139,250));
   Glow(g,w*.84f-c*w*.03f,h*(0.55f+c*0.05f),w*.24f,h*.34f,Color(68,56,189,248));
  }
  unsigned seed=110731;for(int i=0;i<260;i++){
   seed=1664525*seed+1013904223;float x=(seed%10000)/10000.f*w;
   seed=1664525*seed+1013904223;float y=(seed%8800)/10000.f*h;
   float size=i%19==0?2.6f:(i%7==0?1.7f:1.1f);
   SolidBrush star(Color((BYTE)(65+i%180),i%11==0?165:228,i%11==0?215:236,255));
   g.FillEllipse(&star,x,y,size,size);
   if(i%29==0){Pen ray(Color(145,216,180,254),.9f);g.DrawLine(&ray,x-6,y+1,x+8,y+1);g.DrawLine(&ray,x+1,y-6,x+1,y+8);}
  }
 }
public:
 void Invalidate(){canvas.reset();cw=ch=0;}
 void Clear(){Invalidate();source.reset();embeddedSky.reset();embeddedSkyProbed=false;path.clear();stamp=0;}
 unsigned DecodeCount()const{return decodes;} unsigned BuildCount()const{return builds;}
 uint32_t AutoAccent()const{return automatic;}const std::wstring& Message()const{return message;}
 bool HasEmbeddedSky(){return EnsureEmbeddedSky()!=nullptr;}
 bool HasReadyBitmap(int width,int height,const AppearanceSettings&s,bool includeDim=true,bool includeBlur=true,bool includeThemeTint=true)const{
  double factor=std::min(1.,1920./std::max(width,height));int w=std::max(1,(int)(width*factor)),h=std::max(1,(int)(height*factor));
  const bool effTint=includeThemeTint||(embeddedSky==nullptr);
  return canvas&&w==cw&&h==ch&&priorIncludeDim==includeDim&&priorIncludeBlur==includeBlur&&priorIncludeThemeTint==effTint&&SameKey(s,prior,includeDim,includeBlur,effTint);
 }
 Gdiplus::Bitmap* CanvasBitmap(){return canvas.get();}
 void Prepare(int width,int height,const AppearanceSettings&s,const AppearanceStore&store,bool includeDim=true,bool includeBlur=true,bool includeThemeTint=true){using namespace Gdiplus;
  if(width<=0||height<=0)return;
  if(s.wallpaper.empty())automatic=s.theme==1?0x38BDF8:s.theme==2?0xA855F7:0x8B5CF6;
  auto desired=Focus(s)?L"":store.AssetPath(s.wallpaper);uint64_t version=desired.empty()?0:Stamp(desired);
  if(desired!=path||version!=stamp){Load(desired,version);Invalidate();}
  if(desired.empty()&&!Focus(s))EnsureEmbeddedSky();
  const bool effTint=includeThemeTint||(embeddedSky==nullptr);
  double factor=std::min(1.,1920./std::max(width,height));int w=std::max(1,(int)(width*factor)),h=std::max(1,(int)(height*factor));
  if(!canvas||w!=cw||h!=ch||priorIncludeDim!=includeDim||priorIncludeBlur!=includeBlur||priorIncludeThemeTint!=effTint||!SameKey(s,prior,includeDim,includeBlur,effTint)){
   canvas=std::make_unique<Bitmap>(w,h,PixelFormat32bppPARGB);cw=w;ch=h;prior=s;priorIncludeDim=includeDim;priorIncludeBlur=includeBlur;priorIncludeThemeTint=effTint;++builds;
   {Graphics g(canvas.get());g.SetSmoothingMode(SmoothingModeAntiAlias);g.Clear(Focus(s)?Rgb(0x04060E):Rgb(0x050714));if(!Focus(s)){
    if(source){float sw=(float)source->GetWidth(),sh=(float)source->GetHeight();float ratio=s.fit?std::min(w/sw,h/sh):std::max(w/sw,h/sh);float dw=sw*ratio,dh=sh*ratio;g.SetInterpolationMode(InterpolationModeBilinear);g.DrawImage(source.get(),RectF((w-dw)*s.focalX/100.f,(h-dh)*s.focalY/100.f,dw,dh));}else Sky(g,w,h,s.theme,effTint);
   }}
   if(includeBlur&&!Focus(s)&&s.blur)Blur(*canvas,s.blur==1?5:14);
   if(includeDim&&!Focus(s)&&s.dim>0){Graphics g(canvas.get());SolidBrush dim(Color((BYTE)(s.dim*255/100),5,7,20));g.FillRectangle(&dim,0,0,w,h);}
  }
 }
 void Draw(Gdiplus::Graphics&target,int width,int height,const AppearanceSettings&s,const AppearanceStore&store){using namespace Gdiplus;
  Prepare(width,height,s,store,true,true);if(!canvas)return;
  target.SetInterpolationMode(InterpolationModeBilinear);target.DrawImage(canvas.get(),Rect(0,0,width,height));
 }
};
}
