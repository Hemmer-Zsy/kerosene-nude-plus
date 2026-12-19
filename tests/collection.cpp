// Local data only. The extraction script includes the original C++ implementation.
#include <algorithm>
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using BOOL=int;
using Ped=int;
#include "types.inc"
namespace nudeplus { bool verboseLog=false; }
namespace util {void log(const char*,...) {}}
namespace vh { template<typename T,typename... Args> T invoke(uint64_t,Args...); }
constexpr uint32_t ornament=0xdead1, detail=0x560BFB65u, body=0xdead2;
bool preserveOrnament(uint32_t cat,uint32_t){return cat==ornament;}
bool checkedRead(uint64_t,size_t);
#include "edit.inc"
using Keys=std::vector<PieceKey>;
using Rows=std::vector<Worn>;
using List=std::vector<uint64_t>;
using IDs=std::vector<uint32_t>;
constexpr uint32_t base=0x44E21C90u,other=0x9D90363Bu;
uint64_t pack(uint32_t item,uint32_t variant=base){return item|(uint64_t(variant)<<32);}
PieceKey key(uint32_t item,uint32_t v=base){return {pack(item,v),0,1};}
Worn worn(uint32_t item,uint32_t v=base,uint32_t cat=body){return {item,cat,0,{},-1,v};}
struct Image {
    uint64_t head=0;
    uint32_t n=0,capacity=0,stride=8,unused[5]{};
    uint64_t entries[kMaxComponents+4]{};
};
static_assert(offsetof(Image,entries)==40);
struct State {
    List live{pack(1)};
    Image image{};
    int stage=0,reads=0,drops=0,adds=0;
    bool refuse=false,ignore=false,lose=false,extra=false,badStride=false;
    int omit=-1,wrong=-1,clone=-1,failRead=-1;
} g;
bool checkedRead(uint64_t p,size_t len){
    auto start=uintptr_t(&g.image);
    return p>=start && len<=sizeof(g.image) && p-start<=sizeof(g.image)-len;
}
namespace vh {
template<typename T,typename... Args> T invoke(uint64_t id,Args...args){
    const uint64_t a[]={uint64_t(args)...};
    if(a[0]!=19)return 0;
    if(id==kListCollection) {
        if(++g.reads==g.failRead)return 0;
        auto& img=g.image;
        img.n=img.capacity=uint32_t(g.live.size());
        img.stride=g.badStride?4:8;
        if(img.n>std::size(img.entries))return 0;
        std::copy(g.live.begin(),g.live.end(),img.entries);
        *reinterpret_cast<uint64_t*>(a[1])=uintptr_t(&img);
        return 1;
    }
    if(id==kDropCollectionItem){
        ++g.drops;
        if(g.refuse)return 0;
        if(!g.ignore)g.live.erase(std::remove_if(g.live.begin(),g.live.end(),[&](uint64_t x){return uint32_t(x)==a[1];}),g.live.end());
        return 1;
    }
    return 0;
}
}
void __fastcall insert(const uint32_t* ref,uint32_t,uint32_t,uint32_t) {
    int i=g.adds++;
    if(i==g.omit)return;
    if(g.lose)g.live.erase(g.live.begin());
    auto value=pack(ref[0],i==g.wrong?other:ref[1]);
    if(std::find(g.live.begin(),g.live.end(),value)==g.live.end())g.live.push_back(value);
    if(i==g.clone)g.live.push_back(value);
    if(g.extra)g.live.push_back(pack(123456));
}
bool canWear(std::string*){return true;}
int pieceLoaded(const PieceKey&){return 1;}
bool objects(const Ped&,uint64_t*,uint64_t*,std::string*){return true;}
int guardedBatch(const Ped*,uint64_t,uint64_t,const PieceKey* items,size_t count,int* stage,uint32_t*,const CollectionEdit* edit){
    if(!edit)return 0;
    const auto ok=editCollection(19,insert,items,count,*edit,stage);
    g.stage=*stage;
    return ok?1:0;
}
#include "batch.inc"
Keys keys(int n){Keys out;for(int i=0;i<n;++i)out.push_back(key(100+i));return out;}
int tests=0,failures=0;
void check(const char* name,bool success,int expected,Keys add={key(2)},IDs drop={},Rows before={worn(1)},
           bool restoring=true,uint32_t mask=0,bool direct=false,int expectedDrops=-1){
    int status;
    if(direct){
        uint64_t scratch[kMaxComponents*2]{};
        const CollectionEdit edit{drop.data(),drop.size(),mask,before.data(),before.size(),scratch,restoring};
        status=editCollection(19,insert,add.data(),add.size(),edit,&g.stage);
    } else status=detailBatch(0,add,nullptr,restoring,drop,mask,&before);
    bool ok=bool(status)==success && g.stage==expected && (expectedDrops<0||g.drops==expectedDrops);
    if(ok && success){
        for(size_t i=0;i<add.size();++i)if(int(i)!=g.omit && std::count(g.live.begin(),g.live.end(),add[i].lo)!=1)ok=false;
        for(uint32_t id:drop)for(auto x:g.live)if(uint32_t(x)==id)ok=false;
    }
    ++tests;
    failures+=!ok;
    std::printf("%s %-29s ok=%d stage=%d calls=%d/%d reads=%d n=%zu\n",ok?"PASS":"FAIL",name,status,g.stage,g.adds,g.drops,g.reads,g.live.size());
    g={};
}
int main(){
    check("retained-exact",true,14);
    check("retained-omitted",false,14,{key(2)},{},{worn(99)});
    check("retained-wrong-variant",false,14,{key(2)},{},{worn(1,other)});
    Worn saved=worn(1,0);saved.keyAt=0;saved.key=key(1,other);
    check("retained-keyAt-mismatch",false,14,{key(2)},{},{saved});
    saved.recordVariant=base;
    check("record-overrides-keyAt",true,14,{key(2)},{},{saved});
    check("retained-unknown-present",true,14,{key(2)},{},{worn(1,0)});
    check("retained-unknown-absent",false,14,{key(2)},{},{worn(99,0)});
    check("retained-proxy-shared",true,14,{key(2)},{},{worn(1),worn(1,base,0xdeada)});
    Rows before{worn(1),worn(77,base,detail)};
    g.live.push_back(pack(77));check("remove-detail",true,14,{key(2)},{77},before,true,0,false,1);
    check("omitted-streamed-detail",true,14,{key(2)},{77},before,true,0,false,0);
    g.live.push_back(pack(77,other));check("drop-wrong-variant",false,12,{key(2)},{77},before,true,0,false,0);
    g.live.push_back(pack(77));g.live.push_back(pack(77,other));check("drop-shared-variants",false,12,{key(2)},{77},before,true,0,false,0);
    g.live.push_back(pack(77));g.live.push_back(pack(77));check("drop-duplicate-reference",false,12,{key(2)},{77},before,true,0,false,0);
    check("drop-unverified",false,0,{key(2)},{77},{worn(77,0,detail)});
    check("drop-not-detail",false,0,{key(2)},{1});
    check("drop-key-overlap",false,0,{key(77)},{77},before);
    check("drop-duplicate",false,0,{key(2)},{77,77},before);
    check("drop-with-no-source",false,0,{key(2)},{77},{});
    g.live.push_back(pack(77));g.refuse=true;check("drop-refused",false,7,{key(2)},{77},before);
    g.live.push_back(pack(77));g.ignore=true;check("drop-did-not-stick",false,9,{key(2)},{77},before);
    check("copy-missing-ornament",true,14,{key(2)},{},{worn(1),worn(7,base,ornament)});
    g.live.push_back(pack(7,other));check("reject-ornament-variant",false,12,{key(2)},{},{worn(7,base,ornament)});
    check("reject-ambiguous-ornament",false,12,{key(2)},{},{worn(7,base,ornament),worn(7,base,ornament)});
    g.badStride=true;check("wrong-array-stride",false,6);
    g.failRead=2;check("final-read-failed",false,8);
    g.wrong=0;check("incoming-wrong-variant",false,10);
    g.clone=0;check("incoming-duplicate",false,10);
    g.lose=true;check("retained-lost",false,11);
    g.extra=true;check("unplanned-add",false,13);
    for(int n:{31,32,33,63,64}) {
        check(("restore-"+std::to_string(n)).c_str(),true,14,keys(n));
        g.omit=n-1;check(("missing-last-"+std::to_string(n)).c_str(),false,10,keys(n));
    }
    check("restore-65",false,0,keys(65));
    check("restore-zero-pack",false,0,{key(2,0)});
    check("restore-duplicate-item",false,0,{key(2),key(2,other)});
    check("restore-mask-refused",false,0,keys(32),{},{worn(1)},true,1u<<31);
    check("strip-7",true,13,keys(7),{},{worn(1)},false);
    check("strip-8",false,0,keys(8),{},{worn(1)},false);
    g.omit=6;check("strip-optional-missing",true,13,keys(7),{},{worn(1)},false,1u<<6);
    g.wrong=6;check("strip-optional-wrong",false,10,keys(7),{},{worn(1)},false,1u<<6);
    g.omit=31;check("direct-mask-bit31",true,13,keys(32),{},{worn(1)},false,1u<<31,true);
    g.omit=32;check("direct-no-wrap-to-bit0",false,10,keys(33),{},{worn(1)},false,1,true);
    g.omit=63;check("direct-no-wrap-to-bit31",false,10,keys(64),{},{worn(1)},false,1u<<31,true);
    for(int n:{64,65}) {
        IDs drop;Rows prior{worn(1)};
        for(int i=0;i<n;++i){drop.push_back(500+i);prior.push_back(worn(500+i,base,detail));g.live.push_back(pack(500+i));}
        check(("remove-"+std::to_string(n)).c_str(),n==64,n==64?14:0,keys(64),drop,prior,true,0,false,n==64?64:0);
    }
    for(int n:{511,512,513}){
        for(int i=1;i<n;++i)g.live.push_back(pack(1000+i));
        check(("initial-size-"+std::to_string(n)).c_str(),n==511,n==511?14:n==512?8:6);
    }
    std::printf("RESULT tests=%d passed=%d failed=%d\n",tests,tests-failures,failures);
    return failures?1:0;
}
