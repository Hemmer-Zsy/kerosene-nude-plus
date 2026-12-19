// Copyright (c) 2026 Hemmer-Zsy and Nude Plus contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Single-file Kerosene addon. All host offsets are for the unmodified public
// 0.14.0-alpha Windows LARP build. Never persist addresses or foreign objects.
#include "bridge.h"
#include "shape_adapter.h"
#include "wardrobe_adapter.h"
#include "panel.h"
#include "np_locale.h"
#include <intrin.h>
#include <bcrypt.h>
#include <atomic>
#include "license.inc"

namespace bridge {
HMODULE self=nullptr;
struct Site { unsigned rva; unsigned char expected[20]; };
constexpr Site sites[]={
#include "official.inc"
};
int hooks[6]{};
using Worker=void(*)(void*);
using Button=void(*)();
using Read=bool(*)(const Ped&,void*,void*);
using Pose=void(*)(uintptr_t);
Worker leadOriginal=nullptr,dressOriginal=nullptr;
Button putOriginal=nullptr;
Read readOriginal=nullptr;
Pose poseOriginal=nullptr;
std::atomic_uint posing{0};
int depth=0;
bool closing=false, resumePending=false;
unsigned retries=0;
double retryAt=0;

bool officialFile(HMODULE module){
    wchar_t path[32768]{};
    const auto n=GetModuleFileNameW(module,path,32768);
    if(!n || n>=32768)return false;
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,
                            OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(file==INVALID_HANDLE_VALUE)return false;
    LARGE_INTEGER length{};
    bool ok=GetFileSizeEx(file,&length) && length.QuadPart==7878656;
    unsigned char digest[32]{};
    BCRYPT_ALG_HANDLE alg=nullptr; BCRYPT_HASH_HANDLE hash=nullptr;
    ok=ok && BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0 &&
             BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)>=0;
    auto data=std::make_unique<unsigned char[]>(65536);
    for(DWORD left=7878656;ok && left;){
        DWORD read=0;
        ok=ReadFile(file,data.get(),std::min<DWORD>(left,65536),&read,nullptr) && read &&
           BCryptHashData(hash,data.get(),read,0)>=0;
        left-=read;
    }
    ok=ok && BCryptFinishHash(hash,digest,sizeof digest,0)>=0;
    if(hash) BCryptDestroyHash(hash);
    if(alg) BCryptCloseAlgorithmProvider(alg,0);
    CloseHandle(file);
    const unsigned char expected[]={
        0x3c,0xc1,0x4d,0x1f,0xa2,0x23,0xce,0xa1,0x74,0x2c,0x6f,0x8a,0x2b,0xbf,0x14,0x26,
        0x3f,0xba,0xec,0xf8,0xa3,0xd9,0xfa,0x58,0x03,0xc1,0x7a,0xd8,0x07,0x62,0xd7,0x0d};
    return ok && !memcmp(digest,expected,32);
}
bool validate(){
    HMODULE h=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(api->post_job),&h) || !h || h==self)return false;
    host=uintptr_t(h);
    auto dos=at<const IMAGE_DOS_HEADER*>(0);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<64 || dos->e_lfanew>4096)return false;
    auto pe=at<const IMAGE_NT_HEADERS64*>(dos->e_lfanew);
    if(pe->Signature!=IMAGE_NT_SIGNATURE || pe->FileHeader.TimeDateStamp!=0x10e5f139 ||
       pe->OptionalHeader.SizeOfImage!=0x7ae000 || !officialFile(h))return false;
    for(const auto& s:sites)if(memcmp(at<const void*>(s.rva),s.expected,sizeof s.expected)){
        util::log("Unsupported host site %X",s.rva);return false;
    }
    return true;
}
static_assert(sizeof(Ped)==16 && sizeof(void*)==8);
template<class T> T loadField(const void* p,size_t off){
    T out{};
    memcpy(&out,static_cast<const unsigned char*>(p)+off,sizeof out);
    return out;
}
unsigned char* state(const Ped& p){
    if(!host || !game::isPed(p))return nullptr;
    auto s=at<unsigned char*(*)(const Ped&)>(0x31fdd0)(p);
    return s && loadField<Ped>(s,0)==p && loadField<uint64_t>(s,16)==game::modelOf(p)?s:nullptr;
}
}
namespace wearlook {
bool active(){return !bridge::host || bridge::at<bool(*)()>(0x365fd0)();}
bool lookOn(const Ped& p){return !bridge::host || bridge::at<bool(*)(const Ped&)>(0x36fea0)(p);}
}
namespace failsafe {
void beforeChange(const char* what){if(bridge::host)bridge::at<void(*)(const char*)>(0xbae30)(what);}
}
namespace wardrobe {
bool keeping(const Ped& p){
    using namespace bridge;
    if(!live || !p.valid())return false;
    if(p==game::me())return playerKeeping();
    auto s=state(p); return s && s[0x50]==1;
}
void setKeeping(const Ped& p,bool on){
    using namespace bridge;
    if(!host || !p.valid())return;
    if(p==game::me()){
        if(!on && *at<const unsigned char*>(0x76ff47)==1)
            at<void(*)(const char*)>(0x307990)(nptext::L("全裸优化"));
        return;
    }
    auto s=state(p); if(!s || s[0x50]>1)return;
    if(!on)s[0x50]=0;
    if(!on && p==loadField<Ped>(at<const void*>(0x7701a0),0))*at<unsigned char*>(0x77019b)=0;
}
}

namespace bridge {
void clearState();
// The Wardrobe and Live/Self pages bind to the very same byte. Their
// callback handles support checks, timers and the initial queued operation.
bool playerKeeping(){
    return host && *at<const unsigned char*>(0x76ff47)==1;
}
void playerTake(){
    if(live && !closing)at<Button>(0x3225b0)();
}
void playerSetKeeping(bool on){
    if(!live || closing)return;
    auto* keep=at<unsigned char*>(0x76ff47);
    if(*keep>1 || bool(*keep)==on)return;
    *keep=static_cast<unsigned char>(on);
    at<Button>(0x3083d0)();
}
struct Active {
    Active(){++depth;}
    ~Active(){if(!--depth && closing)clearState();}
};
// Keep both vanilla workers in charge of snapshots, persisted story clothes,
// costume bookkeeping and UI. Only replace their actual strip operation.
// Original 0.14 Release ABI passes a hidden result pointer in RCX. The caller
// destroys it, so even vector storage is allocated by the host's own assign().
using Strip=metaped::StripResult;
using StripWorker=Strip*(*)(Strip*,const Ped&,bool);
StripWorker stripOriginal=nullptr;
static_assert(sizeof(Strip)==160 && offsetof(Strip,seen)==8 && offsetof(Strip,why)==128);
using Cats=std::vector<uint32_t>;
static_assert(sizeof(Cats)==24 && sizeof(std::string)==32);
static void publish(Cats& dest,const Cats& src){
    if(!src.empty())at<void(*)(Cats*,const uint32_t*,size_t)>(0xb7d70)(&dest,src.data(),src.size());
}
static void publishWhy(std::string& dest,const char* text){
    at<std::string*(*)(std::string*,const char*,size_t)>(0x1e710)(&dest,text,strlen(text));
}
__declspec(noinline) Strip* stripWorker(Strip* out,const Ped& who,bool story){
    auto caller=uintptr_t(_ReturnAddress())-host;
    if(!live || (caller!=0x2e5691 && caller!=0x321dfd))return stripOriginal(out,who,story);
    Active guard;
    new(out) Strip();
    const Ped p=who;
    const bool lead=caller==0x2e5691;
    if(!game::isPed(p) || (lead && game::me()!=p)){
        publishWhy(out->why,nptext::L("目标已变化"));return out;
    }
    const bool automatic=wardrobe::keeping(p);
    const std::string label=p==game::me()?"当前人物":"目标人物";
    if(!nudeplus::prepare(p,label,automatic)){
        if(automatic && !nudeplus::eligible(p))wardrobe::setKeeping(p,false);
        publishWhy(out->why,nptext::L("当前场景不可用"));return out;
    }
    auto r=nudeplus::stripPrepared(p,wardrobe::isStoryCharacter(p));
    const bool ok=nudeplus::finishStrip(p,label,r);
    out->ok=ok;out->base=r.base;out->baseKept=r.baseKept;out->bodyAssumed=r.bodyAssumed;
    publish(out->seen,r.seen);
    publish(out->requested,r.requested);
    publish(out->removed,r.removed);
    publish(out->leftOn,r.leftOn);
    // A failed commit belongs to the protected recovery record. Never ask the
    // story engine to do a blind second removal if the first batch rolled back.
    if(!ok)publishWhy(out->why,nptext::L("衣物或身体层校验失败"));
    util::log("Nude Plus route=%s keep=%d ok=%d removed=%zu remaining=%zu",lead?"player":"live",int(automatic),int(ok),r.removed.size(),r.leftOn.size());
    return out;
}
void leadWorker(void* captured){
    if(!live)return leadOriginal(captured);
    const Ped p=loadField<Ped>(captured,0);
    if(game::me()!=p || !game::isPed(p) || game::modelOf(p)!=loadField<uint64_t>(captured,16)){
        util::notify("人物已切换，取消本次操作"); return;
    }
    if(wearlook::lookOn(p) || !nudeplus::safeScene()){
        util::notify("请先返回可自由活动的原外观");return;
    }
    leadOriginal(captured);
}
// A detail-only edit is not a saved outfit. Never run a live cleanup before
// delegating a vanilla-only record. Every owned outfit has a single writer.
bool saved(const Ped& p){return game::isPed(p) && nudeplus::canDressBack(p);}
void restorePed(const Ped& p){
    Active guard;
    if(!nudeplus::safeScene() || wearlook::lookOn(p)){
        util::notify("当前场景暂不可穿回，已保留记录"); return;
    }
    const auto r=nudeplus::dressBackNow(p,"穿回");
    util::log("Nude Plus restore=%s keep=%d",nudeplus::text(r),int(wardrobe::keeping(p)));
}
void dressWorker(void* job){
    const Ped p=loadField<Ped>(job,8);
    if(!live || !saved(p))return dressOriginal(job);
    restorePed(p);
}
void putButton(){
    if(!live || wearlook::active())return putOriginal();
    auto p=game::me();
    if(!saved(p)){
        if(nudeplus::canUndo(p) && !wardrobe::storyOutfitPending(p)){
            wardrobe::setKeeping(p,false);
            util::notify("没有保存的衣物"); return;
        }
        return putOriginal();
    }
    failsafe::beforeChange("Put Clothes Back");
    wardrobe::setKeeping(p,false);
    const auto id=nudeplus::identityOf(p);
    if(!jobs::post(nptext::L("穿回"),[p,id]{
        if(game::me()==p && saved(p) && id && id==nudeplus::identityOf(p)){
            restorePed(p);
        }
        else util::notify("目标已改变，未应用旧记录");
    }))util::notify("队列繁忙，已保留穿回记录");
}
// A standalone action must never reset a look simply because the stock
// button can also rebuild a wardrobe without a saved undress operation.
void playerDress(){
    if(!live || closing)return;
    const auto p=game::me();
    if(!game::isPed(p) || wearlook::active() || !nudeplus::safeScene()){
        util::notify("人物或场景暂不可用，请稍后重试。");return;
    }
    if(!saved(p) && !wardrobe::storyOutfitPending(p)){
        if(playerKeeping())playerSetKeeping(false);
        util::notify("没有保存的衣物");
        return;
    }
    putButton();
}
// Only the two Stay Undressed callers are redirected. Both supply a new empty
// category vector, and a false read makes them skip this pass. Do not let the
// vanilla timer perform its own earlier removal before the prepared commit.
__declspec(noinline) bool readKeep(const Ped& p,void* cats,void* reason){
    const auto caller=uintptr_t(_ReturnAddress())-host;
    if(live && (caller==0x3257cc || caller==0x30ffff)){
        nudeplus::checkKeep(p);return false;
    }
    return readOriginal(p,cats,reason);
}
void pose(uintptr_t skel){
    ++posing;
    poseOriginal(skel);
    bodyshape::poseAfter(skel);
    --posing;
}
void clearState(){
    bodyshape::off();
    nudeplus::shutdown();
    wardrobe::bindHost(nullptr,nullptr);
    path.clear(); api=nullptr; host=0; closing=false;
}
void drained(){if(!--depth && closing)clearState();}
void entered(){++depth;}
bool install(){
    void* handlers[]={(void*)leadWorker,(void*)stripWorker,(void*)dressWorker,(void*)putButton,(void*)readKeep,(void*)pose};
    void** originals[]={(void**)&leadOriginal,(void**)&stripOriginal,(void**)&dressOriginal,(void**)&putOriginal,(void**)&readOriginal,(void**)&poseOriginal};
    for(unsigned i=0;i<6;++i){
        auto& s=sites[i];
        hooks[i]=hookInstall(self,at<void*>(s.rva),handlers[i],originals[i],s.expected,int(sizeof s.expected));
        if(hooks[i]<=0 || !*originals[i]){util::log("Nude Plus adapter refused site %X",s.rva);return false;}
    }
    return true;
}
void stop(){
    if(!api || closing)return;
    closing=true;
    if(live){if(!resumePending)nudeplus::saveSession();nudeplus::stopAll();}
    live=false;
    nudeplus::enabled=false;
    npaddon::clearPanel();
    cancelQueued();
    bodyshape::poseDetach();
    for(int i=5;i>=0;--i)if(hooks[i]>0){
        if(hookRemove(hooks[i]))hooks[i]=0;
        else util::log("Nude Plus adapter removal failed at %X",sites[i].rva);
    }
    util::log("Nude Plus inactive; hooks=%d outstanding=%d",int(std::count_if(hooks,hooks+6,[](int x){return x>0;})),depth);
    if(!depth)clearState();
}
void KEROSENE_CALL tick(void*,double){
    if(!live)return;
    const double now=util::now();
    if(!bodyshape::poseConnected() && now>=retryAt && retries<4){
        ++retries;
        bool linked=bodyshape::activatePose(at<void*>(0x76480));
        bodyshape::poseAttached(linked);
        retryAt=now+3.;
        util::log("Nude Plus pose connected=%d attempt=%u",int(linked),retries);
    }
    if(resumePending && !jobs::busy() && nudeplus::safeScene() && game::isPed(game::me())){
        resumePending=false;
        nudeplus::resumeSession();
    }
    bodyshape::tick(now);
    nudeplus::tick(now);
    npaddon::panelTick(now);
}
void unloading(){
    if(live && !resumePending)nudeplus::saveSession();
    bodyshape::poseAttached(false);
    // ViceHook owns hook teardown on full ASI reload. Never call a possibly
    // unloaded Kerosene here. Its normal settings toggle instead calls stop().
    for(int i=0;i<100 && posing.load();++i) Sleep(1);
}
}
extern "C" KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out){
    if(!out)return KEROSENE_BAD_ARG;
    *out={}; out->size=sizeof(*out);
    out->abi_major=KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor=KEROSENE_ADDON_ABI_MINOR;
    strcpy(out->id,"previewplus.nudeplus");
    strcpy(out->name,nptext::initialName());
    strcpy(out->version,NUDE_PLUS_VERSION);
    return KEROSENE_OK;
}
extern "C" KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* a){
    using namespace bridge;
    if(!a || a->abi_major!=1 || a->abi_minor<3 || !KEROSENE_API_HAS(a,addon_info) ||
        !a->log || !a->post_job || !a->get_data_dir || !a->register_tick ||
        a->kerosene_major!=0 || a->kerosene_minor!=14 || a->kerosene_patch!=0)
        return KEROSENE_UNSUPPORTED_ABI;
    if(api || closing || depth || std::any_of(hooks,hooks+6,[](int x){return x>0;}))return KEROSENE_ERROR;
    api=a;
    if(!validate()){
        util::log("Nude Plus requires the original 0.14.0-alpha LARP release (3CC14D1F), left inactive");
        api=nullptr;host=0;return KEROSENE_UNSUPPORTED_ABI;
    }
    char folder[4096]{};
    if(a->get_data_dir(a->context,folder,sizeof folder)!=KEROSENE_OK || !(path=util::toWide(folder)).size()){
        api=nullptr;host=0;return KEROSENE_ERROR;
    }
    wardrobe::bindHost(a,a->context);
    nudeplus::init(); nudeplus::enabled=true;
    retryAt=0; retries=0; resumePending=true;
    if(!npaddon::buildPanel(a) || a->register_tick(a->context,tick,nullptr)!=KEROSENE_OK || !install()){
        util::log("Nude Plus activation incomplete, retiring all registrations");stop();return KEROSENE_ERROR;
    }
    live=true;
    util::log("Nude Plus " NUDE_PLUS_VERSION " ready 0.14.0-alpha, official SHA verified, hooks=6");
    return KEROSENE_OK;
}
extern "C" KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(){bridge::stop();}
BOOL WINAPI DllMain(HMODULE h,DWORD reason,LPVOID reserved){
    if(reason==DLL_PROCESS_ATTACH){
        bridge::self=h;
        DisableThreadLibraryCalls(h);
        unloadHandlerRegister(h,bridge::unloading);

    }else if(reason==DLL_PROCESS_DETACH)bodyshape::shutdown(reserved!=nullptr);
    return TRUE;
}
