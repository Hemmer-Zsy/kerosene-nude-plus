// Purely offline. No ViceHook import library, game process, live modules or native calls.
#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
std::string mockTitle;
#include "locale-offline.inc"
#include "panel.cpp"

namespace {
struct Entry {
    char kind;
    std::string label,desc;
    bool visible=true;
    int value=0;
    void* user=nullptr;
    KeroActionFn action=nullptr;
    KeroToggleFn change=nullptr;
    KeroTextFn info=nullptr;
    KeroIntFn adjust=nullptr;
};
std::vector<Entry> rows;
static char fakeHost[0x709600]{};
bool opened=true,keeping=false,hasPed=false,male=true,safe=true;
int writes=0, lastPart=-1, lastValue=0, saves=0, resets=0;
uint64_t identityOffset=0;
int took=0,dressed=0,switched=0,notes=0,checks=0,menus=0;
double clockNow=0;
#define REQUIRE(x) do{++checks;if(!(x)){std::printf("FAIL line %d %s\n",__LINE__,#x);std::exit(1);}}while(0)
std::string clean(std::string s) {
    if(s.size()>=3 && s.substr(s.size()-3)=="\xE2\x81\xA0")s.resize(s.size()-3);
    return s;
}
KeroItem add(char k, const char* label,const char* desc,void* user) {
    rows.push_back({k,label,desc});rows.back().user=user;
    return KeroItem(rows.size());
}
Entry& row(KeroItem id){REQUIRE(id && id<=rows.size());return rows[id-1];}
std::string right(Entry& r){
    char out[KEROSENE_MAX_TEXT+1]{};
    REQUIRE(r.info);
    r.info(r.user,out,KEROSENE_MAX_TEXT);
    return out;
}
KeroseneApiV1 makeApi() {
    KeroseneApiV1 a{};a.size=sizeof(a);a.abi_major=1;a.abi_minor=3;
    a.context=&rows;
    a.menu_create=[](void*,const char* title)->KeroMenu{++menus;mockTitle=title;return 1;};
    a.add_info=[](void*,KeroMenu,const char* l,const char* d,KeroTextFn f,void* u){auto i=add('i',l,d,u);row(i).info=f;return i;};
    a.add_action=[](void*,KeroMenu,const char* l,const char* d,KeroActionFn f,void* u){auto i=add('a',l,d,u);row(i).action=f;return i;};
    a.add_toggle=[](void*,KeroMenu,const char* l,const char* d,int v,KeroToggleFn f,void* u){auto i=add('t',l,d,u);row(i).change=f;row(i).value=v;return i;};
    a.add_int=[](void*,KeroMenu,const char* l,const char* d,int v,int,int,int,const char*,KeroIntFn f,void* u){auto i=add('n',l,d,u);row(i).value=v;row(i).adjust=f;return i;};
    a.item_set_visible=[](void*,KeroItem i,int v)->int{row(i).visible=v!=0;return KEROSENE_OK;};
    a.item_set_label=[](void*,KeroItem i,const char* v)->int{row(i).label=v;return KEROSENE_OK;};
    a.item_set_description=[](void*,KeroItem i,const char* v)->int{row(i).desc=v;return KEROSENE_OK;};
    a.item_set_toggle=[](void*,KeroItem i,int v)->int{REQUIRE(row(i).kind=='t');row(i).value=v;return KEROSENE_OK;};
    a.item_set_int=[](void*,KeroItem i,int v)->int{REQUIRE(row(i).kind=='n');row(i).value=v;return KEROSENE_OK;};
    a.get_state=[](void*)->uint32_t{return opened?KEROSENE_STATE_MENU_OPEN:0u;};
    a.notify=[](void*,const char*){++notes;};
    return a;
}
}
namespace bridge {
const KeroseneApiV1* api=nullptr;
uintptr_t host=reinterpret_cast<uintptr_t>(fakeHost);
bool live=true;
bool playerKeeping(){return keeping;}
void playerTake(){++took;}
void playerSetKeeping(bool on){keeping=on;++switched;}
void playerDress(){++dressed;keeping=false;}
}
namespace util { void log(const char*,...){} }
namespace peds {const char* knownName(uint64_t){return nullptr;}}
namespace game {
Ped me(){Ped p{};p.a=hasPed?17:0;return p;}
bool exists(const Entity& p){return p.a==17;}
uint64_t modelOf(const Entity&){return male?101:102;}
}
namespace nudeplus {
bool busy(){return false;}
bool safeScene(){return safe;}
bool eligible(const Ped&,std::string*){return hasPed;}
uint64_t identityOf(const Ped&){return (male?9:11)+identityOffset;}
unsigned long long revision(){return static_cast<unsigned long long>(clockNow);}
void rememberProfile(const Ped&){++saves;}
void resetProfile(const Ped&){}
Snapshot inspect(const Ped& p){
    Snapshot s;s.readOk=true;s.identity=identityOf(p);s.character=male?Character::Jason:Character::Lucia;
    s.sex=male?Sex::Male:Sex::Female;s.details.resize(kDetailCount);
    for(int i=0;i<kDetailCount;++i){auto& d=s.details[i];d.kind=Detail(i);
        d.applicable=(i==3 || i==4 || (!male&&i<2));d.present=true;d.ours=i==3;
        d.item=0x1058A252u;d.variant=0x44E21C90u;}
    return s;
}
}
namespace bodyshape {
bool sizeRead(const Ped&,float* out,int n){for(int i=0;i<n;++i)out[i]=105.f;return true;}
bool sizePartSupported(const Ped&,int){return true;}
float sizePartMin(int){return 80;}
float sizePartMax(int){return 120;}
unsigned sizeWrittenMask(const Ped&){return 0;}
bool sizeWrite(const Ped&,int i,float v){++writes;lastPart=i;lastValue=int(v);return true;}
bool sizeResetAll(const Ped&){return true;}
bool sizeReset(const Ped&,int i){++resets;lastPart=i;return true;}
}
void tick(){npaddon::panelTick(++clockNow);}
void verify(int lang) {
    using namespace nptext;
    REQUIRE(rows.size()==32);
    std::vector<Entry*> visible;
    for(auto& entry:rows){
        REQUIRE(!entry.label.empty() && entry.label.size()<=KEROSENE_MAX_LABEL);
        REQUIRE(entry.desc.size()<=KEROSENE_MAX_DESCRIPTION);
        if(entry.visible)visible.push_back(&entry);
    }
    REQUIRE(visible.size()>=5);
    REQUIRE(mockTitle==bank[0][lang]);
    int lbl[]={1,2,103,5},hint[]={3,4,140};
    for(int i=0;i<4;++i) {
        const auto& r=*visible[i];REQUIRE(&r==&rows[i]);REQUIRE(r.kind=="atai"[i]);
        REQUIRE(clean(r.label)==bank[lbl[i]][lang]);
        if(i<3)REQUIRE(r.desc==bank[hint[i]][lang]);
    }
    REQUIRE(visible[1]->value==int(keeping));
    auto& tail=*visible.back();REQUIRE(&tail==&rows.back());REQUIRE(tail.kind=='i');
    REQUIRE(clean(tail.label)==bank[141][lang]);
    REQUIRE(!tail.desc.empty() && tail.desc==bank[142][lang]);
    REQUIRE(tail.desc.find("Kerosene")!=std::string::npos);
    REQUIRE(tail.desc.size()<=KEROSENE_MAX_DESCRIPTION);
    REQUIRE(right(tail)=="v" NUDE_PLUS_VERSION);
    char guard[5]={'X','X','X','X','X'};tail.info(tail.user,guard,3);
    REQUIRE(std::string(guard)=="v1" && guard[3]=='X');
    for(int part=0;part<9;++part) {
        const std::string reset=std::string(bank[61][lang])+(lang==1?"":" · ")+bank[11+part][lang];
        REQUIRE(clean(rows[22+part].label)==reset);
    }
}
void verifyDictionary(int lang){
    using namespace nptext;
    REQUIRE(ownTitle(mockTitle.c_str()) && !ownTitle("Another addon"));
    REQUIRE(std::string(language())==codes[lang]);
    for(auto& item:bank){
        REQUIRE(item[lang] && item[lang][0]);
        REQUIRE(std::string(L(item[1]))==item[lang]);
        REQUIRE(message(item[1])==item[lang]);
    }
    REQUIRE(message(nullptr).empty());
    REQUIRE(message("穿回：已穿回衣物")==bank[99][lang]);
    REQUIRE(message("Unknown status")==bank[139][lang]);
    auto msg=message("目标人物：预检未通过，未改动衣物。（使用替代款）下体 0123ABCD 加载超时，未能确认完整回滚，请使用穿回衣物");
    std::string tip=bank[90][lang];
    REQUIRE(msg.size()>=tip.size() && msg.compare(msg.size()-tip.size(),tip.size(),tip)==0);
    REQUIRE(std::count_if(msg.begin(),msg.end(),[](unsigned char c){return (c&0xc0)!=0x80;})<=120);
    auto id=message("下体 0123ABCD 加载超时");
    REQUIRE(id.find("0123ABCD")!=std::string::npos && id.find(bank[114][lang])!=std::string::npos);
}
int main(){
    auto api=makeApi();bridge::api=&api;
    auto old=api;old.abi_minor=2;
    REQUIRE(!npaddon::buildPanel(nullptr) && !npaddon::buildPanel(&old));
    auto incomplete=api;incomplete.item_set_toggle=nullptr;
    REQUIRE(!npaddon::buildPanel(&incomplete) && rows.empty());
    std::strcpy(fakeHost+0x708748,"zh-CN");
    for(int i=0;i<9;++i){
        std::strcpy(fakeHost+0x709530,nptext::codes[i]);
        rows.clear();hasPed=false;
        REQUIRE(npaddon::buildPanel(&api));verify(i);
        verifyDictionary(i);
        REQUIRE(right(rows[3])==nptext::bank[51][i]);
        tick();verify(i);REQUIRE(right(rows[3])==nptext::bank[20][i]);
        npaddon::clearPanel();
    }
    rows.clear();REQUIRE(npaddon::buildPanel(&api));
    for(int i=0;i<9;++i){
        std::strcpy(fakeHost+0x709530,nptext::codes[i]);
        opened=false;keeping=i%2;tick();verify(i);
        opened=true;male=true;hasPed=true;tick();verify(i);
        REQUIRE(right(rows[3])==nptext::bank[24][i]);REQUIRE(rows[10].visible && !rows[14].visible);
        male=false;tick();verify(i);REQUIRE(right(rows[3])==nptext::bank[23][i]);
        REQUIRE(!rows[10].visible && rows[14].visible);
        for(int j=0;j<9;++j)REQUIRE(rows[10+j].visible==(j>=4));
        if(i==1) {
            char small[6]{};small[5]='X';rows[3].info(rows[3].user,small,5);
            REQUIRE(std::string(small)=="露" && small[5]=='X');
        }
        hasPed=false;tick();verify(i);REQUIRE(right(rows[3])==nptext::bank[20][i]);
        std::printf("PASS %s cold,live,hidden,help,dictionary,notifications\n",nptext::codes[i]);
    }
    REQUIRE(menus==10 && !took && !dressed && !switched && !notes);
    // Malformed choice falls back to the host locale. An unknown locale selects English.
    std::memset(fakeHost+0x709530,0,6);tick();verify(1);
    std::strcpy(fakeHost+0x709530,"xx-XX");tick();verify(0);
    hasPed=true;tick();
    rows[0].action(rows[0].user); REQUIRE(took==1);
    rows[1].value=1;rows[1].change(rows[1].user,1); REQUIRE(switched==1&&keeping&&rows[1].value==1);
    rows[2].action(rows[2].user); REQUIRE(dressed==1&&!keeping&&rows[1].value==0);
    auto adjust=[](int slot,int value){
        auto& entry=rows[10+slot];entry.value=value;
        REQUIRE(entry.adjust);entry.adjust(entry.user,value);
    };
    adjust(4,110);REQUIRE(writes==1 && lastPart==4 && lastValue==110);
    rows[26].action(rows[26].user);REQUIRE(resets==1 && lastPart==4);
    rows[19].action(rows[19].user);REQUIRE(saves==1);
    adjust(0,115);REQUIRE(writes==1 && notes==1); // hidden control
    ++identityOffset; // same handle and model, different identity before next refresh
    adjust(4,115);REQUIRE(writes==1 && rows[14].value==110);
    rows[19].action(rows[19].user);REQUIRE(saves==1);
    rows[1].value=1;rows[1].change(rows[1].user,1);
    REQUIRE(!keeping && !rows[1].value && switched==1);
    rows[0].action(rows[0].user);rows[2].action(rows[2].user);
    REQUIRE(took==1 && dressed==1);
    tick();safe=false;
    adjust(4,115);REQUIRE(writes==1 && rows[14].value==105);
    safe=true;opened=false;tick();
    adjust(4,110);REQUIRE(writes==1);
    npaddon::clearPanel();
    std::printf("PASS checks=%d cold=9 live=9 dictionary=143x9 controls=action,toggle,action help=v%s callbacks=mock-only\n",checks,NUDE_PLUS_VERSION);
}
