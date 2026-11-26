#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../src/ui_background.h"
#include <cstdio>
#include <filesystem>
int failures=0,checks=0;
#define CHECK(x) do{++checks;if(!(x)){++failures;printf("FAIL %d: %s\n",__LINE__,#x);}}while(0)
bool Write(const std::wstring&p,const std::string&s){DeleteFileW(p.c_str());return hoshi::detail::WriteFileFlushed(p,s.data(),s.size());}
void Png(const std::wstring&p,int w,int h,Gdiplus::Color color,const wchar_t* format=L"image/png"){using namespace Gdiplus;Bitmap b(w,h,PixelFormat32bppPARGB);{Graphics g(&b);g.Clear(color);Pen line(Color(255,0,0,0),4);g.DrawLine(&line,0,0,w,h);}UINT n=0,size=0;GetImageEncodersSize(&n,&size);std::vector<BYTE>v(size);auto*e=(ImageCodecInfo*)v.data();GetImageEncoders(n,size,e);for(UINT i=0;i<n;i++)if(wcscmp(e[i].MimeType,format)==0){CHECK(b.Save(p.c_str(),&e[i].Clsid,nullptr)==Ok);return;}}
int wmain(){using namespace hoshi;using namespace Gdiplus;
 GdiplusStartupInput input;ULONG_PTR token;CHECK(GdiplusStartup(&token,&input,nullptr)==Ok);
 wchar_t temp[MAX_PATH];GetTempPathW(MAX_PATH,temp);auto root=std::wstring(temp)+L"hoshizora-tests-"+detail::Unique();std::filesystem::create_directories(root);
 {
 AppearanceSettings a,b;CHECK(ParseAppearance(SerializeAppearance(a),b)==ParseResult::Valid&&a==b);
 CHECK(ParseAppearance("{\"schemaVersion\":1,\"futureField\":{\"v\":[true,5,\"ok\"]}}",b)==ParseResult::Valid);
 CHECK(ParseAppearance("{\"schemaVersion\":0,\"dim\":40}",b)==ParseResult::Migrated&&b.dim==40);
 CHECK(ParseAppearance("{\"schemaVersion\":2}",b)==ParseResult::FutureSchema);
 CHECK(ParseAppearance("{\"dim\":2,\"dim\":3}",b)==ParseResult::Invalid);
 for(auto s:{"[]","{","{\"dim\":-1}","{\"opacity\":69}","{\"dim\":1.5}","{\"wallpaper\":\"../x.png\"}","{\"dim\":1e999}","{\"focus\":1}","{\"source\":\"\\u0000\"}"})CHECK(ParseAppearance(s,b)==ParseResult::Invalid);
 CHECK(!SafeAssetName(L"wallpaper-../../x.png"));CHECK(!SafeAssetName(L"C:\\x.jpg"));
 AppearanceStore store(root+L"\\user-a"),other(root+L"\\user-b");std::wstring message;
 // A second evidence snapshot must replace the first. A locked destination
 // must preserve that complete snapshot, not leave partial/truncated JSON.
 auto snapshot=root+L"\\session.json";std::string first="{\"session\":1}",second="{\"session\":2}";std::vector<BYTE> saved;
 CHECK(detail::ReplaceFileFlushed(snapshot,first.data(),first.size()));CHECK(detail::ReplaceFileFlushed(snapshot,second.data(),second.size()));
 CHECK(detail::ReadFileBounded(snapshot,1024,saved)&&std::string(saved.begin(),saved.end())==second);
 HANDLE locked=CreateFileW(snapshot.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);CHECK(locked!=INVALID_HANDLE_VALUE);
 CHECK(!detail::ReplaceFileFlushed(snapshot,first.data(),first.size()));if(locked!=INVALID_HANDLE_VALUE)CloseHandle(locked);
 CHECK(detail::ReadFileBounded(snapshot,1024,saved)&&std::string(saved.begin(),saved.end())==second);
 a.theme=2;a.dim=44;a.customAccent=0xEEFABC;CHECK(store.Save(a,message));CHECK(store.Load(b).loaded&&a==b);CHECK(!other.Load(b).loaded&&b.theme==0);CHECK(other.Save(b,message));
 a.dim=63;CHECK(store.Save(a,message));CHECK(Write(store.Path(),"broken"));CHECK(store.Load(b).recovered&&b.dim==44);CHECK(store.Save(b,message));CHECK(store.Load(b).loaded);
 CHECK(Write(store.Path(),"{\"schemaVersion\":99}"));CHECK(store.Load(b).protectedSchema);CHECK(!store.Save(a,message));CHECK(Write(store.Path(),SerializeAppearance(a)));CHECK(store.Load(b).loaded);
 auto img=root+L"\\white.png";Png(img,160,90,Color(255,255,255,255));CHECK(store.Import(img,a,message));auto privateImage=store.AssetPath(a.wallpaper);CHECK(!a.wallpaper.empty()&&GetFileAttributesW(privateImage.c_str())!=INVALID_FILE_ATTRIBUTES);CHECK(store.Save(a,message));CHECK(store.Load(b).loaded&&a==b);
 // Removing the original does not remove the private wallpaper.
 DeleteFileW(img.c_str());CHECK(GetFileAttributesW(privateImage.c_str())!=INVALID_FILE_ATTRIBUTES);
 auto jpeg=root+L"\\test.jpg";Png(jpeg,150,100,Color(255,30,90,200),L"image/jpeg");AppearanceSettings jpegSettings;CHECK(store.Import(jpeg,jpegSettings,message)&&jpegSettings.wallpaper.find(L".jpg")!=std::wstring::npos);
 CHECK(Write(img,"not a PNG"));auto before=a;CHECK(!store.Import(img,a,message)&&a==before);
 std::vector<BYTE> giant(33);BYTE signature[]{137,80,78,71,13,10,26,10,0,0,0,13,'I','H','D','R'};memcpy(giant.data(),signature,sizeof(signature));giant[16]=0x7f;giant[19]=1;giant[23]=1;ImageInfo info;CHECK(!ValidateImageBytes(giant,info,message));
 auto huge=root+L"\\large.png";HANDLE big=CreateFileW(huge.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);CHECK(big!=INVALID_HANDLE_VALUE);if(big!=INVALID_HANDLE_VALUE){LARGE_INTEGER length;length.QuadPart=MaxImageBytes+1;SetFilePointerEx(big,length,nullptr,FILE_BEGIN);SetEndOfFile(big);CloseHandle(big);}CHECK(!ValidateImage(huge,info,message));
 BackgroundCache cache;Bitmap dest(1280,900,PixelFormat32bppPARGB);Graphics g(&dest);cache.Draw(g,1280,900,a,store);CHECK(cache.DecodeCount()==1);unsigned built=cache.BuildCount();for(int i=0;i<15;i++)cache.Draw(g,1280,900,a,store);CHECK(cache.DecodeCount()==1&&cache.BuildCount()==built);
 cache.Draw(g,1600,900,a,store);CHECK(cache.DecodeCount()==1);auto originalBuild=cache.BuildCount();a.blur=2;cache.Draw(g,1280,900,a,store);CHECK(cache.BuildCount()>originalBuild&&cache.DecodeCount()==1);
 a.focus=true;cache.Draw(g,1280,900,a,store);CHECK(cache.DecodeCount()==1);a.focus=false;cache.Draw(g,1280,900,a,store);CHECK(cache.DecodeCount()==2);
 // The imported private image is deleted/replaced between paints: fallback and retry are bounded.
 CHECK(DeleteFileW(privateImage.c_str()));cache.Draw(g,1280,900,a,store);CHECK(!cache.Message().empty());Png(privateImage,120,100,Color(255,30,140,230));cache.Draw(g,1280,900,a,store);CHECK(cache.Message().empty());
 a.wallpaper.clear();a.blur=0;a.focus=false;DWORD firstGdi=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);for(int i=0;i<100;i++){a.theme=i%4;a.dim=i%91;a.opacity=70+i%31;cache.Draw(g,1280+(i%2)*120,900,a,store);}DWORD afterGdi=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);CHECK(afterGdi<=firstGdi+1);printf("100 theme/resize changes: GDI %lu -> %lu; builds %u, decodes %u\n",firstGdi,afterGdi,cache.BuildCount(),cache.DecodeCount());
 for(int i=0;i<4;i++){a.theme=i;a.opacity=70;auto p=PaletteFor(a);CHECK(Contrast(p.ink,Rgb(0x111A32))>=4.5);CHECK(Contrast(p.accent,AccentText(p.accent))>=4.5);}
 auto pal=PaletteFor(a);auto composite=[](BYTE top,BYTE bottom,BYTE alpha){return BYTE((unsigned(top)*alpha+unsigned(bottom)*(255-alpha))/255);};Color brightPanel(255,composite(pal.panel.GetR(),191,pal.panel.GetA()),composite(pal.panel.GetG(),191,pal.panel.GetA()),composite(pal.panel.GetB(),191,pal.panel.GetA()));CHECK(Contrast(pal.ink,brightPanel)>=4.5&&Contrast(pal.muted,brightPanel)>=4.5);
 for(auto rgb:{0x000000u,0xFFFFFFu,0x808080u,0xFF00FFu})CHECK(Contrast(Rgb(rgb),AccentText(Rgb(rgb)))>=4.5);
 cache.Clear();
 }
 // Only the unique temporary test root created above is removed.
 std::filesystem::remove_all(root);GdiplusShutdown(token);printf("Appearance: %d checks, %d failures\n",checks,failures);return failures?1:0;
}
