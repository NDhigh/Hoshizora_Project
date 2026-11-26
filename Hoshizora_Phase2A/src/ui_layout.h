// Strict 100vh zero-scrollbar responsive layout matching cosmic-glass-tokens.css & HoshizoraStrimerStudio.tsx.
RectF StageRect(){return RectF(218.f,54.f,CanvasW+extraX-232.f,CanvasH+extraY-112.f);}
RectF StageInner(){RectF s=StageRect();return RectF(s.X+18.f,s.Y+12.f,s.Width-36.f,s.Height-24.f);}
float StageGridBottom(){return 346.f+extraY*0.44f;}
float StageCtrlY(){return 354.f+extraY*0.44f;}
float StageCtrlH(){return StageRect().GetBottom()-14.f-StageCtrlY();}
float ColorColW(){return 306.f+extraX*0.30f;}
RectF ColorCardRect(){return RectF(StageInner().X,StageCtrlY(),ColorColW(),StageCtrlH());}
RectF SettingsCardRect(){RectF cc=ColorCardRect(),in=StageInner();return RectF(cc.GetRight()+12.f,cc.Y,in.GetRight()-(cc.GetRight()+12.f),cc.Height);}
float SettingsSliderX(){return SettingsCardRect().X+18.f;}
float SettingsSliderW(){return SettingsCardRect().Width-36.f;}
float SettingsSensW(){return SettingsSliderW()*0.58f;}
RectF ColorEditRect(int i){
 RectF cc=ColorCardRect();const float ix=cc.X+14.f,iw=cc.Width-28.f;
 if(i<3){float step=iw/3.f;return RectF(ix+i*step+18.f,cc.GetBottom()-82.f,step-24.f,26.f);}
 return RectF(ix+38.f,cc.GetBottom()-44.f,iw-84.f,26.f);
}
void Viewport(float width,float height){
 clientWidth=std::max(1,(int)width);clientHeight=std::max(1,(int)height);
 const float fitX=width/CanvasW,fitY=height/CanvasH;
 scale=std::max(0.5f,std::min(dpiScale,std::min(fitX,fitY)));
 extraX=std::max(0.f,width/scale-CanvasW);
 extraY=std::max(0.f,height/scale-CanvasH);
 scrollX=0;scrollY=0;offsetX=0.f;offsetY=0.f;
}
void Layout(){
 RECT r{};GetClientRect(window,&r);
 dpiScale=selfTest?dpiScale:std::max(1.f,GetDpiForWindow(window)/96.f);
 Viewport((float)r.right,(float)r.bottom);
 ShowScrollBar(window,SB_BOTH,FALSE);
 if(editFont)DeleteObject(editFont);
 editFont=CreateFontW(-(int)std::lround(13*scale),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");
 const bool showEdits=(page==2&&!moonPage)||(page==6&&state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::Studio));
 if(!showEdits||motion.stageTrans.active)DropdownSyncEditVisibility();
 for(int i=0;i<4;i++){
  if(!edits[i])continue;
  const RectF er=ColorEditRect(i);
  const BOOL repaintEdit=(showEdits&&!motion.stageTrans.active&&IsWindowVisible(edits[i]))?TRUE:FALSE;
  MoveWindow(edits[i],(int)std::lround(offsetX+er.X*scale),(int)std::lround(offsetY+er.Y*scale),(int)std::lround(er.Width*scale),(int)std::lround(er.Height*scale),repaintEdit);
  SendMessageW(edits[i],WM_SETFONT,(WPARAM)editFont,repaintEdit);
 }
 DropdownSyncEditVisibility();
}
