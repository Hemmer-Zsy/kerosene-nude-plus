// White-box tests of the production wardrobe return path. No game/host dependency.
#include "nudeplus.h"
#include <algorithm>
#include <functional>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <tuple>
namespace sim {void advance(int);}
#ifdef WAIT
#undef WAIT
#endif
#define WAIT(ms) sim::advance(ms)
#include "actual.inc"
#undef WAIT

namespace sim {
using namespace nudeplus;
using Row=metaped::Worn;
using Rows=std::vector<Row>;
using Key=metaped::PieceKey;
using Pieces=std::vector<SavedPiece>;
int checks=0, tests=0, failures=0;
#define CHECK(e) do{++checks; if(!(e))throw std::runtime_error(std::to_string(__LINE__)+" " #e);}while(false)
constexpr Ped A{1,1},B{1,2},C{2,1};
constexpr uint32_t basePack=0x44E21C90u,otherPack=0x339EBDBAu,thirdPack=0xC152FDC0u;
constexpr uint32_t hatCat=0x9925C067u, watchCat=0x7FE84E9Eu,bandCat=0x192E2C0Bu,
    armourCat=0xF8BB65BEu,proxyCat=0x67C09EC8u,detailCat=0x560BFB65u;
uint64_t keyOf(uint32_t item,uint32_t pack){return (uint64_t(pack)<<32)|item;}
Row row(uint32_t cat,uint32_t item,uint32_t pack=basePack){
    Row r{}; r.cat=cat;r.item=item;r.key.lo=keyOf(item,pack);r.key.hi=0xff0f0401;
    r.key.gender=0;r.keyAt=0;r.recordVariant=pack;r.def=1234567+item;return r;
}
SavedPiece save(const Row& w){return {w.item,w.key,true,true,w.cat};}
const auto head=row(0x378AD10C,1),body=row(0x3817131D,2),skin=row(0x2B7F9BC8,3),
    hat=row(hatCat,4), watch=row(watchCat,5,otherPack), native=row(0x0458B227,6,otherPack),
    added=row(detailCat,7,thirdPack), extra=row(0x2A7A13A4,8), coat=row(armourCat,9,otherPack),
    proxy=row(proxyCat,9,otherPack), belt=row(0x2BBA24D3,10),
    gear=row(bandCat,0x3D0A4E70u,otherPack),bracelet=row(bandCat,11);
const Rows stripped{head,body,skin,hat,native,added},dressed{head,body,skin,hat,native,coat};
const Pieces exact{save(coat)};
// Independent oracle for the fixture, ignoring streamer fields and row order.
auto signature(const Rows& rows){
    std::vector<std::tuple<uint32_t,uint32_t,uint32_t>> s;
    for(const auto& r:rows)s.emplace_back(r.cat,r.item,r.recordVariant?r.recordVariant:(r.keyAt>=0?uint32_t(r.key.lo>>32):0));
    std::sort(s.begin(),s.end());return s;
}
bool equalRows(const Rows& a,const Rows& b){return signature(a)==signature(b);}
struct Actor {
    Rows live,kit;
    std::vector<uint64_t> submitted;
    std::vector<uint32_t> removed;
    std::vector<uint32_t> categories;
    uint64_t model=77,object=1234;
    int retains=0,attempts=0,commits=0,reads=0,restores=0,keepWrites=0,settleCalls=0;
    std::vector<int> responses{1};
    bool present=true,readable=true,allowed=true,canRetain=true,keep=false,settled=true,apply=true;
};
std::map<std::pair<uint64_t,uint64_t>,Actor> actors;
Actor& get(Ped p=A){return actors.at({p.a,p.b});}
PedState& state(Ped p=A){return g_states.at({p.a,p.b});}
Ped player;
double clock;
int tick;
bool scene;
std::string logLine;
std::function<void(int)> onFrame;
void advance(int ms){
    CHECK(ms==0);CHECK(tick<100);++tick;clock+=0.25;if(onFrame)onFrame(tick);
}
void setup(Ped p=A,const Rows& live=stripped,const Rows& target=dressed,
           const Rows& own={added},const Pieces& pieces=exact){
    auto& a=actors[{p.a,p.b}];a=Actor{};a.live=live;a.object=1000+p.a*100+p.b;
    auto& s=g_states[{p.a,p.b}];s=PedState{};s.ped=p;s.model=a.model;
    s.identity=fingerprint(p,a.live,nullptr);s.wasPlayer=p==player;s.ownerToken=a.object;
    s.added=own;s.original=target;s.lastVerified=live;s.savedClothes=pieces;s.bare=true;
    g_profiles[s.identity]=Profile{1,2,3};
}
void reset(){
    actors.clear();g_states.clear();g_profiles.clear();player=A;
    clock=0;tick=0;scene=true;enabled=true;logLine.clear();onFrame={};setup();
}
template<class F> void run(const char* test,F f){
    reset();++tests;
    try{f();std::printf("PASS %02d %s\n",tests,test);}
    catch(const std::exception& e){++failures;std::printf("FAIL %02d %s [%s] %s\n",tests,test,e.what(),logLine.c_str());}
}
struct Outcome {bool success,sent;};
Outcome attempt(Ped p=A,bool rollback=false){
    // Immutable input copies make reentrancy tests safe if WAIT discards the state.
    auto s=state(p);
    bool sent=true;
    bool ok=publishReturn(p,s.identity,s.lastVerified,s.original,s.added,s.savedClothes,rollback,sent);
    return {ok,sent};
}
void rejected(Ped p=A){
    auto pre=get(p).live;
    auto result=attempt(p);
    CHECK(!result.success&&!result.sent);CHECK(get(p).attempts==0);
    CHECK(equalRows(get(p).live,pre));CHECK(stateOf(p)||get(p).model!=state(p).model);
}
void committed(Ped p=A,bool rollback=false){
    auto result=attempt(p,rollback);
    CHECK(result.success&&result.sent);CHECK(get(p).commits==1);
    CHECK(equalRows(get(p).live,state(p).original));
}
bool logged(const char* s){return logLine.find(s)!=std::string::npos;}
}
namespace game {
Ped me(){return sim::player;}
uint64_t modelOf(const Entity& p){return sim::get(p).model;}
bool exists(const Entity& p){return sim::get(p).present;}
}
namespace util {
std::string fmt(const char* format,...){
    char text[1024];va_list ap;va_start(ap,format);std::vsnprintf(text,sizeof(text),format,ap);va_end(ap);return text;
}
int Ini::geti(const std::string&,int def) const {return def;}
void log(const char* fmt,...){
    char text[1024];va_list ap;va_start(ap,fmt);std::vsnprintf(text,sizeof(text),fmt,ap);va_end(ap);sim::logLine=text;
}
double now(){return sim::clock;}
}
namespace wardrobe {
bool keeping(const Ped& p){return sim::get(p).keep;}
void setKeeping(const Ped& p,bool v){auto& a=sim::get(p);a.keep=v;++a.keepWrites;}
bool buildKey(const Ped&,uint32_t,metaped::PieceKey*,uint32_t){return false;}
bool retainOriginalKit(const Ped& p,const std::vector<metaped::Worn>& v,std::string*){
    auto& a=sim::get(p);++a.retains;a.kit=v;return a.canRetain;
}
}
namespace bodyshape {
void sizeRestore(const Ped& p){++sim::get(p).restores;}
}
namespace nudeplus {
bool enabled=true;
bool safeScene(){return sim::scene;}
bool eligible(const Ped& p,std::string*){return sim::get(p).allowed;}
bool settlePending(const Ped& p,PedState&){auto& a=sim::get(p);++a.settleCalls;return a.settled;}
Result finish(bool,Result r,const std::string&){return r;}
}
namespace metaped {
uint64_t pedObject(const Ped& p){return sim::get(p).object;}
bool read(const Ped& p,std::vector<uint32_t>* out,std::string*){
    out->clear();for(auto& w:sim::get(p).live)out->push_back(w.cat);
    return true;
}
bool remove(const Ped& p,const std::vector<uint32_t>& cats,std::string*){
    sim::get(p).categories=cats;return true;
}
bool removeItem(const Ped& p,uint32_t item,std::string*){
    sim::get(p).removed.push_back(item);return true;
}
bool worn(const Ped& p,std::vector<Worn>* rows,std::string*){
    auto& a=sim::get(p);++a.reads;if(!a.readable)return false;
    *rows=a.live;return true;
}
bool pieceKey(const Ped&,uint32_t,PieceKey*,std::string*,uint32_t){return false;}
int detailBatch(const Ped& p,const std::vector<PieceKey>& keys,std::string*,bool restoring,
                const std::vector<uint32_t>& drops,uint32_t mask,const std::vector<Worn>* base){
    using namespace sim;
    auto& a=get(p);
    CHECK(restoring&&mask==0&&base&&equalRows(*base,a.live));
    CHECK(a.retains==1&&!a.responses.empty());CHECK(!keys.empty()||!drops.empty());
    CHECK(keys.size()<=64&&drops.size()<=64);
    const auto rc=a.responses[std::min(size_t(a.attempts),a.responses.size()-1)];
    ++a.attempts;
    if(rc!=1&&rc!=-2)return rc;
    CHECK(++a.commits==1);a.removed=drops;
    auto clone=a.live;
    for(auto id:drops){
        CHECK(id!=0);
        auto it=std::find_if(clone.begin(),clone.end(),[=](const auto& w){return w.item==id;});
        CHECK(it!=clone.end()&&detailCategory(it->cat));clone.erase(it);
        CHECK(std::none_of(clone.begin(),clone.end(),[=](const auto& w){return w.item==id;}));
    }
    for(auto key:keys){
        auto item=uint32_t(key.lo),pack=uint32_t(key.lo>>32);CHECK(item&&pack);
        CHECK(std::none_of(clone.begin(),clone.end(),[=](const auto& w){return w.item==item;}));
        a.submitted.push_back(key.lo);size_t before=clone.size();
        // Model one exact collection reference yielding all matching target records.
        for(auto x:a.kit)if(x.item==item&&(x.recordVariant?x.recordVariant:uint32_t(x.key.lo>>32))==pack)clone.push_back(x);
        CHECK(before<clone.size());
    }
    if(a.apply)a.live=clone;
    return rc;
}
}

namespace sim {
// Derive category IDs from the expected names independently of production tables.
uint32_t category(const std::string& name){
    uint32_t h=0;
    for(unsigned char c:name){h+=c;h+=h<<10;h^=h>>6;}
    h+=h<<3;h^=h>>11;h+=h<<15;return h;
}
void boundaryTests(){
    using namespace metaped;
    using Cats=std::vector<uint32_t>;
    const auto upper=category("bodyuppers"),lower=category("bodylowers");
    const auto shirt=category("shirts"),vest=category("vests"),beltSlot=category("beltattachments");
    run("head, face and jewelry survive in standard, alt and proxy categories",[&]{
        CHECK(category("hats")==hatCat);
        for(std::string prefix:{"","alt","proxy"}){
            for(auto name:{"hats","helmets","masks","shades","goggles","headphones","haircaps",
                            "hairaccessories","bandanas","necklaces","watches","anklets","rings",
                            "bracelets","braceletleft","braceletright","piercings"}){
                auto id=category(prefix+name);
                CHECK(preserveOrnament(id,11));
                CHECK(plan({upper,lower,id}).requested.empty());
            }
            CHECK(plan({upper,lower,category(prefix+"fingernails")}).requested.empty());
        }
    });
    run("gear and clothing removed once with both body layers",[&]{
        for(std::string prefix:{"","alt","proxy"}){
            for(auto name:{"belts","beltbuckles","beltattachments","holsterswaist","holstersshoulder",
                           "holstersleg","armorloadout","armortorso","armorarm","armorleg","badges",
                           "vests","gilets","backpacks","handbags","neckwear","suspenders","fullbody",
                           "basetops","basebottoms","shoes","shirts","pants"}){
                auto id=category(prefix+name);
                CHECK(!preserveOrnament(id,11));
                auto p=plan({upper,lower,id,id});
                CHECK(p.base && p.requested==Cats{id} && p.leftOn.empty());
            }
        }
    });
    run("base garments cannot establish body presence, combinations of actual layers can",[&]{
        const Cats base{category("basetops"),category("basebottoms")};
        auto p=plan(base);CHECK(!p.base && !p.bodyAssumed && p.leftOn==base && p.requested.empty());
        p=plan(base,true);CHECK(!p.base && p.bodyAssumed && p.requested==base);
        for(std::string top:{"","alt","proxy"})for(std::string bottom:{"","alt","proxy"})
            CHECK(hasBody({category(top+"bodyuppers"),category(bottom+"bodylowers")}));
    });
    run("outer armor needs coverage if body layers are missing",[&]{
        auto p=plan({upper,vest,beltSlot});
        CHECK(p.requested==Cats{beltSlot} && p.leftOn==Cats{vest});
        p=plan({shirt,vest,beltSlot});CHECK(p.requested==Cats({vest,beltSlot}) && p.leftOn==Cats{shirt});
        auto suit=category("proxyfullbody"),arm=category("altarmorarm");
        p=plan({suit,arm});CHECK(p.requested==Cats{arm} && p.leftOn==Cats{suit});
    });
    run("mixed wrist slot removes only equipment, even with repeated rows",[&]{
        auto& a=get();a.live={gear,bracelet,gear,hat,belt};
        StripResult p;CHECK(readPlan(A,false,&p) && a.reads==1);
        CHECK(p.requested==Cats({belt.cat,gear.cat}));
        CHECK(removeBulk(A,p.requested));
        CHECK(a.removed==Cats{gear.item} && a.categories==Cats{belt.cat});
        CHECK(preserveOrnament(bracelet.cat,bracelet.item) && !preserveOrnament(gear.cat,gear.item));
        CHECK(!preserveOrnament(category("altanklets"),0x71FA0D78u));
        CHECK(!preserveOrnament(category("proxywraps"),0x4199C4E1u));
    });
    run("protected shared ID and unreadable mixed slot both block removal",[&]{
        auto& a=get();a.live={gear,row(hatCat,gear.item),belt};
        StripResult p;CHECK(readPlan(A,false,&p) && !removeBulk(A,p.requested));
        a.readable=false;
        CHECK(!removeBulk(A,p.requested) && !readPlan(A,false,&p));
        CHECK(a.removed.empty() && a.categories.empty());
    });
    run("unmixed keep check uses only categories",[&]{
        auto& a=get();a.live={hat,watch,belt};
        StripResult p;CHECK(readPlan(A,false,&p) && a.reads==0);
        CHECK(p.requested==Cats{belt.cat});
    });
}
void planTests(){
    run("empty live or empty target rejected",[]{
        RestoreDelta plan;CHECK(!planReturn({},dressed,{added},exact,plan));
        CHECK(!planReturn(stripped,{},{added},exact,plan));
    });
    run("one non-Base clothing item, remove only owned detail",[]{
        RestoreDelta plan;CHECK(planReturn(stripped,dressed,{added},exact,plan));
        CHECK(plan.put.size()==1&&plan.put[0].lo==coat.key.lo);
        CHECK(plan.drop.size()==1&&plan.drop[0]==added.item);
    });
    run("proxy rows share one reference, two packs on distinct items",[]{
        auto target=dressed;target.push_back(proxy);target.push_back(belt);
        setup(A,stripped,target,{added},{save(coat),save(proxy),save(belt)});
        committed();CHECK(get().submitted==std::vector<uint64_t>({coat.key.lo,belt.key.lo}));
        CHECK(get().removed==std::vector<uint32_t>{added.item});
    });
    run("one item with two target packs rejected",[]{
        auto r=row(proxyCat,coat.item,thirdPack);state().original.push_back(r);
        state().savedClothes.push_back(save(r));rejected();
    });
    run("target reuses item already present in different slot",[]{
        auto rows=stripped;rows.push_back(proxy);setup(A,rows);rejected();
    });
    run("shared drop item in two live slots rejected",[]{
        auto rows=stripped;auto r=row(extra.cat,added.item,thirdPack);rows.push_back(r);
        setup(A,rows,dressed,{added,r});rejected();
    });
    run("shared item present both in target and owned removal",[]{
        auto t=dressed;auto r=row(0xF9C3EB12u,added.item);t.push_back(r);setup(A,stripped,t);rejected();
    });
    run("same item changed variant while live",[]{
        auto rows=stripped;rows.back()=row(added.cat,added.item,basePack);setup(A,rows);rejected();
    });
    run("foreign extra detail rejected",[]{
        auto rows=stripped;rows.push_back(extra);setup(A,rows);rejected();CHECK(get().retains==0);
    });
    run("foreign clothing cannot be dropped even if listed as added",[]{
        auto rows=stripped;rows.push_back(belt);setup(A,rows,dressed,{added,belt});rejected();
    });
    run("occupied original clothing slot is not replaced",[]{
        auto rows=stripped;rows.push_back(row(coat.cat,33));setup(A,rows);rejected();
    });
    run("missing saved clothing credentials",[]{state().savedClothes.clear();rejected();});
    run("saved item with wrong category",[]{state().savedClothes[0].cat=proxyCat;rejected();});
    run("claimed exact clothing with wrong pack",[]{state().savedClothes[0].key.lo=keyOf(coat.item,basePack);rejected();});
    run("inexact saved item rejected",[]{state().savedClothes[0].exact=false;rejected();});
    run("trusted recordVariant without streamer key",[]{
        auto target=dressed;target.back().keyAt=-1;target.back().key={};
        metaped::StripResult spec;spec.requested.push_back(coat.cat);Pieces pieces;
        CHECK(captureClothes(A,target,spec,pieces));
        CHECK(pieces.size()==1&&pieces[0].exact&&!pieces[0].haveKey&&pieces[0].key.lo==coat.key.lo);
        setup(A,stripped,target,{added},pieces);committed();CHECK(get().submitted[0]==coat.key.lo);
    });
    run("record variant overrides stale Base key",[]{
        auto target=dressed;target.back().key.lo=keyOf(coat.item,basePack);
        metaped::StripResult spec;spec.requested.push_back(coat.cat);Pieces pieces;
        CHECK(captureClothes(A,target,spec,pieces));
        CHECK(pieces.size()==1&&pieces[0].key.lo==coat.key.lo&&!pieces[0].haveKey);
        setup(A,stripped,target,{added},pieces);committed();
    });
    run("unknown clothing pack rejected before capture and return",[]{
        auto target=dressed;target.back().keyAt=-1;target.back().recordVariant=0;
        metaped::StripResult spec;spec.requested.push_back(coat.cat);Pieces pieces;
        CHECK(!captureClothes(A,target,spec,pieces));setup(A,stripped,target);rejected();
    });
    run("unknown detail variant cannot authorize removal",[]{
        auto rows=stripped;rows.back().keyAt=-1;rows.back().recordVariant=0;
        setup(A,rows,dressed,{rows.back()});rejected();
    });
    run("zero detail item cannot authorize removal",[]{
        auto rows=stripped;rows.back()=row(added.cat,0);
        setup(A,rows,dressed,{rows.back()});rejected();
    });
    run("missing native detail, hat and clothing restored together",[]{
        setup(A,{head,body,skin,added});committed();
        CHECK(get().submitted==std::vector<uint64_t>({hat.key.lo,native.key.lo,coat.key.lo}));
    });
    run("already absent addition is not dropped",[]{
        auto rows=stripped;rows.pop_back();setup(A,rows);committed();CHECK(get().removed.empty());
    });
    run("identical rows in different order, recreated definition pointers",[]{
        auto rows=dressed;std::reverse(rows.begin(),rows.end());for(auto& w:rows)w.def+=1234;
        setup(A,rows);auto r=attempt();CHECK(r.success&&!r.sent);
        CHECK(get().attempts==0&&get().retains==0&&get().reads==3&&tick==2);
    });
    run("unchanged shared item rows require no edit",[]{
        auto rows=dressed;rows.push_back(proxy);setup(A,rows,rows);auto r=attempt();
        CHECK(r.success&&!r.sent&&get().attempts==0);
    });
    run("put exactly 64 accepted, 65 rejected",[]{
        Rows target{head};Pieces pcs;
        for(unsigned i=0;i<65;i++){
            auto r=row(armourCat,100+i);target.push_back(r);pcs.push_back(save(r));
            if(i>=63){RestoreDelta d;CHECK(planReturn({head},target,{},pcs,d)==(i==63));}
        }
    });
    run("drop exactly 64 accepted, 65 rejected",[]{
        Rows rows{head},own;
        for(unsigned i=0;i<65;i++){
            auto r=row(detailCat,100+i);rows.push_back(r);own.push_back(r);
            if(i>=63){RestoreDelta d;CHECK(planReturn(rows,{head},own,{},d)==(i==63));}
        }
    });
}
void publicationTests(){
    run("normal submission, two exact frames required",[]{
        committed();CHECK(get().attempts==1&&get().reads==3&&tick==2);
        CHECK(logged("submit=1")&&logged("partial=0 unread=0 exact=2"));
    });
    run("rc 0 is precommit failure, do not retry",[]{
        get().responses={0,1};auto r=attempt();CHECK(!r.success&&!r.sent);
        CHECK(get().attempts==1&&get().commits==0&&tick==0&&equalRows(get().live,stripped));
    });
    run("rc -1 is precommit failure, no submission",[]{
        get().responses={-1,1};auto r=attempt();CHECK(!r.success&&!r.sent);
        CHECK(get().attempts==1&&get().commits==0&&tick==0);
    });
    run("rc busy busy success revalidates each attempt",[]{
        get().responses={2,2,1};committed();
        CHECK(get().attempts==3&&get().reads==5&&get().retains==1&&tick==4);
    });
    run("rc busy bounded by one second",[]{
        get().responses={2};auto r=attempt();CHECK(!r.success&&!r.sent);
        CHECK(get().attempts==5&&get().commits==0&&clock==1.0);
    });
    run("rc -2 consumed, two exact frames, no retry",[]{
        get().responses={-2,1};committed();CHECK(get().attempts==1&&tick==2);
    });
    run("rc -2 timeout, no optimistic retry",[]{
        get().responses={-2,1};get().apply=false;auto r=attempt();CHECK(!r.success&&r.sent);
        CHECK(get().attempts==1&&get().commits==1&&clock==kConfirmSeconds&&logged("exact=0"));
    });
    run("previous look until frame 3, no second commit",[]{
        get().apply=false;onFrame=[](int f){if(f==3)get().live=dressed;};committed();
        CHECK(get().attempts==1&&tick==4&&logged("partial=0"));
    });
    run("one exact read followed by permanently stale rows",[]{
        onFrame=[](int f){if(f==2)get().live=stripped;};auto r=attempt();
        CHECK(!r.success&&r.sent&&get().attempts==1&&clock==kConfirmSeconds);
    });
    run("one exact read only on the last frame",[]{
        get().apply=false;onFrame=[](int f){if(f==14)get().live=dressed;};auto r=attempt();
        CHECK(!r.success&&r.sent&&logged("exact=1"));
    });
    run("unread frame resets exact counter",[]{
        onFrame=[](int f){get().readable=f!=2;};committed();
        CHECK(tick==4&&logged("partial=0 unread=1 exact=2"));
    });
    run("transient incomplete row set logged, requires two new exact reads",[]{
        onFrame=[](int f){if(f==2)get().live.pop_back();if(f==3)get().live=dressed;};committed();
        CHECK(tick==4&&logged("partial=1 unread=0 exact=2"));
    });
    run("missing native detail in returned rows is not success",[]{
        onFrame=[](int f){if(f==1)get().live.erase(get().live.begin()+4);};auto r=attempt();
        CHECK(!r.success&&r.sent&&logged("partial=14")&&get().attempts==1);
    });
    run("returned Base instead of original non-Base rejected",[]{
        onFrame=[](int f){if(f==1)get().live.back()=row(armourCat,coat.item);};auto r=attempt();
        CHECK(!r.success&&r.sent&&logged("exact=0"));
    });
    run("precommit collection retention fails",[]{
        get().canRetain=false;rejected();CHECK(get().retains==1);
    });
    run("precommit outfit changes during busy interval",[]{
        get().responses={2,1};onFrame=[](int){get().live.push_back(watch);};
        auto r=attempt();CHECK(!r.success&&!r.sent&&get().attempts==1&&get().commits==0);
    });
    run("keeping enabled blocks return before commit",[]{get().keep=true;rejected();});
    run("rollback deliberately allowed under keep",[]{get().keep=true;committed(A,true);CHECK(logged("mode=rollback"));});
    run("rollback one newly added detail, preserve earlier owned records",[]{
        auto rows=stripped;rows.push_back(extra);setup(A,rows,stripped,{extra},{});
        committed(A,true);CHECK(get().removed==std::vector<uint32_t>{extra.item});
        CHECK(get().submitted.empty()&&get().attempts==1);
    });
    run("rollback replacement in same detail slot restores original variant",[]{
        auto rows=stripped;auto prior=row(added.cat,33,otherPack);rows.back()=prior;
        setup(A,stripped,rows,{added},{});committed(A,true);
        CHECK(get().removed==std::vector<uint32_t>{added.item});
        CHECK(get().submitted==std::vector<uint64_t>{prior.key.lo});
    });
    run("rollback cannot drop foreign detail even if keep is on",[]{
        auto rows=stripped;rows.push_back(extra);setup(A,rows);get().keep=true;
        auto r=attempt(A,true);CHECK(!r.success&&!r.sent&&get().attempts==0);
    });
    run("unchanged target still needs two independent confirmations",[]{
        setup(A,dressed);onFrame=[](int f){if(f==2)get().readable=false;};
        auto r=attempt();CHECK(!r.success&&!r.sent&&get().attempts==0&&get().retains==0);
    });
    run("holding toggled during busy interval",[]{
        get().responses={2,1};onFrame=[](int){get().keep=true;};auto r=attempt();
        CHECK(!r.success&&!r.sent&&get().attempts==1&&get().commits==0);
    });
}

void guardTests(){
    run("missing saved state",[]{
        auto s=state();g_states.clear();bool sent=true;
        CHECK(!publishReturn(A,s.identity,stripped,dressed,{added},exact,false,sent));
        CHECK(!sent&&get().attempts==0);
    });
    run("identity absent",[]{state().identity=0;rejected();});
    run("object absent",[]{get().object=0;rejected();});
    run("owner token replaced before entry",[]{++get().object;rejected();});
    run("player changed before entry",[]{player=B;rejected();});
    run("model changed before entry",[]{++get().model;rejected();});
    run("live head changed, matching forged base cannot bypass fingerprint",[]{
        get().live[0]=row(head.cat,101);state().lastVerified=get().live;rejected();
    });
    run("live skin changed, matching forged base cannot bypass fingerprint",[]{
        get().live[2]=row(skin.cat,102);state().lastVerified=get().live;rejected();
    });
    run("scene unsafe before commit",[]{scene=false;rejected();});
    run("plugin disabled before commit",[]{enabled=false;rejected();});
    run("plugin disabled during busy interval",[]{
        get().responses={2,1};onFrame=[](int){enabled=false;};auto r=attempt();
        CHECK(!r.success&&!r.sent&&get().attempts==1&&get().commits==0);
    });
    run("ineligible character",[]{get().allowed=false;rejected();});
    run("entity no longer exists",[]{get().present=false;rejected();});
    run("unreadable live outfit",[]{get().readable=false;rejected();});
    run("ped owner swapped after busy response",[]{
        get().responses={2,1};onFrame=[](int){++get().object;};
        auto r=attempt();CHECK(!r.success&&!r.sent&&get().attempts==1&&tick==1);
    });
    run("state removed while waiting for retry",[]{
        get().responses={2,1};onFrame=[](int){g_states.clear();};
        auto r=attempt();CHECK(!r.success&&!r.sent&&get().attempts==1);
    });
    run("entity disappears after commit",[]{
        onFrame=[](int){get().present=false;};auto r=attempt();CHECK(!r.success&&r.sent&&tick==1);
    });
    run("owner token changes between exact reads",[]{
        onFrame=[](int f){if(f==2)++get().object;};auto r=attempt();
        CHECK(!r.success&&r.sent&&tick==2&&get().commits==1);
    });
    run("player changed between exact reads",[]{
        onFrame=[](int f){if(f==2)player=B;};auto r=attempt();CHECK(!r.success&&r.sent&&tick==2);
    });
    run("model changed after commit",[]{
        onFrame=[](int f){if(f==1)++get().model;};auto r=attempt();
        CHECK(!r.success&&r.sent&&get().commits==1);
    });
    run("state fingerprint changed after commit",[]{
        onFrame=[](int f){if(f==1)++state().identity;};auto r=attempt();
        CHECK(!r.success&&r.sent&&get().commits==1);
    });
}
void wrapperTests(){
    run("three ped references share a model and item with distinct packs",[]{
        auto tb=dressed;tb.back()=row(coat.cat,coat.item,basePack);auto tc=dressed;tc.back()=row(coat.cat,coat.item,thirdPack);
        setup(B,stripped,tb,{added},{save(tb.back())});setup(C,stripped,tc,{added},{save(tc.back())});
        CHECK(restoreAllNow(B)==Result::Ok);CHECK(!stateOf(B)&&stateOf(A)&&stateOf(C));
        CHECK(equalRows(get(B).live,tb)&&equalRows(get(A).live,stripped)&&equalRows(get(C).live,stripped));
        CHECK(get(A).attempts==0&&get(C).attempts==0&&get(B).restores==1);
        CHECK(dressBackNow(C)==Result::Ok&&dressBackNow(A)==Result::Ok);
        CHECK(equalRows(get(C).live,tc)&&equalRows(get(A).live,dressed)&&g_states.empty());
    });
    run("original gear slot now occupied by personal jewellery",[]{
        auto target=dressed;target.push_back(gear);auto rows=stripped;rows.push_back(bracelet);
        setup(A,rows,target,{added},{save(coat),save(gear)});
        CHECK(dressBackNow(A)==Result::Partial);
        CHECK(equalRows(state().original,target)&&equalRows(get().live,rows));
        CHECK(get().attempts==0&&get().retains==0&&get().restores==0&&!state().recoveryPending);
    });
    run("new watch and different hat retained, submitted only clothes",[]{
        auto replacement=row(hatCat,991,thirdPack);get().live[3]=replacement;get().live.push_back(watch);
        auto expected=dressed;expected[3]=replacement;expected.push_back(watch);
        CHECK(dressBackNow(A)==Result::Ok);CHECK(equalRows(get().live,expected));
        CHECK(get().submitted==std::vector<uint64_t>{coat.key.lo}&&get().commits==1);
    });
    run("original ornament disappeared, restored as part of one cloned look",[]{
        get().live.erase(get().live.begin()+3);
        CHECK(dressBackNow(A)==Result::Ok);CHECK(equalRows(get().live,dressed)&&get().commits==1);
    });
    run("busy unresolved transaction preserves state",[]{
        get().settled=false;CHECK(dressBackNow(A)==Result::Busy);CHECK(canDressBack(A)&&get().attempts==0);
    });
    run("details only, no clothing, restoreAll does not remove",[]{
        state().savedClothes.clear();CHECK(restoreAllNow(A)==Result::NothingToDo);
        CHECK(get().attempts==0&&get().restores==0&&stateOf(A)&&equalRows(get().live,stripped));
    });
    run("already confirmed outfit read only, cleanup after double read",[]{
        get().live=dressed;get().keep=true;CHECK(dressBackNow(A)==Result::Ok);
        CHECK(get().attempts==0&&get().retains==0&&tick==2&&get().restores==1&&!get().keep);
        CHECK(!stateOf(A));CHECK(restoreAllNow(A)==Result::NothingToDo);
    });
    run("partial batch leaves missing native component, next request submits only missing component",[]{
        onFrame=[](int f){if(f==1)get().live.erase(get().live.begin()+4);};
        CHECK(dressBackNow(A)==Result::Partial);
        CHECK(state().recoveryPending&&canDressBack(A)&&get().restores==0);
        CHECK(get().attempts==1&&get().commits==1);
        auto& a=get();a.attempts=a.commits=a.retains=0;a.submitted.clear();a.removed.clear();
        onFrame={};
        CHECK(dressBackNow(A)==Result::Ok);
        CHECK(a.attempts==1&&a.removed.empty()&&a.submitted==std::vector<uint64_t>{native.key.lo});
        CHECK(equalRows(a.live,dressed)&&!stateOf(A));
    });
    run("return refused before submit retains untouched original and verified rows",[]{
        get().responses={0};get().live.push_back(watch);
        CHECK(dressBackNow(A)==Result::Partial);
        CHECK(canDressBack(A)&&!state().recoveryPending&&equalRows(state().lastVerified,stripped));
        CHECK(equalRows(state().original,dressed)&&get().restores==0);
    });
    run("uncertain commit, late exact appearance, second call only confirms",[]{
        get().responses={-2};get().apply=false;get().live.push_back(watch);
        auto expected=dressed;expected.push_back(watch);
        CHECK(dressBackNow(A)==Result::Partial);
        CHECK(state().recoveryPending&&state().lastVerified.empty()&&!state().bare);
        CHECK(canDressBack(A)&&get().commits==1&&get().restores==0&&equalRows(state().original,expected));
        get().live=expected;int t=tick;
        CHECK(restoreAllNow(A)==Result::Ok);
        CHECK(tick==t+2&&get().attempts==1&&get().retains==1&&get().restores==1&&!stateOf(A));
    });
    run("foreign actor appears while confirming return, no size cleanup",[]{
        onFrame=[](int f){if(f==1)++get().object;};
        CHECK(dressBackNow(A)==Result::Partial);CHECK(canDressBack(A)&&get().restores==0);
        // First call may already own a submitted request. The second call now
        // fails its owner check before changing the replacement actor's keep.
        get().keep=true;auto writes=get().keepWrites,settles=get().settleCalls;
        auto before=get().attempts;CHECK(dressBackNow(A)==Result::Failed);
        CHECK(get().keep&&get().keepWrites==writes&&get().settleCalls==settles);
        CHECK(get().attempts==before&&stateOf(A));
    });
    run("appearance change before wrapper entry, no collection",[]{
        get().keep=true;get().live.front()=row(head.cat,1001);CHECK(dressBackNow(A)==Result::Failed);
        CHECK(get().keep&&get().keepWrites==0&&get().settleCalls==0);
        CHECK(canDressBack(A)&&get().attempts==0&&get().restores==0);
    });
}
void blockedWrapper(Result expected=Result::Failed,Ped p=A){
    auto& a=get(p);a.keep=true;a.settled=false;
    auto& st=state(p);st.deferredDressUntil=23.;st.pausedBase=stripped;
    auto before=a.live;
    CHECK(dressBackNow(p)==expected);
    CHECK(a.keep&&a.keepWrites==0&&a.settleCalls==0);
    CHECK(a.attempts==0&&a.commits==0&&a.restores==0&&a.retains==0);
    CHECK(equalRows(a.live,before)&&equalRows(state(p).original,dressed));
    CHECK(state(p).deferredDressUntil==23.&&equalRows(state(p).pausedBase,stripped));
}
void entryAndProfileTests(){
    run("reused ped with matching face and new object leaves keep untouched",[]{
        ++get().object;blockedWrapper();
    });
    run("player becomes NPC before entry leaves keep untouched",[]{
        player=B;blockedWrapper();
    });
    run("NPC becomes player before entry leaves keep untouched",[]{
        setup(B);player=B;blockedWrapper(Result::Failed,B);
    });
    run("saved fingerprint missing and live unreadable, zero cannot match zero",[]{
        state().identity=0;get().readable=false;blockedWrapper();
    });
    run("live outfit unreadable leaves keep untouched",[]{get().readable=false;blockedWrapper();});
    run("despawned handle leaves keep untouched",[]{get().present=false;blockedWrapper();});
    run("different model has no dress record, no keep write",[]{
        ++get().model;blockedWrapper(Result::NothingToDo);
    });
    run("no saved clothing leaves keep and existing details untouched",[]{
        state().savedClothes.clear();blockedWrapper(Result::NothingToDo);
    });
    run("matching identity still turns off keep before handling a busy transaction",[]{
        get().keep=true;get().settled=false;CHECK(dressBackNow(A)==Result::Busy);
        CHECK(!get().keep&&get().keepWrites==1&&get().settleCalls==1);
        CHECK(get().attempts==0&&get().restores==0&&canDressBack(A));
    });
    run("matching actors retain in-memory tier, hair and trial after either return",[]{
        setup(B);auto other=stripped;other[0]=row(head.cat,120);
        auto otherTarget=dressed;otherTarget[0]=other[0];setup(C,other,otherTarget);
        const auto shared=state(A).identity,otherId=state(C).identity;
        CHECK(shared==state(B).identity&&shared!=otherId);
        setTier(A,3);setHair(A,1);g_profiles.at(shared).trial=13;
        setTier(C,2);setHair(C,3);g_profiles.at(otherId).trial=8;
        auto verify=[&]{
            CHECK(g_profiles.size()==2&&g_profiles.count(shared)==1&&g_profiles.count(otherId)==1);
            CHECK(profileTier(A)==3&&profileHair(A)==1&&profileTier(B)==3&&profileHair(B)==1);
            CHECK(profileTier(C)==2&&profileHair(C)==3);
            CHECK(profile(shared).trial==13&&profile(otherId).trial==8);
        };
        verify();CHECK(restoreAllNow(B)==Result::Ok);verify();
        CHECK(stateOf(A)&&!stateOf(B)&&stateOf(C));
        CHECK(dressBackNow(A)==Result::Ok);verify();
        CHECK(dressBackNow(C)==Result::Ok);verify();CHECK(g_states.empty());
    });
    run("read-only confirmation leaves the current profile intact",[]{
        const auto id=state().identity;get().live=dressed;
        setTier(A,3);setHair(A,1);g_profiles.at(id).trial=28;
        CHECK(dressBackNow(A)==Result::Ok);
        CHECK(get().attempts==0&&get().restores==1&&!stateOf(A));
        CHECK(profileTier(A)==3&&profileHair(A)==1&&profile(id).trial==28);
    });
}
}
int main(){
    using namespace sim;
    boundaryTests();planTests();publicationTests();guardTests();wrapperTests();entryAndProfileTests();
    std::printf("SUMMARY %d passed, %d failed, %d tests, %d checks\n",tests-failures,failures,tests,checks);
    std::puts("Coverage: production planning, publication, capture, identity, in-memory profiles and wardrobe return wrappers.");
    std::puts("Simulated: wardrobe collection service, ticks, scene, callbacks, INI fallback, pending transaction settlement.");
    std::puts("No game process, GPU frame evidence, engine atomicity or real latency measured.");
    return failures!=0;
}
