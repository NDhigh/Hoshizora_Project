#include "mooncenter_import.h"
#include <shlobj.h>
#include <cmath>
#include <cstdlib>
#include <map>
#include <set>
#include <vector>

namespace rgb {
namespace {
constexpr size_t MaxFileBytes=1024*1024, MaxNodes=200000, MaxDepth=24;
struct Json {
    enum Kind {Null,Number,Array,Object,Other} kind=Null;
    double number=0;
    std::vector<Json> array;
    std::map<std::string,Json> object;
    const Json& at(size_t index)const {static const Json missing;return kind==Array&&index<array.size()?array[index]:missing;}
    const Json& at(const char* key)const {static const Json missing;auto i=object.find(key);return kind==Object&&i!=object.end()?i->second:missing;}
};
// Unknown fields (notably the large regional fan_dan table) are validated but
// not retained. No OEM code, expression or path from JSON is ever evaluated.
class Parser {
    std::string_view text;size_t pos=0,nodes=0;bool good=true;
    bool take(char c){if(pos<text.size()&&text[pos]==c){++pos;return true;}return false;}
    void white(){while(pos<text.size()&&(text[pos]==' '||text[pos]=='\r'||text[pos]=='\n'||text[pos]=='\t'))++pos;}
    bool fail(){good=false;return false;}
    unsigned hex(){if(pos>=text.size()){fail();return 0;}char c=text[pos++];if(c>='0'&&c<='9')return c-'0';if(c>='A'&&c<='F')return c-'A'+10;if(c>='a'&&c<='f')return c-'a'+10;fail();return 0;}
    unsigned unit(){unsigned n=0;for(int i=0;i<4;++i)n=n*16+hex();return n;}
    void utf8(std::string& out,unsigned n){
        if(n<128)out.push_back(static_cast<char>(n));
        else if(n<2048){out.push_back(static_cast<char>(192|(n>>6)));out.push_back(static_cast<char>(128|(n&63)));}
        else if(n<65536){out.push_back(static_cast<char>(224|(n>>12)));out.push_back(static_cast<char>(128|((n>>6)&63)));out.push_back(static_cast<char>(128|(n&63)));}
        else {out.push_back(static_cast<char>(240|(n>>18)));out.push_back(static_cast<char>(128|((n>>12)&63)));out.push_back(static_cast<char>(128|((n>>6)&63)));out.push_back(static_cast<char>(128|(n&63)));}
    }
    bool string(std::string& out){
        if(!take('"'))return fail();size_t start=pos;
        while(pos<text.size()&&good){unsigned char c=static_cast<unsigned char>(text[pos++]);if(c=='"')return true;if(c<32||pos-start>4096)return fail();
            if(c!='\\'){out.push_back(static_cast<char>(c));continue;}if(pos==text.size())return fail();char e=text[pos++];
            switch(e){case '"':case '\\':case '/':out.push_back(e);break;case 'b':out.push_back('\b');break;case 'f':out.push_back('\f');break;case 'n':out.push_back('\n');break;case 'r':out.push_back('\r');break;case 't':out.push_back('\t');break;
            case 'u':{unsigned n=unit();if(n>=0xD800&&n<=0xDBFF){if(!take('\\')||!take('u'))return fail();unsigned low=unit();if(low<0xDC00||low>0xDFFF)return fail();n=0x10000+(n-0xD800)*1024+(low-0xDC00);}else if(n>=0xDC00&&n<=0xDFFF)return fail();utf8(out,n);break;}default:return fail();}
        }return fail();
    }
    bool number(Json& out,bool keep){
        size_t start=pos;take('-');if(take('0')){if(pos<text.size()&&text[pos]>='0'&&text[pos]<='9')return fail();}
        else {size_t digits=pos;while(pos<text.size()&&text[pos]>='0'&&text[pos]<='9')++pos;if(pos==digits)return fail();}
        if(take('.')){size_t digits=pos;while(pos<text.size()&&text[pos]>='0'&&text[pos]<='9')++pos;if(pos==digits)return fail();}
        if(take('e')||take('E')){if(!take('+'))take('-');size_t digits=pos;while(pos<text.size()&&text[pos]>='0'&&text[pos]<='9')++pos;if(pos==digits)return fail();}
        if(pos-start>64)return fail();std::string token(text.substr(start,pos-start));char* end=nullptr;double n=std::strtod(token.c_str(),&end);if(!std::isfinite(n)||end!=token.c_str()+token.size())return fail();
        if(keep){out.kind=Json::Number;out.number=n;}return true;
    }
    bool wanted(const std::string& key)const{
        static const std::set<std::string> keys{"ver","fan_argb_button_model_index","fan_basic_effect","fan_advanced_effect","ARGB_TEN_MODEL1","gaoji_ten_dengxiao_leixing","MCU_C_FLAG","fan_dan_sync_chuji","fan_qun_async","fan_dan","On_Effect","FAN_speed"};return keys.count(key)!=0;
    }
    bool value(Json& out,bool keep,size_t depth){
        if(depth>MaxDepth||++nodes>MaxNodes)return fail();white();if(pos>=text.size())return fail();
        if(take('{')){if(keep)out.kind=Json::Object;std::set<std::string> seen;white();if(take('}'))return true;
            do{white();std::string key;if(!string(key)||!seen.insert(key).second)return fail();white();if(!take(':'))return fail();Json child;bool retain=keep&&(depth!=0||wanted(key));if(!value(child,retain,depth+1))return false;if(retain)out.object.emplace(std::move(key),std::move(child));white();if(take('}'))return true;}while(take(','));return fail();}
        if(take('[')){if(keep)out.kind=Json::Array;white();if(take(']'))return true;do{Json child;if(!value(child,keep,depth+1))return false;if(keep)out.array.push_back(std::move(child));white();if(take(']'))return true;}while(take(','));return fail();}
        if(text[pos]=='"'){std::string ignored;if(!string(ignored))return false;if(keep)out.kind=Json::Other;return true;}
        for(auto literal:{"true","false","null"}){std::string_view word=literal;if(text.substr(pos,word.size())==word){pos+=word.size();if(keep)out.kind=Json::Other;return true;}}
        return number(out,keep);
    }
public:
    explicit Parser(std::string_view input):text(input){}
    bool parse(Json& root){
        if(text.empty()||text.size()>MaxFileBytes||!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),nullptr,0))return false;
        if(text.size()>=3&&text.substr(0,3)=="\xEF\xBB\xBF")pos=3;
        if(!value(root,true,0))return false;white();return good&&pos==text.size()&&root.kind==Json::Object;
    }
};
bool integer(const Json& j,int lo,int hi,int& out){if(j.kind!=Json::Number||j.number<lo||j.number>hi||std::floor(j.number)!=j.number)return false;out=static_cast<int>(j.number);return true;}
bool preset(const Json& row,int effect,bool withEffect,MoonPreset& out){
    if(row.kind!=Json::Array||row.array.size()!=(withEffect?16u:15u))return false;size_t offset=0;
    if(withEffect){if(!integer(row.at(offset++),0,14,effect))return false;}
    out.effect=effect;if(!integer(row.at(offset++),1,6,out.speed)||!integer(row.at(offset++),0,1,out.direction)||!integer(row.at(offset++),0,255,out.brightness))return false;
    for(int& c:out.colors)if(!integer(row.at(offset++),0,255,c))return false;return true;
}
struct File {
    HANDLE handle=INVALID_HANDLE_VALUE;~File(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}
    bool open(const std::wstring& path){handle=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);if(handle==INVALID_HANDLE_VALUE)return false;BY_HANDLE_FILE_INFORMATION info{};return GetFileInformationByHandle(handle,&info)&&!(info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY));}
    bool read(std::string& out){LARGE_INTEGER size{};if(!GetFileSizeEx(handle,&size)||size.QuadPart<=0||static_cast<uint64_t>(size.QuadPart)>MaxFileBytes)return false;out.resize(static_cast<size_t>(size.QuadPart));DWORD got=0;return ReadFile(handle,out.data(),static_cast<DWORD>(out.size()),&got,nullptr)&&got==out.size();}
};
}
bool ParseMoonSettings(std::string_view memoryJson,std::string_view configJson,MoonSettings& out,std::wstring& message,MoonExtended* extra){
    Json memory,config;if(!Parser(memoryJson).parse(memory)||!Parser(configJson).parse(config)){message=L"Mooncenter JSON is malformed or exceeds the import limits.";return false;}
    int version=0;if(!integer(memory.at("ver"),14,14,version)||!integer(config.at("ver"),7,7,version)){message=L"Unsupported Mooncenter configuration schema; expected memory v14 and config v7.";return false;}
    int model=0,page=0,effect=0,off=0;const auto& advanced=memory.at("fan_advanced_effect");
    if(!integer(memory.at("fan_argb_button_model_index"),0,2,model)||!integer(advanced.at(size_t(0)),0,4,page)||!integer(advanced.at(size_t(13)),0,1,off)) {message=L"Mooncenter page or LED power selection is invalid.";return false;}
    if(model==2){message=L"Mooncenter canvas/layer effects cannot be imported as native presets. Select a native shared, classic port or merged preset in Mooncenter first.";return false;}
    MoonSettings candidate;candidate.mode=1;candidate.enabled=off?0:1;
    // fan_advanced_effect[1] is a port selection, never the previous page.
    const bool fallback=model==0||page>=3;
    if(fallback)page=2;
    if(page==0){
        if(!integer(memory.at("fan_basic_effect"),0,14,effect)||!preset(config.at("fan_dan_sync_chuji").at(static_cast<size_t>(effect)),effect,false,candidate.preset)){message=L"Saved shared Mooncenter preset is invalid or unsupported.";return false;}
        candidate.perPort=0;for(auto& p:candidate.ports)p=candidate.preset;
        message=L"Imported the saved shared native preset from PC. This is a draft, not live hub state.";
    }else if(page==1){
        const auto& categories=memory.at("gaoji_ten_dengxiao_leixing");const auto& models=memory.at("ARGB_TEN_MODEL1");
        if(categories.kind!=Json::Array||categories.array.size()!=10||models.kind!=Json::Array||models.array.size()!=10){message=L"Saved Mooncenter port preset table is invalid.";return false;}
        for(size_t port=0;port<10;++port){int category=0;
            if(!integer(categories.at(port).at(size_t(0)),extra?1:4,4,category)){message=L"A saved port uses a regional/layered preset. Import currently supports whole-port classic presets only.";return false;}
            if(!preset(models.at(port).at(size_t(5)),0,true,candidate.ports[port])){message=L"A saved classic Mooncenter port preset is invalid or unsupported.";return false;}
        }
        candidate.perPort=1;candidate.preset=candidate.ports[0];
        message=L"Imported 10 saved classic port presets as whole-port effects. Regional layers and live hub state are not imported.";
    }else{
        if(!integer(advanced.at(size_t(2)),0,14,effect)||!preset(config.at("fan_qun_async").at(static_cast<size_t>(effect)),effect,false,candidate.preset)){message=L"Saved merged Mooncenter preset is invalid or unsupported.";return false;}
        candidate.perPort=2;for(auto& p:candidate.ports)p=candidate.preset;
        message=fallback?L"Imported the stored merged preset. Mooncenter was on a non-lighting page; its active effect cannot be inferred. This is a PC draft, not live hub state.":L"Imported the saved merged native preset from PC. This is a draft, not live hub state.";
    }
    int ownership=0;if(integer(memory.at("MCU_C_FLAG").at(size_t(0)),0,1,ownership)&&ownership==1)message+=L" PC settings had motherboard RGB sync enabled; applying this draft gives Luma LED control.";
    if(!ValidMoonSettings(candidate)){message=L"The native preset is unsupported by this Luma build.";return false;}
    if(extra){
        MoonExtended e{};int basic=0,merged=0;
        if(!integer(memory.at("fan_basic_effect"),0,14,basic)||!integer(advanced.at(size_t(2)),0,14,merged)||
           !preset(config.at("fan_dan_sync_chuji").at(basic),basic,false,e.sync)||!preset(config.at("fan_qun_async").at(merged),merged,false,e.merge)){
            message=L"Saved Sync/Merge effect table is invalid.";return false;}
        const auto&models=memory.at("ARGB_TEN_MODEL1");const auto&categories=memory.at("gaoji_ten_dengxiao_leixing");
        for(size_t port=0;port<10;port++){int category=4;if(!integer(categories.at(port).at(size_t(0)),1,4,category)){message=L"Invalid Async category.";return false;}
            e.ports[port].category=category;for(size_t region=0;region<6;region++)if(!preset(models.at(port).at(region),0,true,e.ports[port].regions[region])){message=L"Invalid Async regional preset.";return false;}}
        e.asyncEnabled=1;
        MoonPreset cached;
        for(int effect=0;effect<15;effect++){if(!preset(config.at("fan_dan_sync_chuji").at(effect),effect,false,cached)){message=L"Incomplete Sync preset history.";return false;}e.syncCache[effect]=PackMoonPreset(cached);}
        for(int effect=0;effect<10;effect++){if(!preset(config.at("fan_qun_async").at(effect),effect,false,cached)){message=L"Incomplete Merge preset history.";return false;}e.mergeCache[effect]=PackMoonPreset(cached);}
        for(int port=0;port<10;port++)for(int region=0;region<6;region++)for(int effect=0;effect<15;effect++){
            if(!preset(config.at("fan_dan").at(region).at(effect).at(port),effect,false,cached)){message=L"Incomplete Async regional preset history.";return false;}e.asyncCache[port][region][effect]=PackMoonPreset(cached);}
        e.cacheEnabled=1;
        const auto&boot=memory.at("On_Effect");if(boot.kind==Json::Array&&boot.array.size()==17){Json row;row.kind=Json::Array;row.array.assign(boot.array.begin()+1,boot.array.end());if(!preset(row,0,true,e.boot)){message=L"Invalid fixed boot preset.";return false;}}
        int mode=0,duty=60;if(integer(memory.at("MCU_C_FLAG").at(size_t(1)),0,1,mode))e.fan.mode=mode?0:1;
        if(integer(memory.at("FAN_speed"),0,100,duty))e.fan.duty=duty;
        const auto&curve=advanced.at(size_t(17));
        if(curve.kind==Json::Array&&curve.array.size()==3){
            for(size_t i=0;i<3;i++){const auto&point=curve.at(i);const auto&x=point.at(size_t(0));const auto&y=point.at(size_t(1));
                if(point.kind!=Json::Array||point.array.size()!=2||x.kind!=Json::Number||y.kind!=Json::Number||x.number<20||x.number>=100||y.number<20||y.number>100){message=L"Saved fan curve is invalid.";return false;}
                e.fan.temperature[i]=static_cast<int>(std::lround(x.number));e.fan.percent[i]=static_cast<int>(std::lround(y.number));}
            // OEM adds a fixed (100 C,100%) endpoint; preserve it, then clamp.
            e.fan.temperature[3]=100;e.fan.percent[3]=100;e.fan.temperature[4]=110;e.fan.percent[4]=100;
        }
        int automatic=0,sensor=0;if(e.fan.mode!=0&&integer(advanced.at(size_t(6)),0,1,automatic)&&automatic&&integer(advanced.at(size_t(7)),0,1,sensor)){
            if(sensor==1)e.fan.mode=2;else message+=L" CPU-based automatic fan mode is excluded; imported manual duty instead.";
        }
        // Import does not grant fan ownership. Only Apply fan speed does so.
        e.fan.managed=0;if(!ValidMoonExtended(e)){message=L"Extended Mooncenter settings failed validation.";return false;}
        *extra=e;message+=L" Sync, Merge, all six Async regions, fixed boot and fan settings imported as drafts; fan control is unchanged. Curve points use whole degrees and percentages.";
    }
    out=candidate;return true;
}
bool ImportMoonSettings(MoonSettings& out,MoonStatus& status,std::wstring& message,MoonExtended* extra){
    PWSTR publicPath=nullptr;if(FAILED(SHGetKnownFolderPath(FOLDERID_Public,0,nullptr,&publicPath))){message=L"Cannot locate the Windows Public profile for Mooncenter settings.";return false;}
    std::wstring folder=std::wstring(publicPath)+L"\\AppData\\Roaming\\robobloq\\fan";CoTaskMemFree(publicPath);
    File memory,config;std::string memoryText,configText;
    if(!memory.open(folder+L"\\fan_jiyi_config.json")||!config.open(folder+L"\\fan_config.json")||!memory.read(memoryText)||!config.read(configText)){message=L"Cannot read Mooncenter PC settings. Files may be missing, busy, redirected or larger than 1 MiB.";return false;}
    if(!ParseMoonSettings(memoryText,configText,out,message,extra))return false;
    status.imported=1;wcsncpy_s(status.source,folder.c_str(),_TRUNCATE);wcsncpy_s(status.detail,message.c_str(),_TRUNCATE);return true;
}
}
