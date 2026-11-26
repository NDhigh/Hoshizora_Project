// Dual-backend cosmic glass components: 100% Direct2D + DirectWrite GPU when live, GDI+ for offline self-test/screenshots.
void Fill(Canvas&g,RectF r,Color c){
 if(g.IsGpu()){
  if(!c.GetA()||!g.gpuPtr->solidBrush)return;
  g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(c));
  g.rt->FillRectangle(GpuPresenter::ToD2Rect(r),g.gpuPtr->solidBrush);
  return;
 }
 SolidBrush b(c);g.cpu->FillRectangle(&b,r);
}
Color MixColor(Color a,Color b,float t){
 t=std::clamp(t,0.f,1.f);
 return Color(
  BYTE(std::lround(a.GetA()+(b.GetA()-a.GetA())*t)),
  BYTE(std::lround(a.GetR()+(b.GetR()-a.GetR())*t)),
  BYTE(std::lround(a.GetG()+(b.GetG()-a.GetG())*t)),
  BYTE(std::lround(a.GetB()+(b.GetB()-a.GetB())*t)));
}
Color ScaleAlpha(Color c,float mul){
 return Color(BYTE(std::lround(c.GetA()*std::clamp(mul,0.f,1.f))),c.GetR(),c.GetG(),c.GetB());
}
void DrawLine(Canvas&g,float x0,float y0,float x1,float y1,Color c,float width=1.f,bool roundCap=false){
 if(!c.GetA())return;
 if(g.IsGpu()){
  if(!g.gpuPtr->solidBrush)return;
  g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(c));
  g.rt->DrawLine(D2D1::Point2F(x0,y0),D2D1::Point2F(x1,y1),g.gpuPtr->solidBrush,width,roundCap?g.gpuPtr->roundStroke:nullptr);
  return;
 }
 Pen p(c,width);if(roundCap){p.SetStartCap(LineCapRound);p.SetEndCap(LineCapRound);}
 g.cpu->DrawLine(&p,x0,y0,x1,y1);
}
void DrawRect(Canvas&g,RectF r,Color c,float width=1.f){
 if(!c.GetA())return;
 if(g.IsGpu()){
  if(!g.gpuPtr->solidBrush)return;
  g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(c));
  g.rt->DrawRectangle(GpuPresenter::ToD2Rect(r),g.gpuPtr->solidBrush,width);
  return;
 }
 Pen p(c,width);g.cpu->DrawRectangle(&p,r);
}
void DrawEllipse(Canvas&g,RectF r,Color c,float width=1.f){
 if(!c.GetA())return;
 if(g.IsGpu()){
  if(!g.gpuPtr->solidBrush)return;
  g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(c));
  g.rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(r.X+r.Width*.5f,r.Y+r.Height*.5f),r.Width*.5f,r.Height*.5f),g.gpuPtr->solidBrush,width);
  return;
 }
 Pen p(c,width);g.cpu->DrawEllipse(&p,r);
}
void FillEllipse(Canvas&g,RectF r,Color c){
 if(!c.GetA())return;
 if(g.IsGpu()){
  if(!g.gpuPtr->solidBrush)return;
  g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(c));
  g.rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(r.X+r.Width*.5f,r.Y+r.Height*.5f),r.Width*.5f,r.Height*.5f),g.gpuPtr->solidBrush);
  return;
 }
 SolidBrush b(c);g.cpu->FillEllipse(&b,r);
}
void DrawArc(Canvas&g,RectF r,float startDeg,float sweepDeg,Color c,float width=1.f,bool roundCap=true){
 if(!c.GetA()||std::fabs(sweepDeg)<0.1f)return;
 if(g.IsGpu()){
  if(std::fabs(sweepDeg)>=359.9f){DrawEllipse(g,r,c,width);return;}
  if(!g.gpuPtr->factory||!g.gpuPtr->solidBrush)return;
  const float cx=r.X+r.Width*.5f,cy=r.Y+r.Height*.5f,rx=r.Width*.5f,ry=r.Height*.5f;
  const float a0=startDeg*3.14159265f/180.f,a1=(startDeg+sweepDeg)*3.14159265f/180.f;
  ID2D1PathGeometry* path=nullptr;
  if(FAILED(g.gpuPtr->factory->CreatePathGeometry(&path))||!path)return;
  ID2D1GeometrySink* sink=nullptr;
  if(SUCCEEDED(path->Open(&sink))){
   sink->BeginFigure(D2D1::Point2F(cx+rx*std::cos(a0),cy+ry*std::sin(a0)),D2D1_FIGURE_BEGIN_HOLLOW);
   D2D1_ARC_SEGMENT seg{};
   seg.point=D2D1::Point2F(cx+rx*std::cos(a1),cy+ry*std::sin(a1));
   seg.size=D2D1::SizeF(rx,ry);
   seg.rotationAngle=0.f;
   seg.sweepDirection=sweepDeg>=0.f?D2D1_SWEEP_DIRECTION_CLOCKWISE:D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE;
   seg.arcSize=std::fabs(sweepDeg)>180.f?D2D1_ARC_SIZE_LARGE:D2D1_ARC_SIZE_SMALL;
   sink->AddArc(&seg);
   sink->EndFigure(D2D1_FIGURE_END_OPEN);
   sink->Close();sink->Release();
   g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(c));
   g.rt->DrawGeometry(path,g.gpuPtr->solidBrush,width,roundCap?g.gpuPtr->roundStroke:nullptr);
  }
  path->Release();
  return;
 }
 Pen p(c,width);if(roundCap){p.SetStartCap(LineCapRound);p.SetEndCap(LineCapRound);}
 g.cpu->DrawArc(&p,r,startDeg,sweepDeg);
}
void DrawPolygon(Canvas&g,const PointF* pts,int count,Color c,float width=1.f,bool roundCap=true){
 if(!c.GetA()||count<2)return;
 if(g.IsGpu()){
  if(!g.gpuPtr->factory||!g.gpuPtr->solidBrush)return;
  ID2D1PathGeometry* path=nullptr;
  if(FAILED(g.gpuPtr->factory->CreatePathGeometry(&path))||!path)return;
  ID2D1GeometrySink* sink=nullptr;
  if(SUCCEEDED(path->Open(&sink))){
   std::vector<D2D1_POINT_2F> dp((size_t)count);
   for(int i=0;i<count;i++)dp[i]={pts[i].X,pts[i].Y};
   sink->BeginFigure(dp[0],D2D1_FIGURE_BEGIN_HOLLOW);
   sink->AddLines(&dp[1],(UINT)(count-1));
   sink->EndFigure(D2D1_FIGURE_END_CLOSED);
   sink->Close();sink->Release();
   g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(c));
   g.rt->DrawGeometry(path,g.gpuPtr->solidBrush,width,roundCap?g.gpuPtr->roundStroke:nullptr);
  }
  path->Release();
  return;
 }
 Pen p(c,width);if(roundCap){p.SetStartCap(LineCapRound);p.SetEndCap(LineCapRound);}
 g.cpu->DrawPolygon(&p,pts,count);
}
void DrawLines(Canvas&g,const PointF* pts,int count,Color c,float width=1.f,bool roundCap=true){
 if(!c.GetA()||count<2)return;
 if(g.IsGpu()){
  if(!g.gpuPtr->factory||!g.gpuPtr->solidBrush)return;
  ID2D1PathGeometry* path=nullptr;
  if(FAILED(g.gpuPtr->factory->CreatePathGeometry(&path))||!path)return;
  ID2D1GeometrySink* sink=nullptr;
  if(SUCCEEDED(path->Open(&sink))){
   std::vector<D2D1_POINT_2F> dp((size_t)count);
   for(int i=0;i<count;i++)dp[i]={pts[i].X,pts[i].Y};
   sink->BeginFigure(dp[0],D2D1_FIGURE_BEGIN_HOLLOW);
   sink->AddLines(&dp[1],(UINT)(count-1));
   sink->EndFigure(D2D1_FIGURE_END_OPEN);
   sink->Close();sink->Release();
   g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(c));
   g.rt->DrawGeometry(path,g.gpuPtr->solidBrush,width,roundCap?g.gpuPtr->roundStroke:nullptr);
  }
  path->Release();
  return;
 }
 Pen p(c,width);if(roundCap){p.SetStartCap(LineCapRound);p.SetEndCap(LineCapRound);}
 g.cpu->DrawLines(&p,pts,count);
}
void AddRoundRect(GraphicsPath&p,RectF r,float radius){
 float rad=std::min(radius,std::min(r.Width,r.Height)*.5f);
 if(rad<=0.5f){p.AddRectangle(r);return;}
 float d=rad*2.f;
 p.AddArc(r.X,r.Y,d,d,180,90);p.AddArc(r.GetRight()-d,r.Y,d,d,270,90);
 p.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);p.AddArc(r.X,r.GetBottom()-d,d,d,90,90);
 p.CloseFigure();
}
void Round(Canvas&g,RectF r,float radius,Color fill,Color border=Color(0,0,0,0),float borderWidth=1.f){
 if(g.IsGpu()){
  const float rad=std::min(radius,std::min(r.Width,r.Height)*.5f);
  const D2D1_ROUNDED_RECT rr{GpuPresenter::ToD2Rect(r),rad,rad};
  if(fill.GetA()&&g.gpuPtr->solidBrush){
   g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(fill));
   g.rt->FillRoundedRectangle(rr,g.gpuPtr->solidBrush);
  }
  if(border.GetA()&&g.gpuPtr->solidBrush){
   g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(border));
   g.rt->DrawRoundedRectangle(rr,g.gpuPtr->solidBrush,borderWidth);
  }
  return;
 }
 GraphicsPath p;AddRoundRect(p,r,radius);
 if(fill.GetA()){SolidBrush b(fill);g.cpu->FillPath(&b,&p);}
 if(border.GetA()){Pen pen(border,borderWidth);g.cpu->DrawPath(&pen,&p);}
}
void FillRoundRectLinearGrad(Canvas&g,RectF r,float radius,Color c0,Color c1,bool vertical=false,Color border=Color(0,0,0,0),float borderWidth=1.f){
 if(g.IsGpu()){
  const float rad=std::min(radius,std::min(r.Width,r.Height)*.5f);
  const D2D1_ROUNDED_RECT rr{GpuPresenter::ToD2Rect(r),rad,rad};
  if(c0.GetA()||c1.GetA()){
   D2D1_GRADIENT_STOP gs[2]{{0.f,GpuPresenter::ToD2Color(c0)},{1.f,GpuPresenter::ToD2Color(c1)}};
   ID2D1GradientStopCollection* sc=nullptr;
   if(SUCCEEDED(g.rt->CreateGradientStopCollection(gs,2,&sc))&&sc){
    ID2D1LinearGradientBrush* lb=nullptr;
    const D2D1_POINT_2F p1=vertical?D2D1::Point2F(r.X,r.GetBottom()):D2D1::Point2F(r.GetRight(),r.GetBottom());
    if(SUCCEEDED(g.rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.X,r.Y),p1),sc,&lb))&&lb){
     g.rt->FillRoundedRectangle(rr,lb);
     lb->Release();
    }
    sc->Release();
   }
  }
  if(border.GetA()&&g.gpuPtr->solidBrush){
   g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(border));
   g.rt->DrawRoundedRectangle(rr,g.gpuPtr->solidBrush,borderWidth);
  }
  return;
 }
 GraphicsPath p;AddRoundRect(p,r,radius);
 if(c0.GetA()||c1.GetA()){
  LinearGradientBrush grad(PointF(r.X,r.Y),vertical?PointF(r.X,r.GetBottom()):PointF(r.GetRight(),r.GetBottom()),c0,c1);
  g.cpu->FillPath(&grad,&p);
 }
 if(border.GetA()){Pen pen(border,borderWidth);g.cpu->DrawPath(&pen,&p);}
}
void FillRectVertGrad(Canvas&g,RectF r,Color topCol,Color botCol){
 if(g.IsGpu()){
  D2D1_GRADIENT_STOP gs[2]{{0.f,GpuPresenter::ToD2Color(topCol)},{1.f,GpuPresenter::ToD2Color(botCol)}};
  ID2D1GradientStopCollection* sc=nullptr;
  if(SUCCEEDED(g.rt->CreateGradientStopCollection(gs,2,&sc))&&sc){
   ID2D1LinearGradientBrush* lb=nullptr;
   if(SUCCEEDED(g.rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.X,r.Y),D2D1::Point2F(r.X,r.GetBottom())),sc,&lb))&&lb){
    g.rt->FillRectangle(GpuPresenter::ToD2Rect(r),lb);
    lb->Release();
   }
   sc->Release();
  }
  return;
 }
 LinearGradientBrush lg(PointF(r.X,r.Y),PointF(r.X,r.GetBottom()),topCol,botCol);
 g.cpu->FillRectangle(&lg,r);
}
void FillRadialGlowEllipse(Canvas&g,RectF r,Color centerCol,Color edgeCol){
 if(g.IsGpu()){
  D2D1_GRADIENT_STOP gs[2]{{0.f,GpuPresenter::ToD2Color(centerCol)},{1.f,GpuPresenter::ToD2Color(edgeCol)}};
  ID2D1GradientStopCollection* sc=nullptr;
  if(SUCCEEDED(g.rt->CreateGradientStopCollection(gs,2,&sc))&&sc){
   ID2D1RadialGradientBrush* rb=nullptr;
   const float cx=r.X+r.Width*.5f,cy=r.Y+r.Height*.5f;
   if(SUCCEEDED(g.rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(D2D1::Point2F(cx,cy),D2D1::Point2F(0,0),r.Width*.5f,r.Height*.5f),sc,&rb))&&rb){
    g.rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx,cy),r.Width*.5f,r.Height*.5f),rb);
    rb->Release();
   }
   sc->Release();
  }
  return;
 }
 GraphicsPath p;p.AddEllipse(r);
 PathGradientBrush pb(&p);pb.SetCenterColor(centerCol);
 int n=1;pb.SetSurroundColors(&edgeCol,&n);
 g.cpu->FillPath(&pb,&p);
}
void DrawFocusRing(Canvas&g,RectF r,float radius){
 RectF out(r.X-2.5f,r.Y-2.5f,r.Width+5.f,r.Height+5.f);
 Round(g,out,radius+2.5f,Color(0,0,0,0),Color(65,120,231,248),3.f);
 Round(g,out,radius+2.5f,Color(0,0,0,0),Color(235,120,231,248),1.6f);
}
void DrawDiagonalSweep(Canvas&g,RectF r,float radius,float frac,float angleDeg,Color glintPeak,Color glintEdge,float widthRatio=0.34f){
 if(frac<0.f||frac>1.f||r.Width<=8.f||r.Height<=8.f)return;
 const float bandW=std::max(28.f,r.Width*widthRatio);
 const float angleRad=std::fabs(angleDeg)*3.14159265f/180.f;
 const float cosA=std::max(0.2f,std::cos(angleRad)),sinA=std::sin(angleRad);
 const float halfProj=(bandW*0.5f+r.Height*0.5f*sinA)/cosA;
 const float margin=std::max(bandW*1.1f,halfProj+4.f);
 const float travel=r.Width+margin*2.f;
 const float cx=r.X-margin+travel*frac;
 const float cy=r.Y+r.Height*.5f;
 const float rad=std::max(0.f,std::min(radius,std::min(r.Width,r.Height)*.5f));
 if(g.IsGpu()){
  if(!g.gpuPtr->sweepBrush)return;
  g.gpuPtr->sweepBrush->SetStartPoint(D2D1::Point2F(cx-bandW*.5f,cy));
  g.gpuPtr->sweepBrush->SetEndPoint(D2D1::Point2F(cx+bandW*.5f,cy));
  g.gpuPtr->sweepBrush->SetTransform(GpuPresenter::RotateAround(angleDeg,cx,cy));
  g.gpuPtr->sweepBrush->SetOpacity(std::clamp(glintPeak.GetA()/102.f,0.f,1.f));
  g.rt->FillRoundedRectangle(D2D1::RoundedRect(GpuPresenter::ToD2Rect(r),rad,rad),g.gpuPtr->sweepBrush);
  g.gpuPtr->sweepBrush->SetTransform(D2D1::Matrix3x2F::Identity());
  g.gpuPtr->sweepBrush->SetOpacity(1.f);
  return;
 }
 const float hSpan=(r.Height/cosA)+bandW*(sinA/cosA)+16.f;
 GraphicsPath clipPath;AddRoundRect(clipPath,r,radius);
 const auto saved=g.cpu->Save();
 g.cpu->SetClip(&clipPath,CombineModeIntersect);
 g.cpu->TranslateTransform(cx,cy);
 g.cpu->RotateTransform(angleDeg);
 RectF rect(-bandW*.5f,-hSpan*.5f,bandW,hSpan);
 LinearGradientBrush grad(rect,Color(0,glintEdge.GetR(),glintEdge.GetG(),glintEdge.GetB()),Color(0,glintEdge.GetR(),glintEdge.GetG(),glintEdge.GetB()),LinearGradientModeHorizontal);
 Color stops[4]{Color(0,glintEdge.GetR(),glintEdge.GetG(),glintEdge.GetB()),glintEdge,glintPeak,Color(0,glintEdge.GetR(),glintEdge.GetG(),glintEdge.GetB())};
 REAL pos[4]{0.f,0.28f,0.52f,1.f};grad.SetInterpolationColors(stops,pos,4);
 g.cpu->FillRectangle(&grad,rect);
 g.cpu->Restore(saved);
}
void DrawRadialSheen(Canvas&g,RectF r,float radius,float intensity){
 if(intensity<=0.02f)return;
 const float rad=std::max(0.f,std::min(radius,std::min(r.Width,r.Height)*.5f));
 if(g.IsGpu()){
  if(!g.gpuPtr->sheenBrush)return;
  const float ex=r.X+r.Width*.30f,ey=r.Y+r.Height*.15f;
  g.gpuPtr->sheenBrush->SetCenter(D2D1::Point2F(ex,ey));
  g.gpuPtr->sheenBrush->SetRadiusX(r.Width*.55f);
  g.gpuPtr->sheenBrush->SetRadiusY(r.Height*.60f);
  g.gpuPtr->sheenBrush->SetOpacity(std::clamp(intensity,0.f,1.f));
  g.rt->FillRoundedRectangle(D2D1::RoundedRect(GpuPresenter::ToD2Rect(r),rad,rad),g.gpuPtr->sheenBrush);
  g.gpuPtr->sheenBrush->SetOpacity(1.f);
  return;
 }
 GraphicsPath gp;AddRoundRect(gp,r,radius);
 const auto saved=g.cpu->Save();
 g.cpu->SetClip(&gp,CombineModeIntersect);
 GraphicsPath ep;ep.AddEllipse(r.X-r.Width*.25f,r.Y-r.Height*.45f,r.Width*1.1f,r.Height*1.2f);
 PathGradientBrush pb(&ep);
 pb.SetCenterColor(Color(BYTE(54.f*intensity),182,155,255));
 Color edge(0,56,189,248);int n=1;pb.SetSurroundColors(&edge,&n);
 g.cpu->FillPath(&pb,&ep);
 g.cpu->Restore(saved);
}

// 3-pass separable box blur cache (= genuine Gaussian soft bloom, cached once on VRAM when GPU active)
struct CachedBloom { std::unique_ptr<Bitmap> bmp; int pad=0,w=0,h=0; uint64_t lastUsed=0; };
std::unordered_map<uint64_t,CachedBloom> bloomCache;
uint64_t bloomUseClock=0;
std::unique_ptr<StringFormat> strFmtCache[6];

inline void BoxBlurAlphaPass(BYTE* src,BYTE* dst,int w,int h,int stride,int rad){
 if(rad<=0)return;
 const int div=rad*2+1;
 for(int y=0;y<h;y++){
  const BYTE* row=src+y*stride;BYTE* out=dst+y*w*4;
  int sr=0,sg=0,sb=0,sa=0;
  for(int k=-rad;k<=rad;k++){const int ix=std::clamp(k,0,w-1)*4;sb+=row[ix];sg+=row[ix+1];sr+=row[ix+2];sa+=row[ix+3];}
  for(int x=0;x<w;x++){
   const int ox=x*4;out[ox]=BYTE(sb/div);out[ox+1]=BYTE(sg/div);out[ox+2]=BYTE(sr/div);out[ox+3]=BYTE(sa/div);
   const int addX=std::min(w-1,x+rad+1)*4,subX=std::max(0,x-rad)*4;
   sb+=row[addX]-row[subX];sg+=row[addX+1]-row[subX+1];sr+=row[addX+2]-row[subX+2];sa+=row[addX+3]-row[subX+3];
  }
 }
 for(int x=0;x<w;x++){
  int sr=0,sg=0,sb=0,sa=0;
  for(int k=-rad;k<=rad;k++){const int iy=std::clamp(k,0,h-1)*w*4+x*4;sb+=dst[iy];sg+=dst[iy+1];sr+=dst[iy+2];sa+=dst[iy+3];}
  for(int y=0;y<h;y++){
   BYTE* out=src+y*stride+x*4;
   out[0]=BYTE(sb/div);out[1]=BYTE(sg/div);out[2]=BYTE(sr/div);out[3]=BYTE(sa/div);
   const int addY=std::min(h-1,y+rad+1)*w*4+x*4,subY=std::max(0,y-rad)*w*4+x*4;
   sb+=dst[addY]-dst[subY];sg+=dst[addY+1]-dst[subY+1];sr+=dst[addY+2]-dst[subY+2];sa+=dst[addY+3]-dst[subY+3];
  }
 }
}
void DrawGlowHaloScaled(Canvas&g,RectF baseRect,RectF drawRect,float radius,Color glowColor,float spread=8.f,int=4){
 if(glowColor.GetA()<4||baseRect.Width<=2.f||baseRect.Height<=2.f||drawRect.Width<=2.f||drawRect.Height<=2.f)return;
 const int qw=std::max(4,(int)std::lround(baseRect.Width)),qh=std::max(4,(int)std::lround(baseRect.Height));
 const int qrad=std::max(1,(int)std::lround(std::min(radius,std::min(baseRect.Width,baseRect.Height)*.5f)));
 const int bRad=std::clamp((int)std::lround(spread*0.52f),2,9);
 const int pad=bRad*3+2;
 const uint64_t key=(uint64_t(qw)<<48)|(uint64_t(qh)<<32)|(uint64_t(qrad&0xFF)<<24)|(uint64_t(bRad&0xF)<<20)|(uint64_t(glowColor.GetR()>>2)<<12)|(uint64_t(glowColor.GetG()>>2)<<6)|uint64_t(glowColor.GetB()>>2);
 auto it=bloomCache.find(key);
 if(it==bloomCache.end()){
  while(bloomCache.size()>=192){
   auto victim=bloomCache.begin();
   for(auto cur=bloomCache.begin();cur!=bloomCache.end();++cur)if(cur->second.lastUsed<victim->second.lastUsed)victim=cur;
   const uint64_t vKey=victim->first;
   auto git=gpu.bloomGpuCache.find(vKey);
   if(git!=gpu.bloomGpuCache.end()){if(git->second)git->second->Release();gpu.bloomGpuCache.erase(git);}
   bloomCache.erase(victim);
  }
  const int bw=qw+pad*2,bh=qh+pad*2;
  auto bmp=std::make_unique<Bitmap>(bw,bh,PixelFormat32bppPARGB);
  {
   Graphics bgG(bmp.get());bgG.SetSmoothingMode(SmoothingModeAntiAlias);bgG.Clear(Color(0,0,0,0));
   GraphicsPath gp;AddRoundRect(gp,RectF((float)pad-1.f,(float)pad-1.f,(float)qw+2.f,(float)qh+2.f),(float)qrad+1.f);
   SolidBrush sb(Color(255,glowColor.GetR(),glowColor.GetG(),glowColor.GetB()));
   bgG.FillPath(&sb,&gp);
  }
  Rect lr(0,0,bw,bh);BitmapData data{};
  if(bmp->LockBits(&lr,ImageLockModeRead|ImageLockModeWrite,PixelFormat32bppPARGB,&data)==Ok){
   std::vector<BYTE> tmp((size_t)bw*bh*4);
   auto* base=static_cast<BYTE*>(data.Scan0);
   const int pass1=std::max(1,bRad/2+1),pass2=std::max(1,bRad-1);
   BoxBlurAlphaPass(base,tmp.data(),bw,bh,data.Stride,pass1);
   BoxBlurAlphaPass(base,tmp.data(),bw,bh,data.Stride,pass2);
   BoxBlurAlphaPass(base,tmp.data(),bw,bh,data.Stride,pass1);
   bmp->UnlockBits(&data);
  }
  it=bloomCache.emplace(key,CachedBloom{std::move(bmp),pad,bw,bh,++bloomUseClock}).first;
 }else{
  it->second.lastUsed=++bloomUseClock;
 }
 const auto& cb=it->second;
 const float aScale=std::clamp(glowColor.GetA()/255.f*0.85f,0.f,1.f);
 const float sx=baseRect.Width>1.f?(drawRect.Width/baseRect.Width):1.f;
 const float sy=baseRect.Height>1.f?(drawRect.Height/baseRect.Height):1.f;
 const float padX=cb.pad*sx,padY=cb.pad*sy;
 const RectF dstR(drawRect.X-padX,drawRect.Y-padY,drawRect.Width+padX*2.f,drawRect.Height+padY*2.f);
 if(g.IsGpu()){
  auto& gc=g.gpuPtr->bloomGpuCache;
  ID2D1Bitmap*& gb=gc[key];
  if(!gb&&cb.bmp)GpuPresenter::UploadBitmap(g.gpuPtr->rt,*cb.bmp,gb);
  if(gb)g.rt->DrawBitmap(gb,GpuPresenter::ToD2Rect(dstR),aScale,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
  return;
 }
 ImageAttributes attr;
 ColorMatrix cm{{{1,0,0,0,0},{0,1,0,0,0},{0,0,1,0,0},{0,0,0,aScale,0},{0,0,0,0,1}}};
 attr.SetColorMatrix(&cm);
 g.cpu->DrawImage(cb.bmp.get(),dstR,0,0,(REAL)cb.w,(REAL)cb.h,UnitPixel,&attr);
}
void DrawGlowHalo(Canvas&g,RectF r,float radius,Color glowColor,float spread=8.f,int=4){
 DrawGlowHaloScaled(g,r,r,radius,glowColor,spread);
}
void ClearComponentCaches(){
 bloomCache.clear();
 bloomUseClock=0;
 for(auto&f:strFmtCache)f.reset();
 gpu.ReleaseBloomCache();
 gpu.ReleaseLayoutCache();
}
void DrawSparkle(Canvas&g,float cx,float cy,float r,Color c){
 float inner=r*.28f;
 if(g.IsGpu()){
  g.gpuPtr->DrawSparkleOn(g.rt,g.CurrentD2Transform(),cx,cy,r,GpuPresenter::ToD2Color(c));
  FillEllipse(g,RectF(cx-inner*.5f,cy-inner*.5f,inner,inner),Color(BYTE(c.GetA()*0.92f),255,255,255));
  return;
 }
 PointF pts[8]{{cx,cy-r},{cx+inner,cy-inner},{cx+r,cy},{cx+inner,cy+inner},{cx,cy+r},{cx-inner,cy+inner},{cx-r,cy},{cx-inner,cy-inner}};
 SolidBrush b(c);g.cpu->FillPolygon(&b,pts,8);
 SolidBrush core(Color(BYTE(c.GetA()*0.92f),255,255,255));g.cpu->FillEllipse(&core,RectF(cx-inner*.5f,cy-inner*.5f,inner,inner));
}
void FillPillGradient(Canvas&g,RectF r,float radius,BYTE alpha=255,Color border=Color(215,216,180,254),bool topBevel=true){
 if(g.IsGpu()){
  const float rad=std::min(radius,std::min(r.Width,r.Height)*.5f);
  const D2D1_ROUNDED_RECT rr{GpuPresenter::ToD2Rect(r),rad,rad};
  if(g.gpuPtr->pillBrush){
   g.gpuPtr->pillBrush->SetStartPoint(D2D1::Point2F(r.X,r.Y));
   g.gpuPtr->pillBrush->SetEndPoint(D2D1::Point2F(r.GetRight(),r.GetBottom()));
   g.gpuPtr->pillBrush->SetOpacity(alpha/255.f);
   g.rt->FillRoundedRectangle(rr,g.gpuPtr->pillBrush);
  }
  if(topBevel)DrawLine(g,r.X+radius,r.Y+1.f,r.GetRight()-radius,r.Y+1.f,Color(BYTE(alpha*.36f),255,255,255),1.f);
  if(border.GetA()&&g.gpuPtr->solidBrush){
   g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(border));
   g.rt->DrawRoundedRectangle(rr,g.gpuPtr->solidBrush,1.f);
  }
  return;
 }
 GraphicsPath p;AddRoundRect(p,r,radius);
 LinearGradientBrush grad(PointF(r.X,r.Y),PointF(r.GetRight(),r.GetBottom()),Color(alpha,99,102,241),Color(alpha,192,132,252));
 Color stops[3]{Color(alpha,99,102,241),Color(alpha,147,51,234),Color(alpha,192,132,252)};
 REAL pos[3]{0.f,0.55f,1.f};grad.SetInterpolationColors(stops,pos,3);
 g.cpu->FillPath(&grad,&p);
 if(topBevel){Pen bevel(Color(BYTE(alpha*.36f),255,255,255),1.f);g.cpu->DrawLine(&bevel,r.X+radius,r.Y+1.f,r.GetRight()-radius,r.Y+1.f);}
 if(border.GetA()){Pen pen(border,1.f);g.cpu->DrawPath(&pen,&p);}
}
void GlassPanel(Canvas&g,RectF r,float radius,bool subpanel=false,int arriveSlot=-1){
 const bool caching=g.IsGpu()&&(motion.buildingChromeCache||motion.buildingStageCache);
 float aMul=1.f,dy=0.f;
 if(!caching&&arriveSlot>=0)MotionPanelArrive(arriveSlot,aMul,dy);
 RectF dr(r.X,r.Y+dy,r.Width,r.Height);
 if(subpanel){
  const BYTE a=hoshi::Focus(appearance)?BYTE(255*aMul):BYTE(std::max(105,int(panel.GetA())-24)*aMul);
  Round(g,dr,radius,Color(a,9,13,34),Color(BYTE((hoshi::Focus(appearance)?190:74)*aMul),165,180,252));
  DrawLine(g,dr.X+radius,dr.Y+1.f,dr.GetRight()-radius,dr.Y+1.f,Color(BYTE(28*aMul),255,255,255),1.f);
  return;
 }
 if(!hoshi::Focus(appearance))DrawGlowHalo(g,dr,radius,Color(BYTE(90*aMul),2,4,15),7.f);
 Round(g,dr,radius,ScaleAlpha(panel,aMul),ScaleAlpha(line,aMul),1.f);
 if(!hoshi::Focus(appearance)&&dr.Width>260.f){
  if(g.IsGpu()&&g.gpuPtr->glassSheenBrush){
   const float rad=std::min(radius,std::min(dr.Width,dr.Height)*.5f);
   g.gpuPtr->glassSheenBrush->SetStartPoint(D2D1::Point2F(dr.X,dr.Y));
   g.gpuPtr->glassSheenBrush->SetEndPoint(D2D1::Point2F(dr.GetRight(),dr.GetBottom()));
   g.gpuPtr->glassSheenBrush->SetOpacity(aMul);
   g.rt->FillRoundedRectangle(D2D1::RoundedRect(GpuPresenter::ToD2Rect(dr),rad,rad),g.gpuPtr->glassSheenBrush);
   g.gpuPtr->glassSheenBrush->SetOpacity(1.f);
  }else{
   FillRoundRectLinearGrad(g,dr,radius,Color(BYTE(26*aMul),167,139,250),Color(0,56,189,248));
  }
 }
 DrawLine(g,dr.X+radius,dr.Y+1.f,dr.GetRight()-radius,dr.Y+1.f,Color(BYTE(55*aMul),226,220,255),1.f);
}
void Text(Canvas&g,const std::wstring&s,float x,float y,float w,float h,float size,Color color,bool bold=false,StringAlignment align=StringAlignmentNear,bool singleLine=false){
 if(g.IsGpu()){
  if(s.empty()||!g.gpuPtr->solidBrush)return;
  const float p0x=std::round(g.rootOx+x*g.rootSc),p0y=std::round(g.rootOy+y*g.rootSc);
  const float p1x=std::round(g.rootOx+(x+w)*g.rootSc),p1y=std::round(g.rootOy+(y+h)*g.rootSc);
  const int wPx=std::max(1,(int)std::lround(p1x-p0x)),hPx=std::max(1,(int)std::lround(p1y-p0y));
  const int pixels=std::max(1,(int)std::lround(size*g.rootSc));
  const D2D1::Matrix3x2F savedT=g.CurrentD2Transform();
  g.rt->SetTransform(D2D1::Matrix3x2F::Identity());
  g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(color));
  if(IDWriteTextLayout* layout=g.gpuPtr->GetTextLayout(s,pixels,bold,align,singleLine,wPx,hPx)){
   g.rt->DrawTextLayout(D2D1::Point2F(p0x,p0y),layout,g.gpuPtr->solidBrush,D2D1_DRAW_TEXT_OPTIONS_CLIP);
  }else if(IDWriteTextFormat* fmt=g.gpuPtr->GetTextFormat(pixels,bold,align,singleLine)){
   const D2D1_RECT_F dr=D2D1::RectF(p0x,p0y,p0x+(float)wPx,p0y+(float)hPx);
   g.rt->DrawText(s.c_str(),(UINT32)s.size(),fmt,&dr,g.gpuPtr->solidBrush,D2D1_DRAW_TEXT_OPTIONS_CLIP,DWRITE_MEASURING_MODE_NATURAL);
  }
  g.rt->SetTransform(savedT);
  return;
 }
 Matrix transform;g.cpu->GetTransform(&transform);REAL m[6]{};transform.GetElements(m);
 PointF corners[2]{{x,y},{x+w,y+h}};transform.TransformPoints(corners,2);
 const int pixels=std::max(1,(int)std::lround(size*std::hypot(m[2],m[3])));
 int key=pixels*2+(bold?1:0);auto& f=fontCache[key];if(!f){
  f=std::make_unique<Font>(bold?L"Segoe UI":L"Segoe UI Semibold",(REAL)pixels,bold?FontStyleBold:FontStyleRegular,UnitPixel);
  if(f->GetLastStatus()!=Ok)f=std::make_unique<Font>(L"Segoe UI",(REAL)pixels,bold?FontStyleBold:FontStyleRegular,UnitPixel);
 }
 const int fmtKey=(int)align+(singleLine?3:0);
 auto& fmt=strFmtCache[fmtKey];
 if(!fmt){
  fmt=std::make_unique<StringFormat>();
  fmt->SetAlignment(align);fmt->SetLineAlignment(StringAlignmentCenter);fmt->SetTrimming(StringTrimmingEllipsisCharacter);
  if(singleLine)fmt->SetFormatFlags(StringFormatFlagsNoWrap);
 }
 const auto saved=g.cpu->Save();g.cpu->ResetTransform();g.cpu->SetPageUnit(UnitPixel);g.cpu->SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);g.cpu->SetTextContrast(4);
 SolidBrush b(color);
 RectF rect(std::round(corners[0].X),std::round(corners[0].Y),std::round(corners[1].X)-std::round(corners[0].X),std::round(corners[1].Y)-std::round(corners[0].Y));
 g.cpu->DrawString(s.c_str(),(INT)s.size(),f.get(),rect,fmt.get(),&b);g.cpu->Restore(saved);
}
void Rule(Canvas&g,float x,float y,float w){DrawLine(g,x,y,x+w,y,Color(52,165,180,252),1.f);}
void Register(int id,RectF box,const std::wstring&label){if(activeHitSink)activeHitSink->push_back({id,box,label});}
std::wstring DropdownLabelAdjust(const std::wstring&label,bool open){
 if(!open)return label;
 std::wstring out=label;
 auto pos=out.rfind(L'▾');
 if(pos!=std::wstring::npos)out[pos]=L'▴';
 return out;
}
void PaintDynamicOverlayForCard(Canvas&g,const TrackedShimmerRect&ov){
 if(!g.IsGpu())return;
 const ControlMotion& cm=ov.enabled?MotionGetControl(ov.id):ControlMotion{};
 const float hv=ov.enabled?cm.hover:0.f;
 const float pr=ov.enabled?cm.press:0.f;
 const float shine=(ov.enabled&&ov.isTile&&ov.selected)?MotionConstellationShineFrac():-1.f;
 const float ambSweep=(ov.enabled&&(ov.primary||ov.glow))?MotionCometSweepFrac():-1.f;
 if(hv<=0.01f&&pr<=0.01f&&cm.sweep<0.f&&ambSweep<0.f&&shine<0.f)return;
 const float rad=std::max(0.f,std::min(ov.radius,std::min(ov.box.Width,ov.box.Height)*.5f));
 const D2D1_ROUNDED_RECT rr{GpuPresenter::ToD2Rect(ov.box),rad,rad};
 // 1. Interior surface sheen on hover
 if(hv>0.01f&&!ov.selected&&!(ov.primary||ov.glow)){
  DrawRadialSheen(g,ov.box,rad,hv*(ov.isTile?1.f:0.82f));
 }
 // 2. Press dim tint inside card
 if(pr>0.02f&&g.gpuPtr->solidBrush){
  g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(Color(BYTE(38*pr),6,9,24)));
  g.rt->FillRoundedRectangle(rr,g.gpuPtr->solidBrush);
 }
 // 3. Specular diagonal sweeps (ambient/constellation shine and hover sweep compose independently without mid-sweep cutoffs)
 if(ambSweep>=0.f){
  if(ov.id==1099)DrawDiagonalSweep(g,ov.box,rad,ambSweep,20.f,Color(44,225,218,255),Color(20,120,231,248),0.28f);
  else DrawDiagonalSweep(g,ov.box,rad,ambSweep,20.f,Color(64,217,245,255),Color(24,140,220,255),0.32f);
 }else if(shine>=0.f){
  DrawDiagonalSweep(g,ov.box,rad,shine,24.f,Color(60,235,224,255),Color(22,140,217,255),0.28f);
 }
 if(cm.sweep>=0.f){
  DrawDiagonalSweep(g,ov.box,rad,cm.sweep,18.f,Color(ov.isTile?78:88,255,255,255),Color(28,120,231,248),0.34f);
 }
 // 4. Crisp rim borders last so diagonal sweeps never dull or fragment the outer edge
 if(hv>0.01f&&g.gpuPtr->solidBrush){
  if(!ov.selected&&!(ov.primary||ov.glow)){
   g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(ScaleAlpha(Color(185,167,139,250),hv)));
   g.rt->DrawRoundedRectangle(rr,g.gpuPtr->solidBrush,1.3f);
  }else{
   g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(ScaleAlpha(Color(95,236,220,255),hv)));
   g.rt->DrawRoundedRectangle(rr,g.gpuPtr->solidBrush,1.4f);
  }
 }
 if(pr>0.02f&&g.gpuPtr->solidBrush){
  g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(Color(BYTE(160*pr),216,180,254)));
  g.rt->DrawRoundedRectangle(rr,g.gpuPtr->solidBrush,1.2f);
 }
}
void Button(Canvas&g,int id,RectF r,const std::wstring&label,bool selected=false,bool primary=false,bool enabled=true,bool pill=false,bool glow=false){
 const bool caching=g.IsGpu()&&(motion.buildingChromeCache||motion.buildingStageCache);
 const ControlMotion& cm=(enabled&&!caching)?MotionGetControl(id):ControlMotion{};
 const float hv=(enabled&&!caching)?cm.hover:0.f,pr=(enabled&&!caching)?cm.press:0.f;
 const bool dropOpen=enabled&&IsDropdownOpenFor(id);
 const float liftY=(enabled&&!caching&&!motion.gpuCompositing&&!MotionReduced())?(-1.6f*hv+1.2f*pr):0.f;
 const RectF dr(r.X,r.Y+liftY,r.Width,r.Height);
 const float rad=pill?dr.Height*.5f:9.f;
 const float textSz=dr.Height<=28.f?11.5f:12.5f;
 const std::wstring drawnLabel=DropdownLabelAdjust(label,dropOpen);
 const float ambSweep=(enabled&&!caching&&(primary||glow)&&g.IsGpu())?MotionCometSweepFrac():-1.f;
 const bool isTileButton=(!pill&&r.Width>=56.f&&r.Height>=26.f&&((id>=900&&id<=914)||(id>=1220&&id<=1255)));
 if(caching&&activeOverlaySink&&id>0&&enabled)activeOverlaySink->push_back({id,r,rad,selected,primary,glow,enabled,isTileButton});
 if(enabled&&(primary||glow)){
  DrawGlowHalo(g,dr,rad,Color(BYTE(105+55*hv),139,92,246),primary?(6.5f+2.f*hv):(5.5f+1.5f*hv));
  FillPillGradient(g,dr,rad,255,Color(225,216,180,254),true);
  if(ambSweep>=0.f)DrawDiagonalSweep(g,dr,rad,ambSweep,20.f,Color(68,217,245,255),Color(25,140,220,255),0.34f);
  if(cm.sweep>=0.f)DrawDiagonalSweep(g,dr,rad,cm.sweep,18.f,Color(95,255,255,255),Color(35,182,155,255),0.38f);
  Text(g,drawnLabel,dr.X+10,dr.Y,dr.Width-20,dr.Height,textSz,Color(255,255,255,255),true,StringAlignmentCenter,true);
 }else if(enabled&&(selected||dropOpen)){
  DrawGlowHalo(g,dr,rad,Color(BYTE(75+35*hv+(dropOpen?25:0)),139,92,246),5.f+1.5f*hv);
  if(selected)FillPillGradient(g,dr,rad,230,Color(dropOpen?230:200,216,180,254),true);
  else{
   Round(g,dr,rad,Color(210,24,31,68),Color(220,139,92,246),1.2f);
   DrawRadialSheen(g,dr,rad,0.85f);
  }
  if(cm.sweep>=0.f)DrawDiagonalSweep(g,dr,rad,cm.sweep,18.f,Color(75,255,255,255),Color(26,120,231,248),0.36f);
  Text(g,drawnLabel,dr.X+8,dr.Y,dr.Width-16,dr.Height,textSz,Color(255,255,255,255),true,StringAlignmentCenter,true);
 }else if(!enabled&&(primary||glow)){
  DrawGlowHalo(g,dr,rad,Color(45,139,92,246),4.5f);
  Round(g,dr,rad,Color(150,24,18,52),Color(140,167,139,250));
  Text(g,drawnLabel,dr.X+8,dr.Y,dr.Width-16,dr.Height,textSz,Color(200,218,226,255),true,StringAlignmentCenter,true);
 }else{
  Color fill=!enabled?Color(125,11,15,36):MixColor(card,Color(195,38,48,104),hv);
  Color border=!enabled?Color(40,148,163,184):MixColor(Color(72,165,180,252),Color(175,167,139,250),hv);
  if(enabled&&hv>0.04f)DrawGlowHalo(g,dr,rad,Color(BYTE(75*hv),139,92,246),5.f);
  Round(g,dr,rad,fill,border);
  if(enabled&&cm.sweep>=0.f)DrawDiagonalSweep(g,dr,rad,cm.sweep,18.f,Color(58,255,255,255),Color(22,120,231,248),0.34f);
  Text(g,drawnLabel,dr.X+8,dr.Y,dr.Width-16,dr.Height,textSz,enabled?MixColor(ink,Color(255,255,255,255),hv*.4f):disabledInk,false,StringAlignmentCenter,true);
 }
 if(enabled)Register(id,r,label);
 if(enabled&&keyboardFocus&&focus==id)DrawFocusRing(g,dr,rad);
}
void Icon(Canvas&g,int type,float x,float y,float size,Color color);
void EffectTile(Canvas&g,int id,RectF r,int effectId,const std::wstring&name,const std::wstring&detail,bool selected,bool blocked,bool enabled,int arriveSlot=-1){
 const bool caching=g.IsGpu()&&(motion.buildingChromeCache||motion.buildingStageCache);
 const ControlMotion& cm=(enabled&&!caching)?MotionGetControl(id):ControlMotion{};
 const float hv=(enabled&&!caching)?cm.hover:0.f;
 float aMul=1.f,arriveDy=0.f;
 if(!caching&&arriveSlot>=0)MotionPanelArrive(arriveSlot,aMul,arriveDy);
 const float liftY=(enabled&&!caching&&!motion.gpuCompositing&&!MotionReduced())?(-2.2f*hv+cm.press*1.f):0.f;
 const RectF dr(r.X,r.Y+arriveDy+liftY,r.Width,r.Height);
 const float rad=11.f;
 if(caching&&activeOverlaySink&&id>0&&enabled)activeOverlaySink->push_back({id,r,rad,selected,false,false,true,true});
 if(selected){
  DrawGlowHalo(g,dr,rad,Color(BYTE((118+45*hv)*aMul),168,85,247),7.5f+1.5f*hv);
  if(g.IsGpu()&&g.gpuPtr->selTileBrush&&g.gpuPtr->solidBrush){
   const D2D1_ROUNDED_RECT srr{GpuPresenter::ToD2Rect(dr),rad,rad};
   g.gpuPtr->selTileBrush->SetStartPoint(D2D1::Point2F(dr.X,dr.Y));
   g.gpuPtr->selTileBrush->SetEndPoint(D2D1::Point2F(dr.GetRight(),dr.GetBottom()));
   g.gpuPtr->selTileBrush->SetOpacity(aMul);
   g.rt->FillRoundedRectangle(srr,g.gpuPtr->selTileBrush);
   g.gpuPtr->selTileBrush->SetOpacity(1.f);
   g.gpuPtr->solidBrush->SetColor(GpuPresenter::ToD2Color(Color(BYTE(230*aMul),216,180,254)));
   g.rt->DrawRoundedRectangle(srr,g.gpuPtr->solidBrush,1.4f);
  }else{
   FillRoundRectLinearGrad(g,dr,rad,Color(BYTE(225*aMul),139,92,246),Color(BYTE(210*aMul),79,70,229),false,Color(BYTE(230*aMul),216,180,254),1.4f);
  }
  const float shine=(g.IsGpu()&&!caching)?MotionConstellationShineFrac():-1.f;
  if(shine>=0.f)DrawDiagonalSweep(g,dr,rad,shine,24.f,Color(60,235,224,255),Color(22,140,217,255),0.28f);
  if(cm.sweep>=0.f)DrawDiagonalSweep(g,dr,rad,cm.sweep,18.f,Color(78,255,255,255),Color(30,120,231,248),0.32f);
  DrawLine(g,dr.X+rad,dr.Y+1.f,dr.GetRight()-rad,dr.Y+1.f,Color(BYTE(90*aMul),255,255,255),1.f);
  DrawSparkle(g,dr.GetRight()-14.f,dr.Y+13.f,5.2f,Color(BYTE(255*aMul),253,230,138));
 }else{
  Color fill=MixColor(card,Color(195,38,48,104),hv);
  Color border=MixColor(Color(56,165,180,252),Color(175,167,139,250),hv);
  if(enabled&&hv>0.04f)DrawGlowHalo(g,dr,rad,Color(BYTE(85*hv*aMul),139,92,246),5.5f);
  Round(g,dr,rad,ScaleAlpha(fill,aMul),ScaleAlpha(border,aMul));
  if(enabled&&hv>0.04f)DrawRadialSheen(g,dr,rad,hv*aMul);
  if(enabled&&cm.sweep>=0.f)DrawDiagonalSweep(g,dr,rad,cm.sweep,18.f,Color(BYTE(62*aMul),255,255,255),Color(BYTE(26*aMul),167,139,250),0.32f);
 }
 Icon(g,effectId,dr.X+10,dr.Y+9,26,ScaleAlpha(selected?Color(255,248,250,252):(blocked?accent:MixColor(cyan,Color(255,248,250,252),hv*.35f)),aMul));
 Text(g,name,dr.X+42,dr.Y+7,dr.Width-(selected?62.f:48.f),22,12.f,ScaleAlpha(enabled?Color(255,248,250,252):muted,aMul),selected,StringAlignmentNear,true);
 Text(g,blocked?L"Link devices first":detail,dr.X+10,dr.Y+dr.Height-22,dr.Width-18,16,9.8f,ScaleAlpha(blocked?accent:MixColor(muted,ink,hv*.25f),aMul),false,StringAlignmentNear,true);
 if(enabled)Register(id,r,name);
 if(enabled&&keyboardFocus&&focus==id)DrawFocusRing(g,dr,rad);
}
void Toggle(Canvas&g,int id,float x,float y,bool on,const wchar_t*label){
 const bool caching=g.IsGpu()&&(motion.buildingChromeCache||motion.buildingStageCache);
 const ControlMotion& cm=(!caching)?MotionGetControl(id):ControlMotion{};
 const float hv=(!caching)?cm.hover:0.f;
 const RectF pill(x+142.f,y+2.f,44.f,20.f);
 if(caching&&activeOverlaySink&&id>0)activeOverlaySink->push_back({id,pill,10.f,on,false,false,true,false});
 Text(g,label,x,y,138,24,12.f,muted,false,StringAlignmentNear,true);
 if(on||hv>0.05f)DrawGlowHalo(g,pill,10,Color(BYTE(on?85:(55*hv)),139,92,246),4.5f);
 Round(g,pill,10,on?accent:MixColor(Color(110,148,163,184),Color(145,74,88,136),hv),Color(on?200:BYTE(75+65*hv),167,139,250));
 FillEllipse(g,RectF(x+145+(on?22:0),y+4.5f,15,15),Color(255,248,250,252));
 Register(id,RectF(x,y,188,24),label);
 if(keyboardFocus&&focus==id)DrawFocusRing(g,pill,10);
}
void Icon(Canvas&g,int type,float x,float y,float size,Color color){
 float c=x+size/2,m=y+size/2;
 if(type==1){DrawEllipse(g,RectF(x+5,y+5,size-10,size-10),color,2.1f);FillEllipse(g,RectF(c-3.f,m-3.f,6.f,6.f),color);}
 else if(type==4){for(int i=0;i<3;i++)DrawArc(g,RectF(x+2+i*4,y+6+i*4,size-4-i*8,size-4-i*8),180,180,color,2.1f);}
 else if(type==7){PointF pts[]{{c+3,y+2},{x+5,m+3},{c,m+3},{c-3,y+size-2},{x+size-5,m-3},{c,m-3}};DrawPolygon(g,pts,6,color,2.1f);}
 else if(type==2||type==17){PointF pts[9];for(int i=0;i<9;i++)pts[i]=PointF(x+2+i*(size-4)/8,y+size/2+std::sin(i*1.4f)*7.5f*(type==2?1:.7f));DrawLines(g,pts,9,color,2.1f);}
 else if(type==10||type==11||type==14||type==15){for(int i=0;i<4;i++){float h=7+((i+type)%4)*4.5f;DrawLine(g,x+5+i*5.5f,y+size-4,x+5+i*5.5f,y+size-4-h,color,2.1f,true);}}
 else if(type==13){DrawLine(g,c,y+4,c,y+size-9,color,2.1f,true);DrawEllipse(g,RectF(c-4.5f,y+size-13,9,9),color,2.1f);DrawArc(g,RectF(c-4,y+2,8,9),180,180,color,2.1f);for(int i=0;i<3;i++)DrawLine(g,c+5.5f,y+7+i*5,c+9,y+7+i*5,color,2.1f,true);}
 else if(type==9){DrawRect(g,RectF(x+4,y+5,size-8,size-12),color,2.1f);DrawLine(g,c,y+size-7,c,y+size-3,color,2.1f,true);DrawLine(g,c-5,y+size-3,c+5,y+size-3,color,2.1f,true);}
 else if(type==3){for(int i=0;i<4;i++)DrawLine(g,x+4+i*6.5f,y+size-5,x+4+i*6.5f,y+size-10-i*4.5f,color,2.1f,true);}
 else {PointF pts[]{{c,y+3},{c+3.8f,m-3.8f},{x+size-3,m},{c+3.8f,m+3.8f},{c,y+size-3},{c-3.8f,m+3.8f},{x+3,m},{c-3.8f,m-3.8f}};DrawPolygon(g,pts,8,color,2.1f);if(type==8){DrawLine(g,x+1,y+2,x+5,y+2,color,2.1f,true);DrawLine(g,x+3.f,y,x+3.f,y+4,color,2.1f,true);}}
}
void HardwareIcon(Canvas&g,int kind,float x,float y,Color color){
 if(kind==2){DrawRect(g,RectF(x+4,y-2,28,26),color,1.9f);DrawRect(g,RectF(x+9,y+3,10,10),color,1.9f);DrawLine(g,x+23,y+2,x+23,y+14,color,1.9f);DrawLine(g,x+27,y+2,x+27,y+14,color,1.9f);DrawLine(g,x+9,y+18,x+25,y+18,color,1.9f);}
 else if(kind==1){DrawRect(g,RectF(x,y,38,16),color,1.9f);for(int i=0;i<4;i++)DrawRect(g,RectF(x+3+i*8,y+3,5,8),color,1.9f);for(int i=0;i<7;i++)DrawLine(g,x+4+i*5,y+17,x+4+i*5,y+20,color,1.9f);}
 else {DrawRect(g,RectF(x,y,40,20),color,1.9f);DrawEllipse(g,RectF(x+5,y+3,13,13),color,1.9f);DrawEllipse(g,RectF(x+22,y+3,13,13),color,1.9f);DrawLine(g,x-3,y-2,x-3,y+24,color,1.9f);DrawLine(g,x+7,y+21,x+28,y+21,color,1.9f);}
}
void Slider(Canvas&g,int id,float x,float y,float width,const wchar_t*label,int value,int maximum,const wchar_t*suffix=L"",int minimum=0,bool enabled=true,bool readOnly=false){
 const bool caching=g.IsGpu()&&(motion.buildingChromeCache||motion.buildingStageCache);
 const ControlMotion& cm=(enabled&&!caching)?MotionGetControl(id):ControlMotion{};
 const float hv=enabled?std::max(cm.hover,drag==id?1.f:0.f):0.f;
 Text(g,enabled?label:std::wstring(label)+(readOnly?L" · shared":L" · not used"),x,y,width-64,20,12.f,enabled?Color(255,232,238,255):disabledInk,false,StringAlignmentNear,true);
 Text(g,(enabled||readOnly)?std::to_wstring(value)+suffix:L"—",x+width-64,y,64,20,12.f,enabled?cyan:muted,true,StringAlignmentFar,true);
 float targetFrac=SliderFraction(value,minimum,maximum);
 float fraction=enabled?MotionSliderFraction(id,targetFrac):targetFrac;
 float ty=y+28.f;
 Round(g,RectF(x,ty,width,5.f),2.5f,Color(75,148,163,184));
 if(enabled&&fraction>0){
  float fw=std::max(6.f,width*fraction);
  if(g.IsGpu()&&g.gpuPtr->sliderBrush){
   g.gpuPtr->sliderBrush->SetStartPoint(D2D1::Point2F(x,ty));
   g.gpuPtr->sliderBrush->SetEndPoint(D2D1::Point2F(x+width,ty));
   g.rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x,ty,x+fw,ty+5.f),2.5f,2.5f),g.gpuPtr->sliderBrush);
  }else{
   GraphicsPath tp;AddRoundRect(tp,RectF(x,ty,fw,5.f),2.5f);
   LinearGradientBrush grad(PointF(x,ty),PointF(x+width,ty),Color(255,56,189,248),Color(255,232,121,249));
   Color stops[3]{Color(255,56,189,248),Color(255,139,92,246),Color(255,232,121,249)};
   REAL pos[3]{0.f,0.6f,1.f};grad.SetInterpolationColors(stops,pos,3);
   g.cpu->FillPath(&grad,&tp);
  }
 }
 float px=x+width*fraction;
 if(enabled){
  const float haloPad=10.f+3.f*hv;
  FillEllipse(g,RectF(px-haloPad,ty+2.5f-haloPad,haloPad*2.f,haloPad*2.f),Color(BYTE(85+50*hv),216,180,254));
  FillEllipse(g,RectF(px-7.f,ty-4.5f,14.f,14.f),Color(255,192,132,252));
  FillEllipse(g,RectF(px-5.f,ty-2.5f,10.f,10.f),Color(255,255,255,255));
 }else{
  FillEllipse(g,RectF(px-5.5f,ty-3.f,11.f,11.f),Color(255,72,83,104));
 }
 if(enabled)Register(id,RectF(x-9,ty-10,width+18,25),label);
 if(enabled&&keyboardFocus&&focus==id)DrawFocusRing(g,RectF(x-4,ty-6,width+8,17),6.f);
}
