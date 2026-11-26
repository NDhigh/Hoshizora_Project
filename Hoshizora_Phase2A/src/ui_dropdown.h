#pragma once
// Native GDI+ Cosmic Glass Dropdown Overlay replacing all white OS HMENU / TrackPopupMenu popups.
// Included inside ui.cpp anonymous namespace after layout, helpers, and ui_motion.h.

enum class DropdownKind {
 None, SpaceEffect, PcbZone, MoonPortMode, MoonEffect, MoonRegion, MoonBootEdit, StrimerMatrix, MockEffect, PilotTarget, PilotRegion
};

struct CosmicDropdownItem {
 int cmdId=0;
 std::wstring label;
 bool checked=false;
 bool disabled=false;
 bool separator=false;
 float relY=0.f,h=32.f;
};

struct CosmicDropdownState {
 bool open=false,closing=false;
 int triggerId=-1;
 DropdownKind kind=DropdownKind::None;
 RectF anchor{};
 RectF panelRect{};
 bool flippedUp=false;
 int highlightedIndex=-1;
 int pressedIndex=-1;
 float scrollOffset=0.f,maxScroll=0.f,contentH=0.f;
 std::vector<CosmicDropdownItem> items;
} activeDropdown;

inline bool DropdownRectsOverlap(RectF a,RectF b){
 return a.X<b.GetRight()&&a.GetRight()>b.X&&a.Y<b.GetBottom()&&a.GetBottom()>b.Y;
}

inline void DropdownSyncEditVisibility(){
 if(!window)return;
 const bool showEdits=(page==2&&!moonPage)||(page==6&&state.strimer.mode==static_cast<uint32_t>(rgb::StrimerMode::Studio));
 const bool dropdownBlocking=activeDropdown.open||activeDropdown.closing||motion.popupProgress>0.02f;
 const RectF maskPanel(activeDropdown.panelRect.X-10.f,activeDropdown.panelRect.Y-10.f,activeDropdown.panelRect.Width+20.f,activeDropdown.panelRect.Height+20.f);
 for(int i=0;i<4;i++){
  if(!edits[i])continue;
  bool visible=showEdits&&!motion.stageTrans.active;
  if(visible&&dropdownBlocking&&DropdownRectsOverlap(maskPanel,ColorEditRect(i)))visible=false;
  if(!visible&&GetFocus()==edits[i])SetFocus(window);
  ShowWindow(edits[i],visible?SW_SHOW:SW_HIDE);
 }
}

inline void CloseDropdown(bool snap=false){
 if(!activeDropdown.open&&!activeDropdown.closing)return;
 activeDropdown.open=false;
 activeDropdown.pressedIndex=-1;
 activeDropdown.closing=!snap&&!MotionReduced();
 if(snap||MotionReduced()){
  activeDropdown.closing=false;
  motion.popupProgress=0.f;
  dropdownHits.clear();
  RebuildHits();
 }
 motion.dropdownDirty=true;
 DropdownSyncEditVisibility();
 ScheduleUiRepaint(true,false);
}

inline void LayoutDropdown(){
 if(activeDropdown.items.empty()){activeDropdown.panelRect={};return;}
 const float viewW=CanvasW+extraX,viewH=CanvasH+extraY;
 float maxLabelW=activeDropdown.anchor.Width;
 for(const auto& item:activeDropdown.items){
  if(!item.separator){
   maxLabelW=std::max(maxLabelW,64.f+float(item.label.size())*7.4f);
  }
 }
 const float hiW=std::max(188.f,std::min(410.f,viewW-24.f));
 const float loW=std::min(hiW,std::max(188.f,activeDropdown.anchor.Width));
 const float panelW=std::clamp(maxLabelW,loW,hiW);
 float yCursor=6.f;
 for(auto& item:activeDropdown.items){
  item.relY=yCursor;
  item.h=item.separator?10.f:32.f;
  yCursor+=item.h;
 }
 activeDropdown.contentH=yCursor+6.f;
 const float capH=std::min(activeDropdown.contentH,320.f);
 const float availBelow=std::max(64.f,(viewH-54.f)-(activeDropdown.anchor.GetBottom()+6.f));
 const float availAbove=std::max(64.f,(activeDropdown.anchor.Y-6.f)-50.f);

 float panelH=capH,panelY=activeDropdown.anchor.GetBottom()+6.f;
 activeDropdown.flippedUp=false;
 if(activeDropdown.contentH<=availBelow){
  panelH=activeDropdown.contentH;
 }else if(availAbove>=availBelow){
  activeDropdown.flippedUp=true;
  panelH=std::min(capH,availAbove);
  panelY=activeDropdown.anchor.Y-6.f-panelH;
 }else{
  panelH=std::min(capH,availBelow);
 }
 const float panelX=std::clamp(activeDropdown.anchor.X,12.f,std::max(12.f,viewW-panelW-12.f));
 activeDropdown.panelRect=RectF(panelX,panelY,panelW,panelH);
 activeDropdown.maxScroll=std::max(0.f,activeDropdown.contentH-panelH);
 activeDropdown.scrollOffset=std::clamp(activeDropdown.scrollOffset,0.f,activeDropdown.maxScroll);
}

inline void DropdownEnsureVisible(int index){
 if(index<0||index>=(int)activeDropdown.items.size())return;
 const auto& item=activeDropdown.items[index];
 if(item.relY-6.f<activeDropdown.scrollOffset)
  activeDropdown.scrollOffset=std::max(0.f,item.relY-6.f);
 else if(item.relY+item.h+6.f>activeDropdown.scrollOffset+activeDropdown.panelRect.Height)
  activeDropdown.scrollOffset=std::min(activeDropdown.maxScroll,item.relY+item.h+6.f-activeDropdown.panelRect.Height);
}

inline void OpenCosmicDropdown(int triggerId,DropdownKind kind,RectF anchor,std::vector<CosmicDropdownItem> items){
 if(items.empty())return;
 activeDropdown.open=true;
 activeDropdown.closing=false;
 activeDropdown.triggerId=triggerId;
 activeDropdown.kind=kind;
 activeDropdown.anchor=anchor;
 activeDropdown.items=std::move(items);
 activeDropdown.pressedIndex=-1;
 activeDropdown.scrollOffset=0.f;
 activeDropdown.highlightedIndex=-1;
 for(int i=0;i<(int)activeDropdown.items.size();i++){
  if(!activeDropdown.items[i].separator&&!activeDropdown.items[i].disabled&&activeDropdown.items[i].checked){
   activeDropdown.highlightedIndex=i;break;
  }
 }
 if(activeDropdown.highlightedIndex<0){
  for(int i=0;i<(int)activeDropdown.items.size();i++){
   if(!activeDropdown.items[i].separator&&!activeDropdown.items[i].disabled){activeDropdown.highlightedIndex=i;break;}
  }
 }
 LayoutDropdown();
 if(activeDropdown.highlightedIndex>=0)DropdownEnsureVisible(activeDropdown.highlightedIndex);
 if(activeDropdown.highlightedIndex>=0){
  motion.popupHoverY=activeDropdown.items[activeDropdown.highlightedIndex].relY-activeDropdown.scrollOffset;
  motion.popupHoverInit=true;
 }else{
  motion.popupHoverInit=false;
 }
 if(MotionReduced())motion.popupProgress=1.f;
 else if(motion.popupProgress<0.05f)motion.popupProgress=0.05f;
 motion.dropdownDirty=true;
 DropdownSyncEditVisibility();
 ScheduleUiRepaint(true,false);
}

inline float DropdownHighlightTargetY(bool& hasTarget){
 if(activeDropdown.highlightedIndex>=0&&activeDropdown.highlightedIndex<(int)activeDropdown.items.size()){
  hasTarget=true;
  return activeDropdown.items[activeDropdown.highlightedIndex].relY-activeDropdown.scrollOffset;
 }
 hasTarget=false;
 return 0.f;
}

inline int DropdownRowAtPoint(float x,float y){
 if(!activeDropdown.open||!activeDropdown.panelRect.Contains(x,y))return -1;
 const float contentY=(y-activeDropdown.panelRect.Y)+activeDropdown.scrollOffset;
 for(int i=0;i<(int)activeDropdown.items.size();i++){
  const auto& it=activeDropdown.items[i];
  if(!it.separator&&!it.disabled&&contentY>=it.relY&&contentY<it.relY+it.h)return i;
 }
 return -1;
}

inline bool DropdownMoveHighlight(int step){
 if(!activeDropdown.open||activeDropdown.items.empty())return false;
 const int n=(int)activeDropdown.items.size();
 int cur=activeDropdown.highlightedIndex;
 for(int tries=0;tries<n;tries++){
  cur=(cur+step+n)%n;
  const auto& it=activeDropdown.items[cur];
  if(!it.separator&&!it.disabled){
   activeDropdown.highlightedIndex=cur;
   DropdownEnsureVisible(cur);
   motion.dropdownDirty=true;
   ScheduleUiRepaint(false,false);
   return true;
  }
 }
 return false;
}

inline void DrawCosmicDropdown(Canvas&g){
 const float p=MotionReduced()?(activeDropdown.open?1.f:0.f):std::clamp(motion.popupProgress,0.f,1.f);
 if(!activeDropdown.open&&p<=0.01f){
  const bool wasClosing=activeDropdown.closing;
  activeDropdown.closing=false;
  if(wasClosing){DropdownSyncEditVisibility();ScheduleUiRepaint(true,false);}
  return;
 }
 LayoutDropdown();
 const RectF pr=activeDropdown.panelRect;
 if(pr.Width<=0.f||pr.Height<=0.f)return;
 const float curH=std::max(28.f,pr.Height*(0.24f+0.76f*p));
 const RectF animR(pr.X,activeDropdown.flippedUp?(pr.GetBottom()-curH):pr.Y,pr.Width,curH);
 const BYTE alphaMul=BYTE(255.f*p);

 if(!hoshi::Focus(appearance)){
  DrawGlowHaloScaled(g,pr,animR,12.f,Color(BYTE(155*p),2,4,15),8.f);
 }

 const BYTE topA=hoshi::Focus(appearance)?alphaMul:BYTE(246*p);
 FillRoundRectLinearGrad(g,animR,12.f,Color(topA,14,20,51),Color(topA,9,13,36),true,Color(BYTE(155*p),167,139,250),1.f);
 DrawLine(g,animR.X+12.f,animR.Y+1.f,animR.GetRight()-12.f,animR.Y+1.f,Color(BYTE(48*p),255,255,255),1.f);

 if((activeDropdown.open||activeDropdown.closing)&&p>0.12f){
  g.PushClipRect(animR);

  // Sliding highlight pill
  if(activeDropdown.highlightedIndex>=0&&activeDropdown.highlightedIndex<(int)activeDropdown.items.size()){
   const float relY=MotionReduced()?(activeDropdown.items[activeDropdown.highlightedIndex].relY-activeDropdown.scrollOffset):motion.popupHoverY;
   RectF pill(pr.X+6.f,pr.Y+relY+2.f,pr.Width-12.f-(activeDropdown.maxScroll>0.5f?8.f:0.f),28.f);
   if(pill.GetBottom()>animR.Y&&pill.Y<animR.GetBottom()){
    Round(g,pill,8.f,Color(BYTE(115*p),139,92,246),Color(BYTE(120*p),167,139,250));
   }
  }

  for(int i=0;i<(int)activeDropdown.items.size();i++){
   const auto& item=activeDropdown.items[i];
   const float y=pr.Y+item.relY-activeDropdown.scrollOffset;
   if(y+item.h<animR.Y||y>animR.GetBottom())continue;
   if(item.separator){
    DrawLine(g,pr.X+12.f,y+5.f,pr.GetRight()-12.f,y+5.f,Color(BYTE(55*p),167,139,250),1.f);
    continue;
   }
   const float rightPad=activeDropdown.maxScroll>0.5f?36.f:28.f;
   if(item.checked){
    RectF bar(pr.X+8.f,y+8.f,3.f,16.f);
    FillRectVertGrad(g,bar,Color(alphaMul,56,189,248),Color(alphaMul,139,92,246));
    DrawSparkle(g,pr.GetRight()-(activeDropdown.maxScroll>0.5f?24.f:18.f),y+16.f,4.5f,Color(alphaMul,56,189,248));
   }
   const Color tc=item.disabled?Color(BYTE(255*p),124,137,184):Color(BYTE(255*p),248,250,252);
   Text(g,item.label,pr.X+16.f,y,pr.Width-16.f-rightPad,item.h,11.5f,tc,item.checked,StringAlignmentNear,true);
  }

  if(activeDropdown.maxScroll>0.5f){
   const float trackH=pr.Height-12.f,thumbH=std::max(24.f,trackH*(pr.Height/activeDropdown.contentH));
   const float thumbY=pr.Y+6.f+(trackH-thumbH)*(activeDropdown.scrollOffset/activeDropdown.maxScroll);
   Round(g,RectF(pr.GetRight()-7.f,thumbY,3.5f,thumbH),1.75f,Color(BYTE(140*p),167,139,250));
  }
  g.PopClipRect();
 }

 if(activeDropdown.open){
  Register(9999,pr,L"Cosmic dropdown menu");
  for(int i=0;i<(int)activeDropdown.items.size();i++){
   const auto& item=activeDropdown.items[i];
   if(item.separator||item.disabled)continue;
   const float y=pr.Y+item.relY-activeDropdown.scrollOffset;
   if(y+item.h<=pr.Y||y>=pr.GetBottom())continue;
   const float top=std::max(pr.Y,y),bot=std::min(pr.GetBottom(),y+item.h);
   Register(9000+i,RectF(pr.X,top,pr.Width,bot-top),item.label);
  }
 }
}

inline bool IsDropdownOpenFor(int id){
 return activeDropdown.open&&activeDropdown.triggerId==id;
}

