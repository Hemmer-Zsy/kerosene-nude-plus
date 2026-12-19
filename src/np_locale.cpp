#include "bridge.h"
#include "np_locale.h"
#include <cstring>
#include <string_view>

namespace nptext {
namespace {
// Same order as Kerosene 0.14.0. Keys are the original Simplified Chinese labels.
// All strings are static UTF-8, with no dependence on an external installation.
constexpr const char* codes[]={"en-US","zh-CN","fr-FR","de-DE","pl-PL","es-MX","pt-BR","ru-RU","tr-TR"};
constexpr const char* bank[][9]={
#include "np_strings.inc"
};
static_assert(std::size(bank)==143);
int lang=0;
int index(std::string_view code){
    for(int i=0;i<9;++i)if(code==codes[i])return i;
    return 0;
}
const char* find(std::string_view key){
    for(const auto& row:bank)if(key==row[1])return row[lang][0]?row[lang]:row[0];
    return nullptr;
}
bool ownTitle(const char* s){
    for(auto key:bank[0])if(!strcmp(s,key))return true;
    return false;
}
}
const char* language(){return codes[lang];}
bool chinese(){return lang==1;}
const char* L(const char* key){
    if(auto translated=find(key))return translated;
    return key;
}
const char* initialName(){
    // The host asks for metadata before an addon is active, also when disabled.
    // ViceHook lives beside the Kerosene data directory, unlike shadow ASIs.
    wchar_t file[32768]{};
    const auto dll=GetModuleHandleW(L"ViceHook.dll");
    const DWORD n=dll?GetModuleFileNameW(dll,file,32768):0;
    if(n && n<32768){
        auto path=std::wstring(file,n);
        const auto dir=path.find_last_of(L"\\/");
        util::Ini settings;
        if(dir!=std::wstring::npos && settings.load(path.substr(0,dir+1)+L"Kerosene\\settings.ini"))
            return bank[0][index(settings.get("language","en-US"))];
    }
    return bank[0][lang];
}
bool sync(){
    if(!bridge::host)return false;
    // The Settings list writes ui::settings.language immediately whereas
    // i18n::language() only changes on stock reload. Prefer the actual choice.
    auto c=bridge::at<const char*>(0x709530);
    if(c[5]!=0 || c[2]!='-')c=bridge::at<const char*>(0x708748);
    if(c[5]!=0 || c[2]!='-')return false;
    int n=index(std::string_view(c,5));
    if(n==lang)return false;
    lang=n;
    return true;
}
bool title(){
    using namespace bridge;
    if(!api || !host || !api->context || (uintptr_t)api->menu_create!=host+0x1be50)return false;
    // ABI 1.3 has no name/title setter. Only address the single page created
    // by this addon. Validate the ID, ownership, page count and old captions.
    // Never resize/free host strings with the addon's C runtime.
    const auto addr=uintptr_t(api->context);
    auto info=reinterpret_cast<KeroseneAddonInfoV1*>(addr+sizeof(addons::Module));
    if(uintptr_t(api)!=((uintptr_t(info)+sizeof(*info)+7u) & ~uintptr_t(7)) ||
       info->size!=sizeof(*info) || info->abi_major!=1 || strcmp(info->id,"previewplus.nudeplus") ||
       !ownTitle(info->name))return false;
    const auto deque=reinterpret_cast<const size_t*>(addr+0x470);
    if(deque[4]!=1 || !deque[1] || !deque[2] || (deque[2]&(deque[2]-1)) || deque[2]>4096)return false;
    auto page=reinterpret_cast<const uintptr_t*>(deque[1])[deque[3]&(deque[2]-1)];
    if(!page)return false;
    int ui=*reinterpret_cast<const int*>(page);
    if(ui<0 || size_t(ui)>=*at<const size_t*>(0x76c6b0))return false;
    auto orig=reinterpret_cast<const std::string*>(page+8);
    auto current=at<std::string*(*)(int)>(0x25bea0)(ui);
    if(!current || orig->size()>96 || current->size()>96 ||
        !ownTitle(orig->c_str()) || !ownTitle(current->c_str()))return false;
    const char* label=bank[0][lang];
    if(strlen(label)>=sizeof info->name)return false;
    if(*current!=label)at<std::string*(*)(std::string*,const char*,size_t)>(0x1e710)(current,label,strlen(label));
    strcpy(info->name,label);
    return *current==label && strcmp(info->name,label)==0;
}
// The core retains its full diagnostic strings. Render the typed combinations
// (actor, status, warnings and recovery result) without translating identifiers.
std::string message(const char* source){
    using SV=std::string_view;
    if(!source || !*source)return {};
    if(auto text=find(source))return text;
    if(!strcmp(source,"穿回：已穿回衣物"))return L("已穿回衣物");
    SV s=source;
    std::string result;
    auto append=[&](const char* fragment){
        if(!fragment || !*fragment)return;
        if(!result.empty())result+=" · ";
        result+=fragment;
    };
    if(auto cut=s.find("：");cut!=SV::npos){
        if(s.substr(0,cut)!="穿回")append(find(s.substr(0,cut)));
        s.remove_prefix(cut+strlen("："));
    }
    const char* end=nullptr;
    for(auto key:{"已验证恢复原外观","未能确认完整回滚，请使用穿回衣物"}){
        auto suffix=std::string("，")+key;
        if(s.size()>=suffix.size() && s.substr(s.size()-suffix.size())==suffix){
            s.remove_suffix(suffix.size());end=L(key);break;
        }
    }
    for(auto key:{"预检未通过，未改动衣物。","未提交外观，保留原装。","已核对细节槽位"}){
        if(s.substr(0,strlen(key))==key){
            append(L(key));s.remove_prefix(strlen(key));break;
        }
    }
    while(s.substr(0,strlen("（"))=="（"){
        auto stop=s.find("）");if(stop==SV::npos)break;
        append(find(s.substr(strlen("（"),stop-strlen("（"))));
        s.remove_prefix(stop+strlen("）"));
    }
    if(!s.empty()){
        if(auto part=find(s))append(part);
        else{
            const char* why=nullptr;
            for(auto k:{"未注册或不兼容","加载被拒绝","加载超时"})
                if(s.find(k)!=SV::npos){why=L(k);break;}
            if(why){
                auto space=s.find(' ');
                if(space!=SV::npos && s.size()>=space+9){
                    append(find(s.substr(0,space)));
                    result+=' ';result+=s.substr(space+1,8);
                }
            }
            append(why?why:L("操作未完成，请检查当前外观。"));
        }
    }
    // Kerosene clips notifications at 120 characters and discards a second
    // notification during the rate window. Drop context, never a recovery tip.
    append(end);
    auto count=[&]{return std::count_if(result.begin(),result.end(),
        [](unsigned char c){return (c&0xc0)!=0x80;});};
    while(count()>120){
        auto pos=result.find(" · ");
        if(pos==std::string::npos)break;
        result.erase(0,pos+strlen(" · "));
    }
    return result;
}

}
