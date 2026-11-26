#pragma once
// User-only visual preferences. Deliberately independent from protocol.h and hardware.
#include <windows.h>
#include <shlobj.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cwchar>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace hoshi {
constexpr unsigned AppearanceSchema=1;
constexpr size_t MaxImageBytes=32u*1024u*1024u;
constexpr uint64_t MaxImagePixels=24000000;
struct AppearanceSettings {
    int theme=0,dim=10,opacity=72,blur=0,fit=0,focalX=50,focalY=50,accentMode=0,palette=0;
    uint32_t customAccent=0x8B5CF6;
    bool focus=false,reduceMotion=false;
    std::wstring wallpaper,source;
};
inline const wchar_t* ThemeName(int theme){static const wchar_t* names[]={L"Hoshizora Dark",L"Galaxy Horizon",L"Nebula Dreams",L"Focus Minimal"};return names[std::clamp(theme,0,3)];}
inline bool Focus(const AppearanceSettings&s){return s.focus||s.theme==3;}
inline bool SafeAssetName(const std::wstring&s){
    if(s.empty())return true;if(s.size()>100||s.find(L"wallpaper-")!=0)return false;
    for(wchar_t c:s)if(!((c>=L'a'&&c<=L'z')||(c>=L'0'&&c<=L'9')||c==L'-'||c==L'.'))return false;
    auto dot=s.rfind(L'.');return dot!=std::wstring::npos&&(s.substr(dot)==L".png"||s.substr(dot)==L".jpg");
}
inline void Normalize(AppearanceSettings&s){
    s.theme=std::clamp(s.theme,0,3);s.dim=std::clamp(s.dim,0,90);s.opacity=std::clamp(s.opacity,70,100);s.blur=std::clamp(s.blur,0,2);s.fit=std::clamp(s.fit,0,1);
    s.focalX=std::clamp(s.focalX,0,100);s.focalY=std::clamp(s.focalY,0,100);s.accentMode=std::clamp(s.accentMode,0,2);s.palette=std::clamp(s.palette,0,5);s.customAccent&=0xFFFFFF;
    if(!SafeAssetName(s.wallpaper))s.wallpaper.clear();if(s.source.size()>32767)s.source.clear();
}
inline bool operator==(const AppearanceSettings&a,const AppearanceSettings&b){return a.theme==b.theme&&a.dim==b.dim&&a.opacity==b.opacity&&a.blur==b.blur&&a.fit==b.fit&&a.focalX==b.focalX&&a.focalY==b.focalY&&a.accentMode==b.accentMode&&a.palette==b.palette&&a.customAccent==b.customAccent&&a.focus==b.focus&&a.reduceMotion==b.reduceMotion&&a.wallpaper==b.wallpaper&&a.source==b.source;}
inline bool operator!=(const AppearanceSettings&a,const AppearanceSettings&b){return !(a==b);}
inline Gdiplus::Color Rgb(uint32_t rgb,BYTE alpha=255){return Gdiplus::Color(alpha,(BYTE)(rgb>>16),(BYTE)(rgb>>8),(BYTE)rgb);}
inline uint32_t ColorRgb(Gdiplus::Color c){return (uint32_t(c.GetR())<<16)|(uint32_t(c.GetG())<<8)|c.GetB();}
struct Palette {Gdiplus::Color bg,panel,card,line,muted,ink,accent,cyan,disabled,selected,success,warning,error;};
inline Palette PaletteFor(const AppearanceSettings&settings,uint32_t autoAccent=0x8B5CF6){
    auto s=settings;Normalize(s);static const uint32_t accents[]={0x8B5CF6,0x38BDF8,0xA855F7,0xEA97E7,0xFBBF24,0x10B981};
    uint32_t a=s.accentMode==2?s.customAccent:(s.accentMode==1?accents[s.palette]:autoAccent);
    BYTE alpha=Focus(s)?255:BYTE(s.opacity*255/100);
    BYTE cardAlpha=Focus(s)?255:BYTE(std::max(115,int(alpha)-26));
    BYTE borderAlpha=Focus(s)?220:108;
    return {
        Rgb(0x050714),                 // bg (--hz-void-deep)
        Rgb(0x0D122C,alpha),           // panel (--hz-glass-stage)
        Rgb(0x141B3E,cardAlpha),       // card (--hz-glass-card)
        Rgb(0xA78BFA,borderAlpha),     // line (--hz-rim-glass)
        Rgb(0xBCC8FF),                 // muted (--hz-starlight-sub, WCAG AA >= 4.5 over 70% bright glass)
        Rgb(0xF8FAFC),                 // ink (--hz-starlight)
        Rgb(a),                        // accent (--hz-nebula-purple / chosen)
        Rgb(0x38BDF8),                 // cyan (--hz-ion-cyan)
        Rgb(0x7C89B8),                 // disabled (--hz-starlight-muted)
        Rgb(0x3E267A,Focus(s)?255:215),// selected
        Rgb(0x10B981),                 // success (--hz-emerald-online)
        Rgb(0xFBBF24),                 // warning (--hz-lightning-gold)
        Rgb(0xFB7185)                  // error
    };
}
inline double Luminance(Gdiplus::Color c){auto f=[](double v){v/=255.;return v<=.04045?v/12.92:std::pow((v+.055)/1.055,2.4);};return .2126*f(c.GetR())+.7152*f(c.GetG())+.0722*f(c.GetB());}
inline double Contrast(Gdiplus::Color a,Gdiplus::Color b){double x=Luminance(a),y=Luminance(b);return (std::max(x,y)+.05)/(std::min(x,y)+.05);}
inline Gdiplus::Color AccentText(Gdiplus::Color a){auto dark=Rgb(0x080D1F),light=Rgb(0xFFFFFF);return Contrast(a,dark)>Contrast(a,light)?dark:light;}
inline std::string ToUtf8(const std::wstring&s){if(s.empty())return {};int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),(int)s.size(),nullptr,0,nullptr,nullptr);if(!n)return {};std::string out(n,' ');WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),(int)s.size(),out.data(),n,nullptr,nullptr);return out;}
inline std::wstring FromUtf8(const std::string&s){if(s.empty())return {};int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),(int)s.size(),nullptr,0);if(!n)return {};std::wstring out(n,L' ');MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),(int)s.size(),out.data(),n);return out;}
namespace detail {
struct Json {enum Kind {Other,Number,Boolean,String} kind=Other;double number=0;bool boolean=false;std::string string;};
class JsonReader {
    std::string_view text;size_t pos=0;bool good=true;std::map<std::string,Json> fields;
    void ws(){while(pos<text.size()&&(text[pos]==' '||text[pos]=='\t'||text[pos]=='\r'||text[pos]=='\n'))++pos;}
    bool take(char c){ws();if(pos<text.size()&&text[pos]==c){++pos;return true;}return false;}
    bool hex(unsigned&v){v=0;for(int i=0;i<4;++i){if(pos>=text.size())return false;char c=text[pos++];unsigned d=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:99;if(d>15)return false;v=v*16+d;}return true;}
    bool string(std::string&out){if(!take('"'))return false;while(pos<text.size()){unsigned char c=(unsigned char)text[pos++];if(c=='"')return true;if(c<32)return false;if(c!='\\'){out.push_back((char)c);continue;}if(pos==text.size())return false;char e=text[pos++];if(e=='"'||e=='\\'||e=='/')out.push_back(e);else if(e=='b')out+='\b';else if(e=='f')out+='\f';else if(e=='n')out+='\n';else if(e=='r')out+='\r';else if(e=='t')out+='\t';else if(e=='u'){unsigned cp;if(!hex(cp))return false;if(cp>=0xD800&&cp<=0xDBFF){if(pos+2>text.size()||text[pos++]!='\\'||text[pos++]!='u')return false;unsigned low;if(!hex(low)||low<0xDC00||low>0xDFFF)return false;cp=0x10000+((cp-0xD800)<<10)+low-0xDC00;}else if(cp>=0xDC00&&cp<=0xDFFF)return false;
        if(cp<0x80)out+=(char)cp;else if(cp<0x800){out+=(char)(0xC0|(cp>>6));out+=(char)(0x80|(cp&63));}else if(cp<0x10000){out+=(char)(0xE0|(cp>>12));out+=(char)(0x80|((cp>>6)&63));out+=(char)(0x80|(cp&63));}else{out+=(char)(0xF0|(cp>>18));out+=(char)(0x80|((cp>>12)&63));out+=(char)(0x80|((cp>>6)&63));out+=(char)(0x80|(cp&63));}
    }else return false;}return false;}
    bool value(Json&out,int depth){ws();if(depth>12||pos>=text.size())return false;
        if(take('{')){std::set<std::string> seen;if(take('}'))return true;do{std::string key;if(!string(key)||!seen.insert(key).second||!take(':'))return false;Json item;if(!value(item,depth+1))return false;if(depth==0)fields.emplace(std::move(key),std::move(item));if(take('}'))return true;}while(take(','));return false;}
        if(take('[')){if(take(']'))return true;do{Json item;if(!value(item,depth+1))return false;if(take(']'))return true;}while(take(','));return false;}
        if(text[pos]=='"'){out.kind=Json::String;return string(out.string);}
        for(auto literal:{"true","false","null"}){std::string_view word=literal;if(text.substr(pos,word.size())==word){pos+=word.size();out.kind=word=="null"?Json::Other:Json::Boolean;out.boolean=word=="true";return true;}}
        size_t start=pos;if(text[pos]=='-')++pos;if(pos>=text.size())return false;if(text[pos]=='0')++pos;else {if(text[pos]<'1'||text[pos]>'9')return false;while(pos<text.size()&&text[pos]>='0'&&text[pos]<='9')++pos;}
        if(pos<text.size()&&text[pos]=='.'){++pos;size_t digits=pos;while(pos<text.size()&&text[pos]>='0'&&text[pos]<='9')++pos;if(pos==digits)return false;}
        if(pos<text.size()&&(text[pos]=='e'||text[pos]=='E')){++pos;if(pos<text.size()&&(text[pos]=='+'||text[pos]=='-'))++pos;size_t digits=pos;while(pos<text.size()&&text[pos]>='0'&&text[pos]<='9')++pos;if(pos==digits)return false;}
        std::string number(text.substr(start,pos-start));out.number=std::strtod(number.c_str(),nullptr);out.kind=Json::Number;return std::isfinite(out.number);
    }
public:
    explicit JsonReader(std::string_view s):text(s){}
    bool parse(){if(text.size()>65536||text.empty())return false;if(text.substr(0,3)=="\xEF\xBB\xBF")pos=3;if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),(int)text.size(),nullptr,0))return false;ws();if(pos==text.size()||text[pos]!='{')return false;Json root;good=value(root,0);ws();return good&&pos==text.size();}
    const Json* get(const char*key)const{auto i=fields.find(key);return i==fields.end()?nullptr:&i->second;}
};
inline std::string Quote(const std::wstring&s){std::string o="\"";const auto utf=ToUtf8(s);for(unsigned char c:utf){if(c=='"'||c=='\\'){o+='\\';o+=(char)c;}else if(c<32){char b[7];std::snprintf(b,sizeof b,"\\u%04x",c);o+=b;}else o+=(char)c;}return o+'"';}
inline bool ReadFileBounded(const std::wstring&path,size_t maximum,std::vector<BYTE>&bytes){
    HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);if(f==INVALID_HANDLE_VALUE)return false;
    BY_HANDLE_FILE_INFORMATION info{};LARGE_INTEGER size{};bool ok=GetFileInformationByHandle(f,&info)&&!(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&GetFileSizeEx(f,&size)&&size.QuadPart>0&&(uint64_t)size.QuadPart<=maximum;
    if(ok){bytes.resize((size_t)size.QuadPart);DWORD read=0;ok=ReadFile(f,bytes.data(),(DWORD)bytes.size(),&read,nullptr)&&read==bytes.size();}CloseHandle(f);if(!ok)bytes.clear();return ok;
}
inline bool WriteFileFlushed(const std::wstring&path,const void*bytes,size_t size){HANDLE f=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(f==INVALID_HANDLE_VALUE)return false;DWORD n=0;bool ok=WriteFile(f,bytes,(DWORD)size,&n,nullptr)&&n==size&&FlushFileBuffers(f);CloseHandle(f);if(!ok)DeleteFileW(path.c_str());return ok;}
inline std::wstring Unique(){static unsigned sequence=0;return std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(++sequence);}
// Write a new sibling first so a failed snapshot refresh preserves the last
// complete file. WriteFileFlushed deliberately retains its CREATE_NEW contract.
inline bool ReplaceFileFlushed(const std::wstring&path,const void*bytes,size_t size){
    const auto temp=path+L".tmp-"+Unique();
    if(!WriteFileFlushed(temp,bytes,size))return false;
    if(MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
    DeleteFileW(temp.c_str());return false;
}
}
enum class ParseResult {Valid,Migrated,Invalid,FutureSchema};
inline ParseResult ParseAppearance(const std::string&json,AppearanceSettings&out){
    detail::JsonReader r(json);if(!r.parse())return ParseResult::Invalid;auto v=r.get("schemaVersion");int version=0;if(v){if(v->kind!=detail::Json::Number||v->number<0||v->number>2147483647||std::floor(v->number)!=v->number)return ParseResult::Invalid;version=(int)v->number;}if(version>1)return ParseResult::FutureSchema;
    AppearanceSettings s;auto integer=[&](const char*k,int&dest,int lo,int hi){auto q=r.get(k);if(!q)return true;if(q->kind!=detail::Json::Number||q->number<lo||q->number>hi||std::floor(q->number)!=q->number)return false;dest=(int)q->number;return true;};auto boolean=[&](const char*k,bool&dest){auto q=r.get(k);if(!q)return true;if(q->kind!=detail::Json::Boolean)return false;dest=q->boolean;return true;};auto str=[&](const char*k,std::wstring&dest){auto q=r.get(k);if(!q)return true;if(q->kind!=detail::Json::String||q->string.find('\0')!=std::string::npos)return false;dest=FromUtf8(q->string);return true;};int color=(int)s.customAccent;
    if(!integer("theme",s.theme,0,3)||!integer("dim",s.dim,0,90)||!integer("opacity",s.opacity,70,100)||!integer("blur",s.blur,0,2)||!integer("fit",s.fit,0,1)||!integer("focalX",s.focalX,0,100)||!integer("focalY",s.focalY,0,100)||!integer("accentMode",s.accentMode,0,2)||!integer("palette",s.palette,0,5)||!integer("customAccent",color,0,0xFFFFFF)||!boolean("focus",s.focus)||!boolean("reduceMotion",s.reduceMotion)||!str("wallpaper",s.wallpaper)||!str("source",s.source)||!SafeAssetName(s.wallpaper)||s.source.size()>32767)return ParseResult::Invalid;
    s.customAccent=(uint32_t)color;
    // Upgrade untouched Beta 11/12 legacy defaults so upgraded users immediately receive Cosmic Glass translucency & >=120Hz motion.
    if(!s.focus&&s.theme==0&&s.dim==28&&s.opacity==94&&s.blur==0&&s.accentMode==0&&s.customAccent==9463796&&s.wallpaper.empty()&&s.reduceMotion){
        s.dim=10;s.opacity=72;s.customAccent=0x8B5CF6;s.reduceMotion=false;
    }
    out=std::move(s);return version==1?ParseResult::Valid:ParseResult::Migrated;
}
inline std::string SerializeAppearance(const AppearanceSettings&settings){auto s=settings;Normalize(s);std::string j="{\n  \"schemaVersion\": 1";auto n=[&](const char*k,int v){j+=",\n  \""+std::string(k)+"\": "+std::to_string(v);};n("theme",s.theme);n("dim",s.dim);n("opacity",s.opacity);n("blur",s.blur);n("fit",s.fit);n("focalX",s.focalX);n("focalY",s.focalY);n("accentMode",s.accentMode);n("palette",s.palette);n("customAccent",(int)s.customAccent);j+=",\n  \"focus\": "+std::string(s.focus?"true":"false")+",\n  \"reduceMotion\": "+(s.reduceMotion?"true":"false")+",\n  \"wallpaper\": "+detail::Quote(s.wallpaper)+",\n  \"source\": "+detail::Quote(s.source)+"\n}\n";return j;}
struct ImageInfo {UINT width=0,height=0;std::wstring extension;};
inline bool ValidateImageBytes(const std::vector<BYTE>&b,ImageInfo&out,std::wstring&message){
    out={};auto be32=[&](size_t p){return (uint32_t(b[p])<<24)|(uint32_t(b[p+1])<<16)|(uint32_t(b[p+2])<<8)|b[p+3];};
    if(b.size()>=33&&b[0]==137&&b[1]==80&&b[2]==78&&b[3]==71&&b[4]==13&&b[5]==10&&b[6]==26&&b[7]==10&&be32(8)==13&&b[12]=='I'&&b[13]=='H'&&b[14]=='D'&&b[15]=='R'){out={be32(16),be32(20),L".png"};}
    else if(b.size()>4&&b[0]==255&&b[1]==216){size_t p=2;while(p+3<b.size()){if(b[p++]!=255)break;while(p<b.size()&&b[p]==255)++p;if(p>=b.size())break;BYTE marker=b[p++];if(marker==217||marker==218)break;if(marker==1||(marker>=208&&marker<=215))continue;if(p+2>b.size())break;size_t len=(b[p]<<8)|b[p+1];if(len<2||p+len>b.size())break;bool sof=marker>=192&&marker<=207&&marker!=196&&marker!=200&&marker!=204;if(sof){if(len<8)break;out={(UINT)((b[p+5]<<8)|b[p+6]),(UINT)((b[p+3]<<8)|b[p+4]),L".jpg"};break;}p+=len;}}
    if(out.extension.empty()){message=L"Only valid PNG and JPEG image signatures are accepted.";return false;}
    if(!out.width||!out.height||out.width>12000||out.height>12000||uint64_t(out.width)*out.height>MaxImagePixels||b.size()>MaxImageBytes){message=L"Image exceeds limits: 32 MiB, 12,000 pixels per side, 24 megapixels.";return false;}
    return true;
}
inline bool ValidateImage(const std::wstring&path,ImageInfo&out,std::wstring&message){std::vector<BYTE>b;if(!detail::ReadFileBounded(path,MaxImageBytes,b)){message=L"Image cannot be read, is empty, is a link, or exceeds 32 MiB.";return false;}return ValidateImageBytes(b,out,message);}
struct LoadResult {bool loaded=false,recovered=false,migrated=false,protectedSchema=false;std::wstring message;explicit operator bool()const{return loaded;}};
class AppearanceStore {
    std::wstring root;bool protectedSchema=false;
    bool ensure(std::wstring&message)const{int e=SHCreateDirectoryExW(nullptr,root.c_str(),nullptr);if(e!=ERROR_SUCCESS&&e!=ERROR_ALREADY_EXISTS&&e!=ERROR_FILE_EXISTS){message=L"Cannot create the current user's appearance folder.";return false;}DWORD a=GetFileAttributesW(root.c_str());if(a==INVALID_FILE_ATTRIBUTES||!(a&FILE_ATTRIBUTE_DIRECTORY)||(a&FILE_ATTRIBUTE_REPARSE_POINT)){message=L"Appearance folder must be a regular user directory.";return false;}return true;}
public:
    explicit AppearanceStore(std::wstring directory=L""):root(std::move(directory)){if(root.empty()){PWSTR p=nullptr;if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_DEFAULT,nullptr,&p))){root=p;CoTaskMemFree(p);root+=L"\\HOSHIZORA";}}while(root.size()>3&&(root.back()==L'\\'||root.back()==L'/'))root.pop_back();}
    const std::wstring& Root()const{return root;}
    std::wstring Path()const{return root+L"\\appearance.json";}
    std::wstring AssetPath(const std::wstring&name)const{return !name.empty()&&SafeAssetName(name)?root+L"\\"+name:L"";}
    bool Protected()const{return protectedSchema;}
    LoadResult Load(AppearanceSettings&out){
        out={};protectedSchema=false;LoadResult result;std::vector<BYTE>b;if(!detail::ReadFileBounded(Path(),65536,b)){if(GetFileAttributesW(Path().c_str())==INVALID_FILE_ATTRIBUTES){result.message=L"Default personal universe; no saved appearance yet.";return result;}}
        else {auto p=ParseAppearance(std::string(b.begin(),b.end()),out);if(p==ParseResult::Valid||p==ParseResult::Migrated){result.loaded=true;result.migrated=p==ParseResult::Migrated;result.message=result.migrated?L"Earlier appearance schema loaded; save to migrate.":L"Saved appearance loaded.";return result;}if(p==ParseResult::FutureSchema){result.protectedSchema=protectedSchema=true;result.message=L"A newer appearance schema is preserved. Saving is disabled in this build.";return result;}}
        if(detail::ReadFileBounded(Path()+L".bak",65536,b)){auto p=ParseAppearance(std::string(b.begin(),b.end()),out);if(p==ParseResult::Valid||p==ParseResult::Migrated){result.loaded=result.recovered=true;result.message=L"Appearance recovered from backup. Save to repair the primary file.";return result;}}
        out={};result.recovered=true;result.message=L"Invalid appearance file; safe defaults loaded. Save to repair it.";return result;
    }
    bool Save(const AppearanceSettings&settings,std::wstring&message){
        if(protectedSchema){message=L"Newer appearance settings were preserved; this build cannot overwrite them.";return false;}if(root.empty()||!ensure(message))return false;
        const auto text=SerializeAppearance(settings);const auto temp=Path()+L".tmp-"+detail::Unique();if(!detail::WriteFileFlushed(temp,text.data(),text.size())){message=L"Cannot write appearance settings.";return false;}
        std::vector<BYTE>old;if(detail::ReadFileBounded(Path(),65536,old)){AppearanceSettings prior;auto p=ParseAppearance(std::string(old.begin(),old.end()),prior);if(p==ParseResult::FutureSchema){DeleteFileW(temp.c_str());protectedSchema=true;message=L"Newer appearance schema detected; existing file left unchanged.";return false;}if(p==ParseResult::Valid||p==ParseResult::Migrated)CopyFileW(Path().c_str(),(Path()+L".bak").c_str(),FALSE);else CopyFileW(Path().c_str(),(Path()+L".corrupt-"+detail::Unique()).c_str(),TRUE);}
        if(!MoveFileExW(temp.c_str(),Path().c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){DeleteFileW(temp.c_str());message=L"Atomic appearance save failed; previous settings remain.";return false;}message=L"Personal universe saved for this Windows user. Hardware settings unchanged.";return true;
    }
    bool Import(const std::wstring&source,AppearanceSettings&settings,std::wstring&message){
        std::vector<BYTE>b;ImageInfo info;if(!detail::ReadFileBounded(source,MaxImageBytes,b)||!ValidateImageBytes(b,info,message)){if(message.empty())message=L"Image could not be read within the 32 MiB limit.";return false;}if(root.empty()||!ensure(message))return false;
        auto name=L"wallpaper-"+detail::Unique()+info.extension;const auto path=AssetPath(name);if(!detail::WriteFileFlushed(path,b.data(),b.size())){message=L"Could not copy image to the current user's appearance folder.";return false;}
        bool valid=false;{Gdiplus::Bitmap image(path.c_str(),FALSE);if(image.GetLastStatus()==Gdiplus::Ok&&image.GetWidth()==info.width&&image.GetHeight()==info.height){Gdiplus::Bitmap probe(32,32,PixelFormat32bppPARGB);Gdiplus::Graphics g(&probe);valid=g.DrawImage(&image,Gdiplus::Rect(0,0,32,32))==Gdiplus::Ok;}}
        if(!valid){DeleteFileW(path.c_str());message=L"The PNG/JPEG decoder rejected this image; appearance is unchanged.";return false;}settings.wallpaper=name;settings.source=source;message=L"Image copied privately for this user. Preview only; Save appearance to keep this selection.";return true;
    }
};
}
