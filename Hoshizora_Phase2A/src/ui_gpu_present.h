#pragma once
// 100% Hardware Direct2D + DirectWrite GPU renderer (dynamically loads d2d1.dll & dwrite.dll).
// Zero extra DLLs, zero per-frame CPU bitmap rasterization or LockBits uploads in live UI.
// Headless --self-test and --screenshot continue using GDI+ cleanly via the Canvas wrapper.

struct CachedDwFormat {
 IDWriteTextFormat* fmt=nullptr;
 IDWriteInlineObject* trimSign=nullptr;
 void Release(){
  if(trimSign){trimSign->Release();trimSign=nullptr;}
  if(fmt){fmt->Release();fmt=nullptr;}
 }
};

struct CachedDwLayout {
 std::wstring text;
 int fmtKey=0,wPx=0,hPx=0;
 IDWriteTextLayout* layout=nullptr;
 void Release(){
  if(layout){layout->Release();layout=nullptr;}
 }
};

struct GpuPresenter {
 HMODULE d2dLib=nullptr,dwLib=nullptr,d3dLib=nullptr,dcLib=nullptr;
 ID2D1Factory* factory=nullptr;
 ID2D1Factory1* factory1=nullptr;
 IDWriteFactory* dwFactory=nullptr;
 ID3D11Device* d3dDevice=nullptr;
 ID3D11DeviceContext* d3dContext=nullptr;
 IDXGIDevice* dxgiDevice=nullptr;
 IDXGIFactory2* dxgiFactory=nullptr;
 IDXGISwapChain1* swapChain=nullptr;
 ID2D1Device* d2Device=nullptr;
 ID2D1DeviceContext* d2Ctx=nullptr;
 ID2D1Bitmap1* d2TargetBmp=nullptr;
 IDCompositionDevice* dcDevice=nullptr;
 IDCompositionTarget* dcTarget=nullptr;
 IDCompositionVisual* dcVisual=nullptr;
 ID2D1HwndRenderTarget* hwndRt=nullptr;
 ID2D1RenderTarget* rt=nullptr;
 ID2D1Bitmap* bgBmp=nullptr;
 ID2D1Effect* bgBlurEffect=nullptr;
 ID2D1Bitmap1* bgBlurQuarterBmp=nullptr;
 ID2D1Bitmap1* bgBlurSlots[2]{};
 ID2D1BitmapRenderTarget* chromeCacheRt=nullptr;
 ID2D1BitmapRenderTarget* stageCacheRt=nullptr;
 ID2D1Bitmap* chromeCacheBmp=nullptr;
 ID2D1Bitmap* stageCacheBmp=nullptr;
 ID2D1BitmapRenderTarget* stagePrevRt=nullptr;
 ID2D1BitmapRenderTarget* stageCurrRt=nullptr;
 ID2D1Bitmap* stagePrevBmp=nullptr;
 ID2D1Bitmap* stageCurrBmp=nullptr;
 ID2D1SolidColorBrush* solidBrush=nullptr;
 ID2D1StrokeStyle* roundStroke=nullptr;
 ID2D1PathGeometry* sparkleUnitGeo=nullptr;
 ID2D1PathGeometry* orbitArcGeo=nullptr;
 ID2D1GradientStopCollection* pillStops=nullptr;
 ID2D1LinearGradientBrush* pillBrush=nullptr;
 ID2D1GradientStopCollection* sheenStops=nullptr;
 ID2D1RadialGradientBrush* sheenBrush=nullptr;
 ID2D1GradientStopCollection* sweepStops=nullptr;
 ID2D1LinearGradientBrush* sweepBrush=nullptr;
 ID2D1GradientStopCollection* meteorStops=nullptr;
 ID2D1LinearGradientBrush* meteorBrush=nullptr;
 ID2D1GradientStopCollection* sliderStops=nullptr;
 ID2D1LinearGradientBrush* sliderBrush=nullptr;
 ID2D1GradientStopCollection* glassSheenStops=nullptr;
 ID2D1LinearGradientBrush* glassSheenBrush=nullptr;
 ID2D1GradientStopCollection* selTileStops=nullptr;
 ID2D1LinearGradientBrush* selTileBrush=nullptr;
 ID2D1GradientStopCollection* theme1Stops=nullptr;
 ID2D1LinearGradientBrush* theme1Brush=nullptr;
 ID2D1GradientStopCollection* theme2Stops=nullptr;
 ID2D1LinearGradientBrush* theme2Brush=nullptr;
 std::unordered_map<uint64_t,ID2D1Bitmap*> bloomGpuCache;
 std::unordered_map<int,CachedDwFormat> dwFormats;
 std::unordered_map<uint64_t,CachedDwLayout> dwLayouts;

 int cw=0,ch=0,cacheRtW=0,cacheRtH=0,stageRtW=0,stageRtH=0;
 int bgW=0,bgH=0,bgBlurW=0,bgBlurH=0;
 uint64_t bgTextureRev=0,bgBlurQuarterRev=0,bgBlurSlotRev[2]{};
 UINT64 presentCount=0;
 bool initialized=false,available=false,isHardware=false,usingDComp=false;

 static inline D2D1_COLOR_F ToD2Color(Gdiplus::Color c){
  return D2D1::ColorF(c.GetR()/255.f,c.GetG()/255.f,c.GetB()/255.f,c.GetA()/255.f);
 }
 static inline D2D1_RECT_F ToD2Rect(Gdiplus::RectF r){
  return D2D1::RectF(r.X,r.Y,r.GetRight(),r.GetBottom());
 }
 static inline D2D1::Matrix3x2F RotateOrigin(float deg){
  const float rad=deg*3.14159265f/180.f,cs=std::cos(rad),sn=std::sin(rad);
  return D2D1::Matrix3x2F(cs,sn,-sn,cs,0.f,0.f);
 }
 static inline D2D1::Matrix3x2F RotateAround(float deg,float cx,float cy){
  const float rad=deg*3.14159265f/180.f,cs=std::cos(rad),sn=std::sin(rad);
  return D2D1::Matrix3x2F(cs,sn,-sn,cs,cx-cx*cs+cy*sn,cy-cx*sn-cy*cs);
 }

 void ReleaseCacheTargets(){
  if(chromeCacheBmp){chromeCacheBmp->Release();chromeCacheBmp=nullptr;}
  if(stageCacheBmp){stageCacheBmp->Release();stageCacheBmp=nullptr;}
  if(chromeCacheRt){chromeCacheRt->Release();chromeCacheRt=nullptr;}
  if(stageCacheRt){stageCacheRt->Release();stageCacheRt=nullptr;}
  cacheRtW=cacheRtH=0;
 }
 void ReleaseStageTargets(){
  if(stagePrevBmp){stagePrevBmp->Release();stagePrevBmp=nullptr;}
  if(stageCurrBmp){stageCurrBmp->Release();stageCurrBmp=nullptr;}
  if(stagePrevRt){stagePrevRt->Release();stagePrevRt=nullptr;}
  if(stageCurrRt){stageCurrRt->Release();stageCurrRt=nullptr;}
  stageRtW=stageRtH=0;
 }
 void ReleaseBloomCache(){
  for(auto& kv:bloomGpuCache)if(kv.second)kv.second->Release();
  bloomGpuCache.clear();
 }
 void ReleaseLayoutCache(){
  for(auto& kv:dwLayouts)kv.second.Release();
  dwLayouts.clear();
 }
 void ReleaseTextures(){
  ReleaseBloomCache();
  ReleaseCacheTargets();
  ReleaseStageTargets();
  if(bgBlurEffect){bgBlurEffect->SetInput(0,nullptr);bgBlurEffect->Release();bgBlurEffect=nullptr;}
  if(bgBlurQuarterBmp){bgBlurQuarterBmp->Release();bgBlurQuarterBmp=nullptr;}
  for(int i=0;i<2;i++){if(bgBlurSlots[i]){bgBlurSlots[i]->Release();bgBlurSlots[i]=nullptr;}bgBlurSlotRev[i]=0;}
  if(bgBmp){bgBmp->Release();bgBmp=nullptr;}
  bgW=bgH=bgBlurW=bgBlurH=0;bgTextureRev=bgBlurQuarterRev=0;
  if(solidBrush){solidBrush->Release();solidBrush=nullptr;}
  if(pillBrush){pillBrush->Release();pillBrush=nullptr;}
  if(pillStops){pillStops->Release();pillStops=nullptr;}
  if(sheenBrush){sheenBrush->Release();sheenBrush=nullptr;}
  if(sheenStops){sheenStops->Release();sheenStops=nullptr;}
  if(sweepBrush){sweepBrush->Release();sweepBrush=nullptr;}
  if(sweepStops){sweepStops->Release();sweepStops=nullptr;}
  if(meteorBrush){meteorBrush->Release();meteorBrush=nullptr;}
  if(meteorStops){meteorStops->Release();meteorStops=nullptr;}
  if(sliderBrush){sliderBrush->Release();sliderBrush=nullptr;}
  if(sliderStops){sliderStops->Release();sliderStops=nullptr;}
  if(glassSheenBrush){glassSheenBrush->Release();glassSheenBrush=nullptr;}
  if(glassSheenStops){glassSheenStops->Release();glassSheenStops=nullptr;}
  if(selTileBrush){selTileBrush->Release();selTileBrush=nullptr;}
  if(selTileStops){selTileStops->Release();selTileStops=nullptr;}
  if(theme1Brush){theme1Brush->Release();theme1Brush=nullptr;}
  if(theme1Stops){theme1Stops->Release();theme1Stops=nullptr;}
  if(theme2Brush){theme2Brush->Release();theme2Brush=nullptr;}
  if(theme2Stops){theme2Stops->Release();theme2Stops=nullptr;}
 }
 void ReleaseRenderTargets(){
  ReleaseTextures();
  if(d2Ctx)d2Ctx->SetTarget(nullptr);
  if(d2TargetBmp){d2TargetBmp->Release();d2TargetBmp=nullptr;}
  if(dcVisual)dcVisual->SetContent(nullptr);
  if(dcTarget)dcTarget->SetRoot(nullptr);
  if(dcDevice&&(dcVisual||dcTarget))dcDevice->Commit();
  if(dcVisual){dcVisual->Release();dcVisual=nullptr;}
  if(dcTarget){dcTarget->Release();dcTarget=nullptr;}
  if(dcDevice){dcDevice->Release();dcDevice=nullptr;}
  if(swapChain){swapChain->Release();swapChain=nullptr;}
  if(d2Ctx){d2Ctx->Release();d2Ctx=nullptr;}
  if(d2Device){d2Device->Release();d2Device=nullptr;}
  if(dxgiFactory){dxgiFactory->Release();dxgiFactory=nullptr;}
  if(dxgiDevice){dxgiDevice->Release();dxgiDevice=nullptr;}
  if(d3dContext){d3dContext->Release();d3dContext=nullptr;}
  if(d3dDevice){d3dDevice->Release();d3dDevice=nullptr;}
  if(hwndRt){hwndRt->Release();hwndRt=nullptr;}
  rt=nullptr;usingDComp=false;presentCount=0;
 }
 void Shutdown(){
  if(!initialized&&!rt&&!d2dLib&&!dwLib&&!d3dLib&&!dcLib)return;
  ReleaseRenderTargets();
  ReleaseLayoutCache();
  for(auto& kv:dwFormats)kv.second.Release();
  dwFormats.clear();
  if(orbitArcGeo){orbitArcGeo->Release();orbitArcGeo=nullptr;}
  if(sparkleUnitGeo){sparkleUnitGeo->Release();sparkleUnitGeo=nullptr;}
  if(roundStroke){roundStroke->Release();roundStroke=nullptr;}
  if(dwFactory){dwFactory->Release();dwFactory=nullptr;}
  if(factory1){factory1->Release();factory1=nullptr;}
  if(factory){factory->Release();factory=nullptr;}
  if(dcLib){FreeLibrary(dcLib);dcLib=nullptr;}
  if(d3dLib){FreeLibrary(d3dLib);d3dLib=nullptr;}
  if(dwLib){FreeLibrary(dwLib);dwLib=nullptr;}
  if(d2dLib){FreeLibrary(d2dLib);d2dLib=nullptr;}
  cw=ch=0;initialized=false;available=false;isHardware=false;usingDComp=false;presentCount=0;
 }
 bool CreateCachedBrushes(){
  if(!rt)return false;
  if(FAILED(rt->CreateSolidColorBrush(D2D1::ColorF(1.f,1.f,1.f,1.f),&solidBrush))||!solidBrush)return false;
  D2D1_GRADIENT_STOP pgs[3]{
   {0.f,D2D1::ColorF(99.f/255.f,102.f/255.f,241.f/255.f,1.f)},
   {0.55f,D2D1::ColorF(147.f/255.f,51.f/255.f,234.f/255.f,1.f)},
   {1.f,D2D1::ColorF(192.f/255.f,132.f/255.f,252.f/255.f,1.f)}
  };
  if(SUCCEEDED(rt->CreateGradientStopCollection(pgs,3,&pillStops))&&pillStops)
   rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0,0),D2D1::Point2F(1,1)),pillStops,&pillBrush);
  D2D1_GRADIENT_STOP rgs[2]{
   {0.f,D2D1::ColorF(182.f/255.f,155.f/255.f,1.f,0.22f)},
   {1.f,D2D1::ColorF(56.f/255.f,189.f/255.f,248.f/255.f,0.f)}
  };
  if(SUCCEEDED(rt->CreateGradientStopCollection(rgs,2,&sheenStops))&&sheenStops)
   rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(D2D1::Point2F(0,0),D2D1::Point2F(0,0),1.f,1.f),sheenStops,&sheenBrush);
  D2D1_GRADIENT_STOP sgs[4]{
   {0.f,D2D1::ColorF(0.47f,0.91f,0.97f,0.f)},
   {0.28f,D2D1::ColorF(0.47f,0.91f,0.97f,0.16f)},
   {0.52f,D2D1::ColorF(1.f,1.f,1.f,0.40f)},
   {1.f,D2D1::ColorF(0.47f,0.91f,0.97f,0.f)}
  };
  if(SUCCEEDED(rt->CreateGradientStopCollection(sgs,4,&sweepStops))&&sweepStops)
   rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0,0),D2D1::Point2F(1,0)),sweepStops,&sweepBrush);
  D2D1_GRADIENT_STOP mgs[2]{
   {0.f,D2D1::ColorF(0.66f,0.55f,0.98f,0.f)},
   {1.f,D2D1::ColorF(0.88f,0.96f,1.f,0.85f)}
  };
  if(SUCCEEDED(rt->CreateGradientStopCollection(mgs,2,&meteorStops))&&meteorStops)
   rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0,0),D2D1::Point2F(1,0)),meteorStops,&meteorBrush);
  D2D1_GRADIENT_STOP slgs[3]{
   {0.f,D2D1::ColorF(56.f/255.f,189.f/255.f,248.f/255.f,1.f)},
   {0.6f,D2D1::ColorF(139.f/255.f,92.f/255.f,246.f/255.f,1.f)},
   {1.f,D2D1::ColorF(232.f/255.f,121.f/255.f,249.f/255.f,1.f)}
  };
  if(SUCCEEDED(rt->CreateGradientStopCollection(slgs,3,&sliderStops))&&sliderStops)
   rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0,0),D2D1::Point2F(1,0)),sliderStops,&sliderBrush);
  D2D1_GRADIENT_STOP glgs[2]{
   {0.f,D2D1::ColorF(167.f/255.f,139.f/255.f,250.f/255.f,26.f/255.f)},
   {1.f,D2D1::ColorF(56.f/255.f,189.f/255.f,248.f/255.f,0.f)}
  };
  if(SUCCEEDED(rt->CreateGradientStopCollection(glgs,2,&glassSheenStops))&&glassSheenStops)
   rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0,0),D2D1::Point2F(1,1)),glassSheenStops,&glassSheenBrush);
  D2D1_GRADIENT_STOP stgs[2]{
   {0.f,D2D1::ColorF(139.f/255.f,92.f/255.f,246.f/255.f,225.f/255.f)},
   {1.f,D2D1::ColorF(79.f/255.f,70.f/255.f,229.f/255.f,210.f/255.f)}
  };
  if(SUCCEEDED(rt->CreateGradientStopCollection(stgs,2,&selTileStops))&&selTileStops)
   rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0,0),D2D1::Point2F(1,1)),selTileStops,&selTileBrush);
  D2D1_GRADIENT_STOP t1gs[2]{
   {0.f,D2D1::ColorF(6.f/255.f,142.f/255.f,214.f/255.f,72.f/255.f)},
   {1.f,D2D1::ColorF(14.f/255.f,116.f/255.f,184.f/255.f,48.f/255.f)}
  };
  if(SUCCEEDED(rt->CreateGradientStopCollection(t1gs,2,&theme1Stops))&&theme1Stops)
   rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0,0),D2D1::Point2F(1,1)),theme1Stops,&theme1Brush);
  D2D1_GRADIENT_STOP t2gs[2]{
   {0.f,D2D1::ColorF(168.f/255.f,85.f/255.f,247.f/255.f,78.f/255.f)},
   {1.f,D2D1::ColorF(192.f/255.f,38.f/255.f,211.f/255.f,52.f/255.f)}
  };
  if(SUCCEEDED(rt->CreateGradientStopCollection(t2gs,2,&theme2Stops))&&theme2Stops)
   rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0,0),D2D1::Point2F(1,1)),theme2Stops,&theme2Brush);
  return true;
 }
 bool BindSwapChainTarget(){
  if(!swapChain||!d2Ctx)return false;
  d2Ctx->SetTarget(nullptr);
  if(d2TargetBmp){d2TargetBmp->Release();d2TargetBmp=nullptr;}
  IDXGISurface* surf=nullptr;
  if(FAILED(swapChain->GetBuffer(0,__uuidof(IDXGISurface),reinterpret_cast<void**>(&surf)))||!surf)return false;
  const D2D1_BITMAP_PROPERTIES1 bp=D2D1::BitmapProperties1(
   D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96.f,96.f);
  const HRESULT hr=d2Ctx->CreateBitmapFromDxgiSurface(surf,&bp,&d2TargetBmp);
  surf->Release();
  if(FAILED(hr)||!d2TargetBmp)return false;
  d2Ctx->SetTarget(d2TargetBmp);
  presentCount=0;
  return true;
 }
 bool TryInitDCompChain(HWND hwnd,int width,int height){
  if(!factory1||!d3dLib||!dcLib)return false;
  typedef HRESULT(WINAPI*PFN_D3D11CreateDevice)(IDXGIAdapter*,D3D_DRIVER_TYPE,HMODULE,UINT,const D3D_FEATURE_LEVEL*,UINT,UINT,ID3D11Device**,D3D_FEATURE_LEVEL*,ID3D11DeviceContext**);
  typedef HRESULT(WINAPI*PFN_DCompCreateDevice)(IDXGIDevice*,REFIID,void**);
  auto pD3D=reinterpret_cast<PFN_D3D11CreateDevice>(GetProcAddress(d3dLib,"D3D11CreateDevice"));
  auto pDComp=reinterpret_cast<PFN_DCompCreateDevice>(GetProcAddress(dcLib,"DCompositionCreateDevice"));
  if(!pD3D||!pDComp)return false;
  D3D_FEATURE_LEVEL fl=D3D_FEATURE_LEVEL_11_0;
  if(FAILED(pD3D(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&d3dDevice,&fl,&d3dContext))||!d3dDevice)
   return false;
  if(FAILED(d3dDevice->QueryInterface(__uuidof(IDXGIDevice),reinterpret_cast<void**>(&dxgiDevice)))||!dxgiDevice)return false;
  IDXGIAdapter* adapter=nullptr;
  if(FAILED(dxgiDevice->GetAdapter(&adapter))||!adapter)return false;
  const HRESULT facHr=adapter->GetParent(__uuidof(IDXGIFactory2),reinterpret_cast<void**>(&dxgiFactory));
  adapter->Release();
  if(FAILED(facHr)||!dxgiFactory)return false;

  DXGI_SWAP_CHAIN_DESC1 scd{};
  scd.Width=(UINT)width;scd.Height=(UINT)height;
  scd.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
  scd.SampleDesc.Count=1;
  scd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
  scd.BufferCount=2;
  scd.Scaling=DXGI_SCALING_STRETCH;
  scd.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
  scd.AlphaMode=DXGI_ALPHA_MODE_IGNORE;
  if(FAILED(dxgiFactory->CreateSwapChainForComposition(d3dDevice,&scd,nullptr,&swapChain))||!swapChain)return false;
  if(FAILED(factory1->CreateDevice(dxgiDevice,&d2Device))||!d2Device)return false;
  if(FAILED(d2Device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,&d2Ctx))||!d2Ctx)return false;
  if(!BindSwapChainTarget())return false;
  if(FAILED(pDComp(dxgiDevice,__uuidof(IDCompositionDevice),reinterpret_cast<void**>(&dcDevice)))||!dcDevice)return false;
  if(FAILED(dcDevice->CreateTargetForHwnd(hwnd,FALSE,&dcTarget))||!dcTarget)return false;
  if(FAILED(dcDevice->CreateVisual(&dcVisual))||!dcVisual)return false;
  if(FAILED(dcVisual->SetContent(swapChain)))return false;
  if(FAILED(dcTarget->SetRoot(dcVisual)))return false;
  if(FAILED(dcDevice->Commit()))return false;
  rt=d2Ctx;
  isHardware=true;
  usingDComp=true;
  return true;
 }
 bool EnsureInitialized(HWND hwnd,int width,int height){
  if(!hwnd||width<=0||height<=0)return false;
  if(!initialized){
   initialized=true;
   d2dLib=LoadLibraryW(L"d2d1.dll");
   dwLib=LoadLibraryW(L"dwrite.dll");
   d3dLib=LoadLibraryW(L"d3d11.dll");
   dcLib=LoadLibraryW(L"dcomp.dll");
   if(!d2dLib||!dwLib)return false;
   typedef HRESULT(WINAPI*PFN_CreateD2D)(D2D1_FACTORY_TYPE,REFIID,const D2D1_FACTORY_OPTIONS*,void**);
   typedef HRESULT(WINAPI*PFN_CreateDW)(DWRITE_FACTORY_TYPE,REFIID,IUnknown**);
   auto pD2D=reinterpret_cast<PFN_CreateD2D>(GetProcAddress(d2dLib,"D2D1CreateFactory"));
   auto pDW=reinterpret_cast<PFN_CreateDW>(GetProcAddress(dwLib,"DWriteCreateFactory"));
   if(!pD2D||!pDW)return false;
   if(SUCCEEDED(pD2D(D2D1_FACTORY_TYPE_SINGLE_THREADED,__uuidof(ID2D1Factory1),nullptr,reinterpret_cast<void**>(&factory1)))&&factory1){
    factory1->QueryInterface(__uuidof(ID2D1Factory),reinterpret_cast<void**>(&factory));
   }
   if(!factory){
    if(FAILED(pD2D(D2D1_FACTORY_TYPE_SINGLE_THREADED,__uuidof(ID2D1Factory),nullptr,reinterpret_cast<void**>(&factory)))||!factory)return false;
   }
   if(FAILED(pDW(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(&dwFactory)))||!dwFactory)return false;
   if(!sparkleUnitGeo&&SUCCEEDED(factory->CreatePathGeometry(&sparkleUnitGeo))&&sparkleUnitGeo){
    ID2D1GeometrySink* sink=nullptr;
    if(SUCCEEDED(sparkleUnitGeo->Open(&sink))){
     constexpr float inner=0.26f;
     const D2D1_POINT_2F pts[8]{{0.f,-1.f},{inner,-inner},{1.f,0.f},{inner,inner},{0.f,1.f},{-inner,inner},{-1.f,0.f},{-inner,-inner}};
     sink->BeginFigure(pts[0],D2D1_FIGURE_BEGIN_FILLED);
     sink->AddLines(&pts[1],7);
     sink->EndFigure(D2D1_FIGURE_END_CLOSED);
     sink->Close();sink->Release();
    }
   }
   if(!orbitArcGeo&&SUCCEEDED(factory->CreatePathGeometry(&orbitArcGeo))&&orbitArcGeo){
    ID2D1GeometrySink* sink=nullptr;
    if(SUCCEEDED(orbitArcGeo->Open(&sink))){
     constexpr float rx=16.f,ry=6.f,a0=10.f*3.14159265f/180.f,a1=310.f*3.14159265f/180.f;
     sink->BeginFigure(D2D1::Point2F(rx*std::cos(a0),ry*std::sin(a0)),D2D1_FIGURE_BEGIN_HOLLOW);
     D2D1_ARC_SEGMENT seg{D2D1::Point2F(rx*std::cos(a1),ry*std::sin(a1)),D2D1::SizeF(rx,ry),0.f,D2D1_SWEEP_DIRECTION_CLOCKWISE,D2D1_ARC_SIZE_LARGE};
     sink->AddArc(&seg);
     sink->EndFigure(D2D1_FIGURE_END_OPEN);
     sink->Close();sink->Release();
    }
   }
   D2D1_STROKE_STYLE_PROPERTIES ssp=D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND);
   factory->CreateStrokeStyle(&ssp,nullptr,0,&roundStroke);
   available=true;
  }
  if(!available)return false;
  if(!rt){
   // Tier 1: Direct3D11 + DXGI FLIP_SEQUENTIAL + DirectComposition zero-copy GPU composition.
   if(!TryInitDCompChain(hwnd,width,height)){
    ReleaseRenderTargets();
    // Tier 2 fallback: Hardware or Default HwndRenderTarget.
    const D2D1_PIXEL_FORMAT pxFmt=D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE);
    const D2D1_HWND_RENDER_TARGET_PROPERTIES hwndProps=D2D1::HwndRenderTargetProperties(hwnd,D2D1::SizeU((UINT32)width,(UINT32)height),D2D1_PRESENT_OPTIONS_NONE);
    const D2D1_RENDER_TARGET_PROPERTIES hwProps=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_HARDWARE,pxFmt,96.f,96.f);
    if(SUCCEEDED(factory->CreateHwndRenderTarget(&hwProps,&hwndProps,&hwndRt))&&hwndRt){
     isHardware=true;
    }else{
     const D2D1_RENDER_TARGET_PROPERTIES defProps=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,pxFmt,96.f,96.f);
     if(FAILED(factory->CreateHwndRenderTarget(&defProps,&hwndProps,&hwndRt))||!hwndRt)return false;
     isHardware=false;
    }
    rt=hwndRt;
   }
   CreateCachedBrushes();
   rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
   cw=width;ch=height;
  }else if(cw!=width||ch!=height){
   ReleaseCacheTargets();
   ReleaseStageTargets();
   if(usingDComp&&swapChain&&d2Ctx){
    d2Ctx->SetTarget(nullptr);
    if(d2TargetBmp){d2TargetBmp->Release();d2TargetBmp=nullptr;}
    const HRESULT rhr=swapChain->ResizeBuffers(0,(UINT)width,(UINT)height,DXGI_FORMAT_B8G8R8A8_UNORM,0);
    if(FAILED(rhr)||!BindSwapChainTarget()||FAILED(dcDevice->Commit())){
     ReleaseRenderTargets();
     return EnsureInitialized(hwnd,width,height);
    }
   }else if(hwndRt){
    const D2D1_SIZE_U sz{(UINT32)width,(UINT32)height};
    if(hwndRt->Resize(sz)==D2DERR_RECREATE_TARGET){
     ReleaseRenderTargets();
     return EnsureInitialized(hwnd,width,height);
    }
   }
   cw=width;ch=height;
  }
  return rt!=nullptr;
 }
 HRESULT EndAndPresent(const RECT* dirtyRect=nullptr){
  if(!rt)return E_FAIL;
  HRESULT hr=rt->EndDraw();
  if(SUCCEEDED(hr)&&usingDComp&&swapChain){
   if(dirtyRect&&presentCount>=2&&dirtyRect->left<dirtyRect->right&&dirtyRect->top<dirtyRect->bottom){
    RECT r{
     std::clamp(dirtyRect->left,0L,(LONG)cw),
     std::clamp(dirtyRect->top,0L,(LONG)ch),
     std::clamp(dirtyRect->right,0L,(LONG)cw),
     std::clamp(dirtyRect->bottom,0L,(LONG)ch)
    };
    if(r.left<r.right&&r.top<r.bottom){
     DXGI_PRESENT_PARAMETERS pp{};
     pp.DirtyRectsCount=1;
     pp.pDirtyRects=&r;
     hr=swapChain->Present1(0,0,&pp);
     if(hr==DXGI_ERROR_INVALID_CALL){
      presentCount=0;
      hr=swapChain->Present(0,0);
     }
    }else{
     hr=swapChain->Present(0,0);
    }
   }else{
    DXGI_PRESENT_PARAMETERS pp{};
    hr=swapChain->Present1(0,0,&pp);
    if(hr==DXGI_ERROR_INVALID_CALL)hr=swapChain->Present(0,0);
   }
   if(SUCCEEDED(hr))++presentCount;
   if(hr==DXGI_ERROR_DEVICE_REMOVED||hr==DXGI_ERROR_DEVICE_RESET)hr=D2DERR_RECREATE_TARGET;
  }
  return hr;
 }
 void DrawOrbitArcOn(ID2D1RenderTarget* t,D2D1::Matrix3x2F baseT,float cx,float cy,float deg,D2D1_COLOR_F col){
  if(!t||!solidBrush||!orbitArcGeo)return;
  solidBrush->SetColor(col);
  t->SetTransform(D2D1::Matrix3x2F::Translation(cx,cy)*baseT);
  // Rotate around local origin (0,0) before translating to (cx,cy):
  t->SetTransform(RotateOrigin(deg)*D2D1::Matrix3x2F::Translation(cx,cy)*baseT);
  t->DrawGeometry(orbitArcGeo,solidBrush,1.2f,roundStroke);
  t->SetTransform(baseT);
 }
 bool EnsureCacheTargets(int width,int height){
  if(!rt||width<=0||height<=0)return false;
  if(!chromeCacheRt||!stageCacheRt||cacheRtW!=width||cacheRtH!=height){
   ReleaseCacheTargets();
   const D2D1_SIZE_F fsz=D2D1::SizeF((float)width,(float)height);
   const D2D1_SIZE_U usz=D2D1::SizeU((UINT32)width,(UINT32)height);
   if(FAILED(rt->CreateCompatibleRenderTarget(fsz,usz,&chromeCacheRt))||!chromeCacheRt){ReleaseCacheTargets();return false;}
   if(FAILED(rt->CreateCompatibleRenderTarget(fsz,usz,&stageCacheRt))||!stageCacheRt){ReleaseCacheTargets();return false;}
   chromeCacheRt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
   stageCacheRt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
   chromeCacheRt->GetBitmap(&chromeCacheBmp);
   stageCacheRt->GetBitmap(&stageCacheBmp);
   cacheRtW=width;cacheRtH=height;
  }
  return chromeCacheRt&&stageCacheRt&&chromeCacheBmp&&stageCacheBmp;
 }
 bool EnsureStageTargets(int width,int height){
  if(!rt||width<=0||height<=0)return false;
  if(!stagePrevRt||!stageCurrRt||stageRtW!=width||stageRtH!=height){
   ReleaseStageTargets();
   const D2D1_SIZE_F fsz=D2D1::SizeF((float)width,(float)height);
   const D2D1_SIZE_U usz=D2D1::SizeU((UINT32)width,(UINT32)height);
   if(FAILED(rt->CreateCompatibleRenderTarget(fsz,usz,&stagePrevRt))||!stagePrevRt){ReleaseStageTargets();return false;}
   if(FAILED(rt->CreateCompatibleRenderTarget(fsz,usz,&stageCurrRt))||!stageCurrRt){ReleaseStageTargets();return false;}
   stagePrevRt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
   stageCurrRt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
   stagePrevRt->GetBitmap(&stagePrevBmp);
   stageCurrRt->GetBitmap(&stageCurrBmp);
   stageRtW=width;stageRtH=height;
  }
  return stagePrevRt&&stageCurrRt&&stagePrevBmp&&stageCurrBmp;
 }
 IDWriteTextFormat* GetTextFormat(int pixels,bool bold,Gdiplus::StringAlignment align,bool singleLine,IDWriteInlineObject** outTrim=nullptr){
  if(!dwFactory)return nullptr;
  const int key=(pixels<<4)|(bold?8:0)|(singleLine?4:0)|(int)align;
  auto& entry=dwFormats[key];
  if(!entry.fmt){
   if(dwFormats.size()>128){
    for(auto& kv:dwFormats)kv.second.Release();
    dwFormats.clear();
    auto& fresh=dwFormats[key];
    return GetTextFormatInternal(fresh,pixels,bold,align,singleLine,outTrim);
   }
   return GetTextFormatInternal(entry,pixels,bold,align,singleLine,outTrim);
  }
  if(outTrim)*outTrim=entry.trimSign;
  return entry.fmt;
 }
 IDWriteTextFormat* GetTextFormatInternal(CachedDwFormat& entry,int pixels,bool bold,Gdiplus::StringAlignment align,bool singleLine,IDWriteInlineObject** outTrim){
  if(FAILED(dwFactory->CreateTextFormat(L"Segoe UI",nullptr,bold?DWRITE_FONT_WEIGHT_BOLD:DWRITE_FONT_WEIGHT_SEMI_BOLD,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,(FLOAT)std::max(8,pixels),L"en-us",&entry.fmt))||!entry.fmt)return nullptr;
  entry.fmt->SetTextAlignment(align==Gdiplus::StringAlignmentCenter?DWRITE_TEXT_ALIGNMENT_CENTER:(align==Gdiplus::StringAlignmentFar?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_LEADING));
  entry.fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  entry.fmt->SetWordWrapping(singleLine?DWRITE_WORD_WRAPPING_NO_WRAP:DWRITE_WORD_WRAPPING_WRAP);
  if(SUCCEEDED(dwFactory->CreateEllipsisTrimmingSign(entry.fmt,&entry.trimSign))&&entry.trimSign){
   DWRITE_TRIMMING tr{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
   entry.fmt->SetTrimming(&tr,entry.trimSign);
  }
  if(outTrim)*outTrim=entry.trimSign;
  return entry.fmt;
 }
 IDWriteTextLayout* GetTextLayout(const std::wstring& s,int pixels,bool bold,Gdiplus::StringAlignment align,bool singleLine,int wPx,int hPx){
  if(!dwFactory||s.empty())return nullptr;
  const int fmtKey=(pixels<<4)|(bold?8:0)|(singleLine?4:0)|(int)align;
  uint64_t h=14695981039346656037ULL;
  auto mix=[&](uint64_t v){h^=v;h*=1099511628211ULL;};
  mix((uint64_t)(unsigned int)fmtKey);mix((uint64_t)(unsigned int)wPx);mix((uint64_t)(unsigned int)hPx);
  for(wchar_t c:s)mix((uint64_t)(unsigned int)c);
  auto it=dwLayouts.find(h);
  if(it!=dwLayouts.end()&&it->second.fmtKey==fmtKey&&it->second.wPx==wPx&&it->second.hPx==hPx&&it->second.text==s&&it->second.layout)
   return it->second.layout;
  if(dwLayouts.size()>300)ReleaseLayoutCache();
  IDWriteTextFormat* fmt=GetTextFormat(pixels,bold,align,singleLine);
  if(!fmt)return nullptr;
  auto& entry=dwLayouts[h];
  entry.Release();
  if(FAILED(dwFactory->CreateTextLayout(s.c_str(),(UINT32)s.size(),fmt,(FLOAT)wPx,(FLOAT)hPx,&entry.layout))||!entry.layout)return nullptr;
  entry.text=s;entry.fmtKey=fmtKey;entry.wPx=wPx;entry.hPx=hPx;
  return entry.layout;
 }
 static bool UploadBitmap(ID2D1RenderTarget* target,Gdiplus::Bitmap& src,ID2D1Bitmap*& dst,int& cachedW,int& cachedH){
  if(!target)return false;
  const int w=(int)src.GetWidth(),h=(int)src.GetHeight();
  if(w<=0||h<=0)return false;
  if(!dst||cachedW!=w||cachedH!=h){
   if(dst){dst->Release();dst=nullptr;}
   cachedW=cachedH=0;
   const D2D1_BITMAP_PROPERTIES props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96.f,96.f);
   if(FAILED(target->CreateBitmap(D2D1::SizeU((UINT32)w,(UINT32)h),nullptr,0,&props,&dst))||!dst)return false;
   cachedW=w;cachedH=h;
  }
  Gdiplus::Rect lr(0,0,w,h);Gdiplus::BitmapData data{};
  if(src.LockBits(&lr,Gdiplus::ImageLockModeRead,PixelFormat32bppPARGB,&data)!=Gdiplus::Ok)return false;
  const HRESULT hr=dst->CopyFromMemory(nullptr,data.Scan0,(UINT32)data.Stride);
  src.UnlockBits(&data);
  return SUCCEEDED(hr);
 }
 static bool UploadBitmap(ID2D1RenderTarget* target,Gdiplus::Bitmap& src,ID2D1Bitmap*& dst){
  if(dst){dst->Release();dst=nullptr;}
  int w=0,h=0;
  return UploadBitmap(target,src,dst,w,h);
 }
 bool UploadBgBitmap(Gdiplus::Bitmap& src){
  if(!UploadBitmap(rt,src,bgBmp,bgW,bgH))return false;
  ++bgTextureRev;
  return true;
 }
 bool CanBlurOnGpu()const{return usingDComp&&d2Ctx!=nullptr;}
 bool IsGpuBlurReady(int blurLevel)const{
  if(blurLevel<=0)return true;
  const int slot=(blurLevel==1)?0:1;
  return bgBlurSlots[slot]&&bgBlurSlotRev[slot]==bgTextureRev;
 }
 bool EnsureGpuBlur(int blurLevel){
  if(blurLevel<=0||!bgBmp||bgW<=0||bgH<=0||!CanBlurOnGpu())return true;
  const int slot=(blurLevel==1)?0:1;
  if(bgBlurSlots[slot]&&bgBlurSlotRev[slot]==bgTextureRev)return true;
  if(!bgBlurEffect){
   static constexpr GUID kClsidD2D1GaussianBlur={0x1feb6d69,0x2fe6,0x4ac9,{0x8c,0x58,0x1d,0x7f,0x93,0xe7,0xa6,0xa5}};
   if(FAILED(d2Ctx->CreateEffect(kClsidD2D1GaussianBlur,&bgBlurEffect))||!bgBlurEffect)return false;
  }
  const int dw=std::max(1,bgW/6),dh=std::max(1,bgH/6);
  const D2D1_BITMAP_PROPERTIES1 bp=D2D1::BitmapProperties1(
   D2D1_BITMAP_OPTIONS_TARGET,
   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96.f,96.f);
  if(!bgBlurQuarterBmp||bgBlurW!=dw||bgBlurH!=dh){
   if(bgBlurQuarterBmp){bgBlurQuarterBmp->Release();bgBlurQuarterBmp=nullptr;}
   for(int i=0;i<2;i++){if(bgBlurSlots[i]){bgBlurSlots[i]->Release();bgBlurSlots[i]=nullptr;}bgBlurSlotRev[i]=0;}
   if(FAILED(d2Ctx->CreateBitmap(D2D1::SizeU((UINT32)dw,(UINT32)dh),nullptr,0,&bp,&bgBlurQuarterBmp))||!bgBlurQuarterBmp){
    bgBlurW=bgBlurH=0;return false;
   }
   bgBlurW=dw;bgBlurH=dh;bgBlurQuarterRev=0;
  }
  if(!bgBlurSlots[slot]){
   if(FAILED(d2Ctx->CreateBitmap(D2D1::SizeU((UINT32)dw,(UINT32)dh),nullptr,0,&bp,&bgBlurSlots[slot]))||!bgBlurSlots[slot])return false;
  }
  if(bgBlurQuarterRev!=bgTextureRev){
   d2Ctx->SetTarget(bgBlurQuarterBmp);
   d2Ctx->BeginDraw();
   d2Ctx->SetTransform(D2D1::Matrix3x2F::Identity());
   d2Ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
   d2Ctx->DrawBitmap(bgBmp,D2D1::RectF(0.f,0.f,(float)dw,(float)dh),1.f,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
   d2Ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
   const HRESULT qhr=d2Ctx->EndDraw();
   if(FAILED(qhr)){d2Ctx->SetTarget(d2TargetBmp);return false;}
   bgBlurQuarterRev=bgTextureRev;
  }
  bgBlurEffect->SetInput(0,bgBlurQuarterBmp);
  const float sigma=(blurLevel==1)?1.1f:2.6f;
  const UINT32 optSpeed=0;
  const UINT32 borderHard=1;
  bgBlurEffect->SetValue(0,reinterpret_cast<const BYTE*>(&sigma),sizeof(sigma));
  bgBlurEffect->SetValue(1,reinterpret_cast<const BYTE*>(&optSpeed),sizeof(optSpeed));
  bgBlurEffect->SetValue(2,reinterpret_cast<const BYTE*>(&borderHard),sizeof(borderHard));
  ID2D1Image* effOut=nullptr;
  bgBlurEffect->GetOutput(&effOut);
  if(!effOut){d2Ctx->SetTarget(d2TargetBmp);return false;}
  d2Ctx->SetTarget(bgBlurSlots[slot]);
  d2Ctx->BeginDraw();
  d2Ctx->SetTransform(D2D1::Matrix3x2F::Identity());
  const D2D1_RECT_F srcR=D2D1::RectF(0.f,0.f,(float)dw,(float)dh);
  d2Ctx->DrawImage(effOut,nullptr,&srcR,D2D1_INTERPOLATION_MODE_LINEAR,D2D1_COMPOSITE_MODE_SOURCE_COPY);
  const HRESULT bhr=d2Ctx->EndDraw();
  effOut->Release();
  d2Ctx->SetTarget(d2TargetBmp);
  if(FAILED(bhr))return false;
  bgBlurSlotRev[slot]=bgTextureRev;
  return true;
 }
 ID2D1Bitmap* ActiveBgBitmap(int blurLevel)const{
  if(blurLevel>0){
   const int slot=(blurLevel==1)?0:1;
   if(bgBlurSlots[slot]&&bgBlurSlotRev[slot]==bgTextureRev)return bgBlurSlots[slot];
  }
  return bgBmp;
 }
 void DrawSparkleOn(ID2D1RenderTarget* t,D2D1::Matrix3x2F baseT,float cx,float cy,float r,D2D1_COLOR_F col){
  if(!t||!solidBrush||!sparkleUnitGeo)return;
  solidBrush->SetColor(col);
  t->SetTransform(D2D1::Matrix3x2F::Scale(r,r)*D2D1::Matrix3x2F::Translation(cx,cy)*baseT);
  t->FillGeometry(sparkleUnitGeo,solidBrush);
  t->SetTransform(baseT);
 }
 void DrawGpuLiveCosmos(float width,float height){
  if(!rt||!solidBrush||!MotionAmbientActive())return;
  const float t=motion.ambientTime;
  const float breath=0.5f+0.5f*std::sin(t*0.45f);
  solidBrush->SetColor(D2D1::ColorF(0.55f,0.36f,0.96f,0.03f+0.035f*breath));
  rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(width*.52f,height*.18f),width*.26f,height*.22f),solidBrush);

  static const float fx[]{0.06f,0.12f,0.18f,0.28f,0.44f,0.74f,0.85f,0.92f,0.09f,0.95f};
  static const float fy[]{0.14f,0.52f,0.34f,0.11f,0.08f,0.12f,0.22f,0.48f,0.76f,0.68f};
  const D2D1::Matrix3x2F id=D2D1::Matrix3x2F::Identity();
  for(int i=0;i<10;i++){
   const float tw=0.25f+0.75f*(0.5f+0.5f*std::sin(t*1.65f+i*1.37f));
   const D2D1_COLOR_F sc=(i%2==0)?D2D1::ColorF(0.86f,0.72f,1.f,0.72f*tw):D2D1::ColorF(0.45f,0.88f,0.99f,0.72f*tw);
   DrawSparkleOn(rt,id,fx[i]*width,fy[i]*height,3.2f+(i%3)*1.1f+tw*1.4f,sc);
  }
  for(int m=0;m<2;m++){
   const float period=m==0?5.2f:7.6f;
   const float phase=std::fmod(t+(m==0?0.4f:3.1f),period);
   if(phase<1.15f){
    const float u=phase/1.15f;
    const float fade=std::sin(u*3.14159265f);
    const float sx0=(m==0?0.16f:0.56f)*width+u*width*(m==0?0.26f:0.24f);
    const float sy0=(m==0?0.06f:0.10f)*height+u*height*(m==0?0.18f:0.16f);
    const float tx=sx0-width*0.09f,ty=sy0-height*0.065f;
    if(meteorBrush){
     meteorBrush->SetStartPoint(D2D1::Point2F(tx,ty));
     meteorBrush->SetEndPoint(D2D1::Point2F(sx0,sy0));
     meteorBrush->SetOpacity(fade);
     rt->DrawLine(D2D1::Point2F(tx,ty),D2D1::Point2F(sx0,sy0),meteorBrush,2.2f);
    }
    DrawSparkleOn(rt,id,sx0,sy0,4.2f*fade,D2D1::ColorF(0.95f,0.98f,1.f,0.9f*fade));
   }
  }
 }
};
GpuPresenter gpu;

// Unified Graphics/GPU Render Target wrapper: GDI+ when self-test/screenshot; 100% GPU D2D when live.
struct Canvas {
 Gdiplus::Graphics* cpu=nullptr;
 GpuPresenter* gpuPtr=nullptr;
 ID2D1RenderTarget* rt=nullptr;
 float rootOx=0.f,rootOy=0.f,rootSc=1.f;
 std::vector<std::pair<Gdiplus::GraphicsState,D2D1::Matrix3x2F>> txStack;

 bool IsGpu()const{return rt!=nullptr&&gpuPtr!=nullptr;}
 void SetRoot(float ox,float oy,float sc){
  rootOx=ox;rootOy=oy;rootSc=sc;
  if(IsGpu()){
   rt->SetTransform(D2D1::Matrix3x2F::Scale(sc,sc)*D2D1::Matrix3x2F::Translation(ox,oy));
  }
 }
 D2D1::Matrix3x2F CurrentD2Transform()const{
  D2D1::Matrix3x2F m=D2D1::Matrix3x2F::Identity();
  if(rt)rt->GetTransform(&m);
  return m;
 }
 void SaveTx(){
  if(IsGpu()){txStack.push_back({{},CurrentD2Transform()});}
  else if(cpu){txStack.push_back({cpu->Save(),D2D1::Matrix3x2F::Identity()});}
 }
 void RestoreTx(){
  if(txStack.empty())return;
  auto top=txStack.back();txStack.pop_back();
  if(IsGpu()){rt->SetTransform(top.second);}
  else if(cpu){cpu->Restore(top.first);}
 }
 void Translate(float dx,float dy){
  if(IsGpu()){rt->SetTransform(D2D1::Matrix3x2F::Translation(dx,dy)*CurrentD2Transform());}
  else if(cpu){cpu->TranslateTransform(dx,dy);}
 }
 void Rotate(float deg){
  if(IsGpu()){rt->SetTransform(GpuPresenter::RotateOrigin(deg)*CurrentD2Transform());}
  else if(cpu){cpu->RotateTransform(deg);}
 }
 void PushClipRect(Gdiplus::RectF r){
  if(IsGpu()){rt->PushAxisAlignedClip(GpuPresenter::ToD2Rect(r),D2D1_ANTIALIAS_MODE_ALIASED);}
  else if(cpu){txStack.push_back({cpu->Save(),D2D1::Matrix3x2F::Identity()});cpu->SetClip(r,Gdiplus::CombineModeReplace);}
 }
 void PopClipRect(){
  if(IsGpu()){rt->PopAxisAlignedClip();}
  else RestoreTx();
 }
};
