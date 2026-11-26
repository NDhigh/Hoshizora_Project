#pragma once
namespace rgb::moon {
struct EffectInfo {const wchar_t*name;bool speed,direction;int colors;};
// port.py:423-437 and 566-580, consumed by the actual Sync/Async/Merge
// handlers. Older 20/23-entry firmware tables are not the active V10 catalog.
inline constexpr EffectInfo Effects[]{
 {L"Static Color",false,false,1},{L"Rainbow",true,true,0},
 {L"Gradient Rainbow",true,false,0},{L"Breathing",true,false,4},
 {L"Breathing Rainbow",true,false,0},{L"Raceway",true,true,1},
 {L"Tiling",true,true,4},{L"Fade Out",true,true,1},
 {L"Trail",true,true,4},{L"Scan",true,false,2},
 {L"Building Blocks",true,true,1},{L"Disco",true,true,4},
 {L"Expand and Contract",true,false,4},{L"Lightning",true,false,2},
 {L"Addressing",true,true,1}};
inline constexpr int MergeEffects[]{1,5,6,7,8,9,10,12,13,14};
inline int EffectIndex(int wire,bool merged){return merged?MergeEffects[std::clamp(wire,0,9)]:std::clamp(wire,0,14);}
inline constexpr const wchar_t*Regions[]{L"Center",L"Parallel",L"Series",L"Left",L"Right",L"All"};
inline bool LayeredType(unsigned type){for(unsigned v:{1,4,5,6,8,9,10,11,14,15,16,17,18,19,20})if(v==type)return true;return false;}
}
