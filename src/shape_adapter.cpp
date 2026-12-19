// Independent size adapter derived from Kerosene bodyshape.cpp, MIT.
// Copyright (c) 2026 ACDevkit and the Kerosene contributors.
// Retains the integrated Nude Plus size profile format and skeleton checks.
// Credits. How all of this is done comes from the Modmee Character Editor by Modmee
// (github.com/Modmee/modmee-character-editor, GPL-3.0-or-later), used with its author's permission; Kerosene's code here
// is its own, written from that method. Modmee is built on the research and data of KLVS and Z-ROX (GPL-3.0-or-later),
// whose notice asks every work made from it to credit "KLVS and Z-ROX": the body-control store chain, the setter and
// the bone look-up are theirs. The game's own names of its body controls come from SixNG by holdmysocks, the library
// behind OpenVI by TheoBIET (GPL-3.0).

#include "shape_adapter.h"
#include "appearance_profiles.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <map>

namespace bodyshape {
namespace {

std::atomic<bool> g_poseAttached{false}, g_poseFault{false};
constexpr float kCtlMin=-.5f, kCtlMax=1.5f;
struct Control { uint32_t more, less; };
// In SizePart order. Second butt-size control is gcbutt neg_rig_hash (BBC body-core).
constexpr Control kControls[] = {
    {0x377B0101u, 0x48F90678u}, {0x5A502AE2u, 0xCCD04271u},
    {0xF9BC636Eu, 0x12B6DD5Fu}, {0xB3E7142Fu, 0x36C800C8u},
    {0x8A7D0C78u, 0xB2EFCB7Fu}
};
static_assert(sizeof kControls/sizeof kControls[0]==kSizePartCount-kSizeBreast);
const char* const kSizePartKey[kSizePartCount] = {"length", "girth", "head", "scrotum", "breast", "butt", "height","spacing","round"};
const float kSizePartLo[kSizePartCount] = {70.f,70.f,80.f,80.f,80.f,80.f,80.f,80.f,80.f};
const float kSizePartHi[kSizePartCount] = {150.f,140.f,140.f,140.f,120.f,120.f,120.f,120.f,120.f};

// ============================================================================================
//  The game (build 1.0.2.1, MSVC builds only)
// ============================================================================================
std::string g_why;             // why the body controls can't run ("" when they can)
std::string g_poseWhy;         // why face / fit / bounce / standing can't run
int g_state = 0;               // 0 not checked, 1 usable, -1 not usable

constexpr uint32_t kImageSize = 0x0B06D000u;
constexpr uint32_t kEntityFromId = 0x04D9FA40, kSetParam = 0x04F95310;
constexpr uint32_t kBoneIndex = 0x000746E0, kSkelUpdate = 0x04DA4DB0;
constexpr uint32_t kWorldPos = 0x04FB4F10;
constexpr uint32_t kType3 = 0x0ABC3B18, kType1 = 0x099A9FE8, kType2 = 0x0A95DF30;
constexpr uint32_t kBodyDof = 0x2DEEFADD;
constexpr size_t kEcsOff = 0x9C;
struct Sig { uint32_t rva; uint8_t n; uint8_t b[24]; };
const Sig kCoreSigs[] = {
    {kEntityFromId, 16, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x09, 0x48, 0x8B}},
    {kSetParam, 16, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x58}},
};
const Sig kPoseSigs[] = {
    {kBoneIndex, 16, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38}},
    {kSkelUpdate, 16, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x8B, 0x81, 0xD4, 0x01, 0x00, 0x00, 0x85, 0xC0, 0x7E, 0x4A}},
    {kWorldPos, 16, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x68, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x50, 0x41, 0x83, 0xF8, 0xFF}},
};
uintptr_t g_base = 0;

bool peek(uintptr_t a, void* out, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(a), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T> bool rd(uintptr_t a, T& v) { return a > 0x10000 && peek(a, &v, sizeof(T)); }
bool readable(uintptr_t a, size_t n) {
    if (a < 0x10000 || !n) return false;
    MEMORY_BASIC_INFORMATION mi{};
    if (!VirtualQuery(reinterpret_cast<const void*>(a), &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
        return false;
    return a + n <= reinterpret_cast<uintptr_t>(mi.BaseAddress) + mi.RegionSize;
}
bool inImage(uintptr_t a) { return a >= g_base && a < g_base + kImageSize; }
bool sigOk(const Sig& s) {
    uint8_t now[24] = {};
    return g_base && peek(g_base + s.rva, now, s.n) && memcmp(now, s.b, s.n) == 0;
}

bool check() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uintptr_t>(getGameBase());
    uint32_t pe = 0, stamp = 0, size = 0;
    if (!g_base || !rd(g_base + 0x3C, pe) || pe < 0x40 || pe > 0x1000 || !rd(g_base + pe + 8, stamp) || !rd(g_base + pe + 0x18 + 0x38, size)) {
        g_why = "the game image can't be read";
        return false;
    }
    if (stamp != KEROSENE_GAME_BUILD || size != kImageSize) {
        g_why = "needs game build 1.0.2.1";
        return false;
    }
    for (const Sig& s : kCoreSigs)
        if (!sigOk(s)) {
            g_why = "the game's body-shape routines aren't where 1.0.2.1 has them";
            util::log("bodyshape: locked: the bytes at RVA %08X don't match", s.rva);
            return false;
        }
    g_poseWhy.clear();
    for (const Sig& s : kPoseSigs)
        if (!sigOk(s)) {
            g_poseWhy = "the game's skeleton routines aren't where 1.0.2.1 has them";
            util::log("bodyshape: fit and size checks locked: the bytes at RVA %08X don't match", s.rva);
            break;
        }
    g_state = 1;
    util::log("bodyshape: bound (image %llX)%s", (unsigned long long)g_base, g_poseWhy.empty() ? "" : "; pose features off");
    return true;
}

// ---- body controls ------------------------------------------------------------------------
std::atomic<bool> g_coreFault{false};
uintptr_t guardedEntity(uint32_t id) {
    __try {
        return reinterpret_cast<uintptr_t (*)(uint32_t)>(g_base + kEntityFromId)(id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_coreFault = true;
        return 0;
    }
}
bool guardedSet(uintptr_t store, uint32_t id, float v) {
    __try {
        reinterpret_cast<void (*)(uintptr_t, uint32_t, float)>(g_base + kSetParam)(store, id, v);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_coreFault = true;
        return false;
    }
}
// A component of an object by its type: six candidate slots at +0x18 + type * 6, 0x1E meaning none; the slot's
// pointer is at +0xA0 + slot * 8.
uintptr_t component(uintptr_t obj, size_t type) {
    for (int k = 0; k < 6; ++k) {
        uint8_t s = 0;
        if (!rd(obj + 0x18 + type * 6 + k, s)) return 0;
        if (s != 0x1E) {
            uintptr_t v = 0;
            return rd(obj + 0xA0 + size_t(s) * 8, v) ? v : 0;
        }
    }
    return 0;
}
uintptr_t storeOf(uintptr_t ped) {
    uint32_t ecs = 0;
    if (!ped || !rd(ped + kEcsOff, ecs) || !ecs) return 0;
    const uintptr_t ent = guardedEntity(ecs);
    uint8_t t3 = 0, t1 = 0, t2 = 0;
    if (!ent || !rd(g_base + kType3, t3) || !rd(g_base + kType1, t1) || !rd(g_base + kType2, t2)) return 0;
    const uintptr_t x = component(ent, t3);
    uintptr_t obj = 0, c = 0, s = 0;
    if (!x || !rd(x + 8, obj) || !obj) return 0;
    const uintptr_t a = component(obj, t1);
    uint8_t i = 0xFF;
    if (!a || !rd(a + 0x18, c) || !c || !rd(c + 0xC0 + t2, i) || i == 0xFF || !rd(c + 0x10 + size_t(i) * 8, s)) return 0;
    return s;
}
struct Dof { uint32_t id; float value; bool has; };
void dofsOf(uintptr_t s, std::vector<Dof>& out) {
    out.clear();
    uintptr_t list = 0, frame = 0;
    uint32_t n = 0;
    if (!s || !rd(s + 0x20, list) || !rd(s + 0x50, n) || n == 0 || n > 50000) return;
    rd(s + 0x68, frame);
    for (uint32_t k = 0; k < n; ++k) {
        uint32_t id = 0, ty = 0;
        uint16_t slot = 0;
        if (!rd(list + k * 12, id) || !rd(list + k * 12 + 4, ty) || !rd(list + k * 12 + 0xA, slot)) break;
        if (ty != kBodyDof) continue;
        Dof d{id, 0.f, false};
        if (frame) d.has = rd(frame + size_t(slot) * 4, d.value) && std::isfinite(d.value);
        out.push_back(d);
    }
}

// A skeleton object: +0 the pose buffer (48 bytes per slot: rotation, translation, scale; locals for n slots, then the
// root and the object-space transforms, then the bone -> slot table), +0x1D0 bones of the rig, +0x1D4 all bones,
// +0x1D8 posed slots.
struct Skel {
    uintptr_t obj = 0, buf = 0;
    int n = 0;
    uint32_t count = 0, n0 = 0;
    uintptr_t slotTab() const { return buf + size_t(2 * n + 1) * 48; }
};
uintptr_t guardedGetter(uintptr_t fn, uintptr_t ctx) {
    __try {
        return reinterpret_cast<uintptr_t (*)(uintptr_t)>(fn)(ctx);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
// Read-only wardrobe probes often visit the same large heap multiple times
// per update. Keep a single short-lived page range, never a skeleton object,
// bone index or transform. Pose binding and every write retain full checks.
bool probeBuffer(uintptr_t a,size_t bytes) {
    static uintptr_t begin=0,end=0;
    static double until=0;
    const double now=util::now();
    if(a<0x10000 || !bytes || a+bytes<a)return false;
    if(a<begin || a+bytes>end || now>=until) {
        MEMORY_BASIC_INFORMATION mi{};
        if(!VirtualQuery(reinterpret_cast<const void*>(a),&mi,sizeof mi) ||
           mi.State!=MEM_COMMIT || (mi.Protect&(PAGE_NOACCESS|PAGE_GUARD)) ||
           !(mi.Protect&0xEE))return false;
        begin=uintptr_t(mi.BaseAddress);
        end=begin+mi.RegionSize;
        until=now+30.;
        if(a+bytes>end)return false;
    }
    uint8_t b;
    if(peek(a,&b,1) && peek(a+bytes-1,&b,1))return true;
    until=0;
    return false;
}
bool openSkel(uintptr_t ped, Skel& s,bool probe=false) {
    s = {};
    uintptr_t vt = 0, fn = 0, parts = 0;
    if (!ped || !rd(ped, vt) || !inImage(vt) || !rd(vt + 0xA8, fn) || !inImage(fn)) return false;
    const uintptr_t obj = guardedGetter(fn, ped);
    int32_t n = 0;
    uint32_t p = 0;
    if (obj < 0x10000 || !rd(obj, s.buf) || !rd(obj + 0x14, p) || !rd(obj + 0x1D0, s.n0) || !rd(obj + 0x1D4, s.count) || !rd(obj + 0x1D8, n)) return false;
    (void)parts;
    if (n <= 0 || n > 2048 || s.count == 0 || s.count > 4096 || p == 0 || p > 48 || s.n0 > s.count) return false;
    s.n = n;
    const auto bytes=size_t(2*n+1)*48+size_t(s.count)*4;
    if (!(probe?probeBuffer(s.buf,bytes):readable(s.buf,bytes))) return false;
    s.obj = obj;
    return true;
}
int boneIndex(uintptr_t skel, const char* name) {
    int ix = -1;
    const uint32_t id = util::joaat(name);
    __try {
        if (!reinterpret_cast<bool (*)(uintptr_t, uint32_t, int*)>(g_base + kBoneIndex)(skel, id, &ix)) ix = -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ix = -1;
    }
    return ix;
}
int slotOf(const Skel& s, int bone) {
    int16_t slot = -1;
    if (bone < 0 || bone >= int(s.count) || !rd(s.slotTab() + size_t(bone) * 2, slot) || slot < 0 || slot >= s.n) return -1;
    return slot;
}
struct alignas(16) V4 { float x = 0, y = 0, z = 0, w = 0; };
bool worldPos(uintptr_t skel, int bone, float* o) {
    V4 v;
    if (bone < 0) return false;
    __try {
        reinterpret_cast<void (*)(uintptr_t, V4*, int)>(g_base + kWorldPos)(skel, &v, bone);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (!std::isfinite(v.x + v.y + v.z)) return false;
    o[0] = v.x, o[1] = v.y, o[2] = v.z;
    return true;
}
using UpdateFn = void (*)(uintptr_t);

// Male percentages become multipliers on the local scale of the bones BBC vi-body's bones.rs scales:
// MH_C_PenisBase [length, girth, girth], MH_C_PenisHead [head, head, head], MH_C_Scrotum [scrotum]×3 (or MH_L/R_Testicle
// when the scrotum bone is absent). This runs at the end of the existing poseCallback (no hook of its own); the game
// writes the local scale again every pose, so the multipliers are put on every time.
struct PenisWant { float length = 1.f, girth = 1.f, head = 1.f, scrotum = 1.f; };
bool anyPenis(const PenisWant& p) {
    return std::fabs(p.length - 1.f) > 0.005f || std::fabs(p.girth - 1.f) > 0.005f ||
           std::fabs(p.head - 1.f) > 0.005f || std::fabs(p.scrotum - 1.f) > 0.005f;
}
struct SizeVals { float pct[kSizePartCount]; SizeVals(){for(auto& p:pct)p=100.f;} };
struct PenisEnt { unsigned mask=0; int bone=-1, slot = -1; float mul[3] = {1.f, 1.f, 1.f}; float bs[3] = {1.f, 1.f, 1.f}, ls[3] = {1.f, 1.f, 1.f}; bool seen = false; };
struct PenisSet { uintptr_t skel = 0, buffer=0; uint64_t generation=0; uint32_t bones=0; int n = 0, slots = 0; PenisEnt e[8]; };
// A model can be shared by multiple independent peds. Only the script thread
// handles peds or profile keys. Pose workers see a bounded set of skeletons.
struct MaleBinding {
    std::atomic<uintptr_t> live{0};
    std::atomic<unsigned> written{0};
    std::atomic_flag editing=ATOMIC_FLAG_INIT;
    PenisSet pose{};
    SizeVals values; // Session choices belong to this ped, even when two peds share a profile.
    uint64_t generation=1;
    Ped ped{};
    std::string key;
    uint64_t id=0,model=0;
    double next=0;
    bool dirty=false,retire=false;
    std::atomic<bool> neutral{false};
};
constexpr int kMaleCapacity=64;
MaleBinding g_males[kMaleCapacity];
std::atomic<int> g_maleEnd{0};
void silenceMales() {
    for(int i=0;i<g_maleEnd.load();++i) g_males[i].live.store(0,std::memory_order_release);
}
void releaseMale(MaleBinding& b) {
    b.live.store(0,std::memory_order_release);
    b.written.store(0);
    ++b.generation;b.retire=false;
    b.ped={};b.id=0;b.model=0;b.key.clear();b.next=0;b.dirty=false;
}
void clearMales(){
    for(auto& b:g_males) releaseMale(b);
    g_maleEnd.store(0);
}
MaleBinding* findMale(const Ped& p) {
    for(auto& b:g_males) if(b.id && b.ped==p) return &b;
    return nullptr;
}
void penisPose(uintptr_t skel) {
    const int end=g_maleEnd.load(std::memory_order_acquire);
    if(!skel || !end) return;
    MaleBinding* owner=nullptr;
    for(int i=0;i<end;++i) if(g_males[i].live.load(std::memory_order_acquire)==skel) {
        owner=&g_males[i];break;
    }
    if(!owner || owner->editing.test_and_set(std::memory_order_acquire)) return;
    auto* S=&owner->pose;
    if(owner->live.load(std::memory_order_acquire)!=skel || S->skel!=skel) {
        owner->editing.clear(std::memory_order_release);return;
    }
    bool wrote=false;
    __try {
        const uintptr_t buf=*reinterpret_cast<uintptr_t*>(skel);
        const int n=*reinterpret_cast<int32_t*>(skel+0x1D8);
        unsigned mask=0;
        const bool neutral=owner->neutral.load(std::memory_order_acquire);
        bool valid=buf && n==S->slots && *reinterpret_cast<uint32_t*>(skel+0x1D4)==S->bones;
        // A component rebuild can remap slots without changing the skeleton or slot count.
        for(int i=0;valid && i<S->n;++i) {
            const auto& e=S->e[i];
            const auto table=buf+size_t(2*n+1)*48;
            valid=e.bone>=0 && unsigned(e.bone)<S->bones && e.slot>=0 && e.slot<n &&
                *reinterpret_cast<const int16_t*>(table+size_t(e.bone)*2)==e.slot;
            if(valid) {
                const auto* d=reinterpret_cast<const float*>(buf+size_t(e.slot)*48);
                valid=std::isfinite(d[8]) && std::isfinite(d[9]) && std::isfinite(d[10]);
            }
        }
        if(valid && owner->live.load(std::memory_order_acquire)==skel) {
            for(int i=0;i<S->n;++i) {
                auto& e=S->e[i];
                float* d=reinterpret_cast<float*>(buf+size_t(e.slot)*48);
                unsigned axes=0;
                for(int a=0;a<3;++a) {
                    const float current=d[8+a];
                    if(!e.seen || current!=e.ls[a]) e.bs[a]=current;
                    const float v=neutral || e.mul[a]==1.f ? e.bs[a] : std::clamp(e.bs[a]*e.mul[a],.25f,3.f);
                    if(v!=current) { d[8+a]=v;wrote=true; }
                    e.ls[a]=v;
                    if(v!=e.bs[a]) axes|=1u<<a;
                }
                e.seen=true;
                if(e.mask==3) mask|=(axes&1u)|((axes&6u)==6u ? 2u:0u);
                else if(axes==7u) mask|=e.mask;
            }
            S->buffer=buf;
            if(wrote) reinterpret_cast<UpdateFn>(g_base+kSkelUpdate)(skel);
        }
        if(neutral) owner->live.store(0,std::memory_order_release);
        if(owner->live.load(std::memory_order_acquire)==skel) {
            if((mask&48u)==48u) mask|=8u;
            owner->written.store(mask&15u,std::memory_order_release);
        }
    } __finally { owner->editing.clear(std::memory_order_release); }
}

bool penisBind(MaleBinding& b,Skel& s,const PenisWant& p) {
    PenisSet set{};
    set.skel=s.obj; set.slots=s.n; set.bones=s.count;
    set.generation=b.generation; set.buffer=s.buf;
    auto add=[&](const char* name,float x,float y,float z,unsigned mask){
        const int bone=boneIndex(s.obj,name),slot=slotOf(s,bone);
        if(slot<0 || slot>=s.n || set.n>=8) return false;
        for(int i=0;i<set.n;++i) if(set.e[i].slot==slot) return false;
        auto& e=set.e[set.n++];
        e.bone=bone;e.slot=slot;e.mask=mask;e.mul[0]=x;e.mul[1]=y;e.mul[2]=z;
        return true;
    };
    if(!add("mh_c_penisbase",p.length,p.girth,p.girth,3)) return false;
    // Independent optional controls. A missing pair must not leave one
    // side scaled or suppress the valid root and head.
    add("mh_c_penishead",p.head,p.head,p.head,4);
    if(!add("mh_c_scrotum",p.scrotum,p.scrotum,p.scrotum,8)) {
        int start=set.n;
        if(!add("mh_l_testicle",p.scrotum,p.scrotum,p.scrotum,16) ||
           !add("mh_r_testicle",p.scrotum,p.scrotum,p.scrotum,32)) set.n=start;
    }
    if(b.editing.test_and_set(std::memory_order_acquire)) return false;
    const auto& old=b.pose;
    bool same=old.skel==s.obj && old.slots==s.n && old.generation==b.generation && old.bones==s.count;
    bool unchanged=same && old.buffer==s.buf && old.n==set.n && !b.dirty && b.live.load()==s.obj;
    if(same) {
        for(int i=0;i<set.n;++i) for(int j=0;j<old.n;++j) if(set.e[i].slot==old.e[j].slot && set.e[i].bone==old.e[j].bone) {
            auto& e=set.e[i];const auto& o=old.e[j];
            e.seen=o.seen;
            for(int k=0;k<3;++k){e.bs[k]=o.bs[k];e.ls[k]=o.ls[k];}
        }
    }
    if(unchanged) for(int i=0;i<set.n;++i)
        if(set.e[i].bone!=old.e[i].bone || set.e[i].slot!=old.e[i].slot) unchanged=false;
    b.pose=set;
    if(!unchanged) b.written.store(0);
    b.live.store(s.obj,std::memory_order_release);
    b.editing.clear(std::memory_order_release);
    return true;
}


// ============================================================================================
//  Nude Plus sizes (task-58): per-ped percentages in size_plus.ini; the male target's pose binding
// ============================================================================================
std::map<std::string, SizeVals> g_sizeProfiles,g_remembered;
bool g_sizeLoaded = false;

float sizeClampPct(int part, float pct) {
    if (!std::isfinite(pct)) return 100.f;
    const float step = part<4 ? 1.f : 5.f;
    pct = std::round(pct / step) * step;
    return std::min(kSizePartHi[part], std::max(kSizePartLo[part], pct));
}
std::wstring sizeIniPath() { return util::dataDir() + L"size_plus.ini"; }

std::string sizeProfileKey(const Ped& p, uint64_t id) {
    auto m=game::modelOf(p);
    if(!id) return {};
    if(p==game::me() && !game::transformed()) {
        if(m==0xFBF1DAE41545B75Dull) return "jason";
        if(m==0x6B13B6B43F959856ull && nudeplus::characterOf(p)==nudeplus::Character::Lucia) return "lucia";
    }
    return util::fmt("person.%016llx",(unsigned long long)id);
}
std::string sizeProfileKey(const Ped& p) {
    return sizeProfileKey(p,nudeplus::identityOf(p));
}
// Extra body controls are relative to the current target's own rig, never Lucia's preset.
struct SizeRig {
    Ped ped;
    std::string key;
    uintptr_t store=0;
    std::map<uint32_t,float> base,last;
    SizeVals values;
    bool neutralOverride=false;
};
std::map<std::pair<uint64_t,uint64_t>,SizeRig> g_rigs;
bool rigSupports(const Ped& p,int part) {
    if(!check() || g_coreFault.load()) return false;
    auto obj=metaped::pedObject(p);
    auto store=obj?storeOf(obj):0;
    if(!store) return false;
    std::vector<Dof> dofs;
    dofsOf(store,dofs);
    const auto& c=kControls[part-kSizeBreast];
    return std::any_of(dofs.begin(),dofs.end(),[&](const Dof& d){return d.id==c.more && d.has && std::isfinite(d.value);});
}
const SizeVals* femaleValues(const Ped& p,const std::string& key) {
    const auto rig=g_rigs.find({p.a,p.b});
    if(rig!=g_rigs.end() && rig->second.key==key)return &rig->second.values;
    const auto saved=g_sizeProfiles.find(key);
    return saved==g_sizeProfiles.end()?nullptr:&saved->second;
}
void trackRig(const Ped& p,const SizeVals* edit=nullptr,bool restore=false) {
    if(!game::exists(p) || PED::IS_PED_MALE(p)) return;
    const auto key=sizeProfileKey(p);
    if(key.empty())return;
    if(restore && !g_remembered.count(key) && !g_rigs.count({p.a,p.b}))return;
    const auto* vals=edit?edit:femaleValues(p,key);
    if(!vals && !g_rigs.count({p.a,p.b}))return;
    auto& r=g_rigs[{p.a,p.b}];
    if(r.key!=key) {r={}; r.ped=p; r.key=key;}
    r.values=vals?*vals:SizeVals{};
    if(edit)r.neutralOverride=!restore && g_remembered.count(key)!=0;
}
// Called on the script thread before unload. Restore only our last writes,
// never values changed by another mod or a different character.
void restoreRigs() {
    for(auto& pr:g_rigs) {
        const auto& r=pr.second;
        if(g_coreFault.load() || !r.store || r.last.empty() || !game::exists(r.ped) || sizeProfileKey(r.ped)!=r.key)continue;
        const auto obj=metaped::pedObject(r.ped);
        if(!obj || storeOf(obj)!=r.store)continue;
        std::vector<Dof> dofs;
        dofsOf(r.store,dofs);
        for(const auto& d:dofs) {
            const auto last=r.last.find(d.id),base=r.base.find(d.id);
            if(!g_coreFault.load() && last!=r.last.end() && base!=r.base.end() && d.has && std::fabs(d.value-last->second)<.001f)
                guardedSet(r.store,d.id,base->second);
        }
    }
    g_rigs.clear();
}
void tickRigs(double now) {
    static double next=0;
    if(g_rigs.empty() || now<next || !check() || g_coreFault.load()) return;
    next=now+.4;
    for(auto it=g_rigs.begin();it!=g_rigs.end();) {
        auto& r=it->second;
        if(!game::exists(r.ped)) {it=g_rigs.erase(it);continue;}
        if(!nudeplus::safeScene()) {++it;continue;}
        const auto key=sizeProfileKey(r.ped);
        if(key.empty()) {++it;continue;}
        if(key!=r.key || PED::IS_PED_MALE(r.ped)) {it=g_rigs.erase(it);continue;}
        if(!nudeplus::eligible(r.ped)) {++it;continue;}
        const auto obj=metaped::pedObject(r.ped);
        auto store=obj?storeOf(obj):0;
        if(!store) {++it; continue;}
        if(store!=r.store) {r.store=store; r.base.clear(); r.last.clear();}
        std::vector<Dof> dofs;
        dofsOf(store,dofs);
        const auto* vals=&r.values;
        bool holding=false;
        for(int i=kSizeBreast;i<kSizePartCount;++i) {
            const auto& c=kControls[i-kSizeBreast];
            const auto less=c.less;
            float delta=(vals->pct[i]-100.f)/100.f;
            holding|=delta!=0.f;
            auto read=[&](uint32_t id)->const Dof* {
                for(const auto& d:dofs) if(d.id==id && d.has && std::isfinite(d.value)) return &d;
                return nullptr;
            };
            auto write=[&](const Dof* d,float offset) {
                if(!d || g_coreFault.load() || (!offset && !r.last.count(d->id))) return;
                if(!r.base.count(d->id)) r.base[d->id]=d->value;
                const float base=r.base[d->id];
                if(r.last.count(d->id) && std::fabs(d->value-r.last[d->id])>.005f && std::fabs(d->value-base)>.005f) return;
                const float v=std::clamp(base+offset,kCtlMin,kCtlMax);
                if(std::fabs(d->value-v)<.001f || guardedSet(store,d->id,v)) r.last[d->id]=v;
            };
            auto* negative=read(less);
            write(read(c.more),negative?std::max(0.f,delta):delta);
            write(negative,std::max(0.f,-delta));
        }
        if(!holding && !r.neutralOverride) it=g_rigs.erase(it); else ++it;
    }
}
void sizeLoad() {
    if (g_sizeLoaded) return;
    g_sizeLoaded = true;
    util::Ini ini;
    if (!ini.load(sizeIniPath())) return;
    for (const auto& kv : ini.kv) {
        const size_t dot = kv.first.rfind('.');
        if (dot == std::string::npos) continue;
        int part = -1;
        for (int i = 0; i < kSizePartCount; ++i)
            if (kv.first.compare(dot + 1, std::string::npos, kSizePartKey[i]) == 0) { part = i; break; }
        if (part < 0) continue;
        const char* b = kv.second.c_str();
        char* end = nullptr;
        const float v = strtof(b, &end);
        if (end == b || !std::isfinite(v)) continue;
        g_sizeProfiles[kv.first.substr(0, dot)].pct[part] = sizeClampPct(part, v);
    }
    g_remembered=g_sizeProfiles;
}

bool sizeSave() {
    util::Ini ini;
    ini.load(sizeIniPath());  // keep anything else that may be in the file
    for (const auto& pr : g_remembered)
        for (int i = 0; i < kSizePartCount; ++i) ini.setf(pr.first + "." + kSizePartKey[i], pr.second.pct[i]);
    return ini.save(sizeIniPath(), "# Nude Plus\n");
}

PenisWant maleWant(const SizeVals& values) {
    const auto* a=values.pct;
    return {a[0]/100.f,a[1]/100.f,a[2]/100.f,a[3]/100.f};
}
SizeVals maleValues(const Ped& p,uint64_t id,const std::string& key) {
    const auto* b=findMale(p);
    if(b && b->id==id && b->key==key && !b->retire) return b->values;
    const auto it=g_remembered.find(key);
    return it==g_remembered.end()?SizeVals{}:it->second;
}
bool setMale(const Ped& p,uint64_t id,const std::string& key,const SizeVals& vals,bool restore=false) {
    if(!id || key.empty()) return false;
    auto* b=findMale(p);
    const bool active=anyPenis(maleWant(vals));
    if(b && (b->id!=id || b->key!=key)) {releaseMale(*b);b=nullptr;}
    if(!active && !b && restore) return true;
    if(!b) for(int i=0;i<kMaleCapacity;++i) {
        if(g_males[i].id)continue;
        b=&g_males[i];
        if(i>=g_maleEnd.load()) g_maleEnd.store(i+1,std::memory_order_release);
        break;
    }
    if(!b)return false;
    b->ped=p;b->id=id;b->model=game::modelOf(p);b->key=key;b->values=vals;
    // An explicit reset is a session choice and can still be saved at 100%.
    // A dress-back retires the temporary choice after the final neutral pose.
    b->retire=!active && restore;
    b->dirty=true;
    if(active) b->live.store(0,std::memory_order_release);
    b->written.store(0);
    b->neutral.store(!active,std::memory_order_release);
    if(!active) {
        b->next=util::now()+.5;
        if(b->retire && !b->live.load()) releaseMale(*b);
    }
    return true;
}
bool trackMale(const Ped& p) {
    const auto id=nudeplus::identityOf(p);
    const auto key=sizeProfileKey(p,id);
    if(!id || key.empty())return false;
    const auto vals=maleValues(p,id,key);
    return anyPenis(maleWant(vals)) && setMale(p,id,key,vals);
}
bool editMale(const Ped& p,int part,float pct) {
    const auto id=nudeplus::identityOf(p);
    const auto key=sizeProfileKey(p,id);
    if(key.empty())return false;
    auto vals=maleValues(p,id,key);
    if(part<0)vals=SizeVals{};else vals.pct[part]=sizeClampPct(part,pct);
    return setMale(p,id,key,vals);
}

bool editFemale(const Ped& p,int part,float pct,bool restore=false) {
    const auto key=sizeProfileKey(p);
    if(key.empty())return false;
    const auto* old=femaleValues(p,key);
    SizeVals vals=old?*old:SizeVals{};
    if(restore) {
        const auto saved=g_remembered.find(key);
        vals=saved==g_remembered.end()?SizeVals{}:saved->second;
    } else if(part<0) vals=SizeVals{};
    else vals.pct[part]=sizeClampPct(part,pct);
    trackRig(p,&vals,restore);
    return true;
}
void sizeTickPenis(double now) {

    // Both leads use the same per-ped bindings as all other eligible adults.
    // Never change the host's sliders, files, face, animation or fit settings.
    static double nextTry=0;
    if(now>=nextTry) {
        nextTry=now+1.;
        if((g_sizeProfiles.count("jason") || g_sizeProfiles.count("lucia")) && nudeplus::safeScene()) {
            const auto me=game::me();
            if(game::exists(me) && !game::transformed() && nudeplus::eligible(me)) {
                const auto model=game::modelOf(me);
                if(model==0xFBF1DAE41545B75Dull && g_sizeProfiles.count("jason") &&
                   !findMale(me) && PED::IS_PED_MALE(me))trackMale(me);
                if(model==0x6B13B6B43F959856ull && g_sizeProfiles.count("lucia") &&
                   !g_rigs.count({me.a,me.b}) && !PED::IS_PED_MALE(me) && sizeProfileKey(me)=="lucia")
                    trackRig(me);
            }
        }
    }
    const int end=g_maleEnd.load();
    if(!end)return;
    const bool permitted=poseConnected() && nudeplus::safeScene();
    int remaining=0;
    for(int i=0;i<end;++i) {
        auto& b=g_males[i];
        if(!b.id) continue;
        auto p=b.ped;
        if(!game::exists(p) || game::modelOf(p)!=b.model) {releaseMale(b);continue;}
        if(b.neutral.load()) {
            if(!permitted || now>=b.next) b.live.store(0);
            if(b.retire && !b.live.load()) {releaseMale(b);continue;}
            if(!b.retire && permitted && now>=b.next) {
                b.next=now+1.;
                const auto id=nudeplus::identityOf(p);
                if(id && (id!=b.id || sizeProfileKey(p,id)!=b.key)) {releaseMale(b);continue;}
            }
            remaining=i+1;
            continue;
        }
        remaining=i+1;
        if(!permitted) {b.live.store(0);b.written.store(0);b.dirty=true;continue;}
        if(!b.dirty && now<b.next) continue;
        const auto id=nudeplus::identityOf(p);
        if(!id) {b.live.store(0);b.written.store(0);b.dirty=false;b.next=now+.3;continue;}
        if(id!=b.id || !nudeplus::eligible(p) || sizeProfileKey(p,id)!=b.key) {releaseMale(b);continue;}
        const auto want=maleWant(b.values);
        b.next=now+.4;
        if(!check() || !g_poseWhy.empty()) {b.live.store(0);b.dirty=false;continue;}
        Skel rig;
        auto obj=metaped::pedObject(p);
        if(!obj || !openSkel(obj,rig)) {b.live.store(0);b.dirty=false;continue;}
        // Optional bones can become available without a change in count.
        if(!penisBind(b,rig,want)) {b.live.store(0);b.written.store(0);b.next=now+.1;}
        b.dirty=false;
    }
    g_maleEnd.store(remaining,std::memory_order_release);
}

// Official Kerosene 0.14.0-alpha LARP (SHA-256 3CC14D1F...0762D70D).
// Its applyPose calls installHook(H_POSE) only when face/fit/bounce/stand is
// active. Use that same initializer with the host's own callback. Never place
// an add-on address in the long-lived hook or detach an existing callback.
constexpr uintptr_t kHostInstall=0x76480, kHostPose=0x78960;
constexpr uint64_t kHostMagic=0x3145534F504F524Bull;
struct HostString {
    // MS x64 std::string return storage. Host destroys any heap allocation.
    char contents[16];
    size_t length,capacity;
};
static_assert(sizeof(HostString)==32 && alignof(HostString)==8);
bool hostReady(uintptr_t host) {
    uint32_t pe=0,stamp=0,size=0,signature=0;
    MEMORY_BASIC_INFORMATION mi{};
    if(!VirtualQuery(reinterpret_cast<void*>(host+kHostInstall),&mi,sizeof mi) ||
       mi.Type!=MEM_IMAGE || uintptr_t(mi.AllocationBase)!=host ||
       !rd(host+0x3C,pe) || pe<0x40 || pe>0x1000 ||
       !rd(host+pe,signature) || signature!=0x4550 ||
       !rd(host+pe+8,stamp) || stamp!=0x10E5F139 ||
       !rd(host+pe+0x50,size) || size!=0x7AE000)return false;
    constexpr Sig markers[]={
        {kHostInstall,18,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x55,0x57,0x41,0x54,0x41,0x56,0x41,0x57}},
        {0xC9C0,17,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x51,0x18,0x48,0x8b,0xd9,0x48,0x83,0xfa,0x0f}},
        {0x6F147,11,{0x48,0x8d,0x05,0x12,0x98,0,0,0x48,0x87,0x41,0x10}},
        // First instructions can already be wrapped by the validated SDK bridge.
        {kHostPose+22,16,{0x48,0x8b,0xcb,0xe8,0xd2,0x74,0xff,0xff,0x48,0x8b,0xcb,0xe8,0xda,0xa4,0xff,0xff}}
    };
    for(const auto& s:markers) {
        uint8_t buf[24]{};
        if(!peek(host+s.rva,buf,s.n) || memcmp(buf,s.b,s.n))return false;
    }
    int state=0,fault=0;
    uintptr_t game=0,reasonLength=0,sig=0;
    uint64_t magic=0;
    return rd(host+0x750610,state) && state==1 &&
           rd(host+0x750618,game) && game==g_base &&
           rd(host+0x7002D0,reasonLength) && !reasonLength &&
           rd(host+0x750798,fault) && !fault &&
           rd(host+0x7002F0,magic) && magic==kHostMagic &&
           rd(host+0x7002F8,sig) && sig==host+0x4517F0;
}

bool callHostInstaller(uintptr_t host) {
    // The host uses a hidden RCX return buffer and EDX=H_POSE (0). Both
    // modules are Release builds but may use independent static CRTs.
    using Install=void* (*)(HostString*,int);
    using Destroy=void (*)(HostString*);
    HostString result{};
    __try {
        auto* returned=reinterpret_cast<Install>(host+kHostInstall)(&result,0);
        const bool ok=returned==&result && !result.length && result.capacity==15;
        if(result.capacity>15)reinterpret_cast<Destroy>(host+0xC9C0)(&result);
        return ok;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct PoseOwner {
    uintptr_t host=0,hook=0;
    bool supplied=false;
    double next=0;
};
// Script thread only. The reload callback and DllMain only close the local gate.
PoseOwner g_owner;

bool hostSlot(uintptr_t host,uintptr_t& hook,uint8_t& hostActive) {
    uintptr_t target=0,stub=0;
    uint64_t magic=0;
    uint32_t installed=0,disp=0;
    uint16_t op=0;
    if(!rd(host+0x700300,hook) || !hook || (hook&7) ||
       !rd(hook,magic) || magic!=kHostMagic ||
       !rd(hook+8,target) || target!=g_base+0x04DA5740 ||
       !rd(hook+0x1C,installed) || installed!=1 ||
       !rd(host+0x7505CE,hostActive) || hostActive>1 ||
       !rd(target,op) || op!=0x25FF || !rd(target+2,disp) || disp ||
       !rd(target+6,stub) || stub!=hook+0x58)return false;
    // Compare the hook's original bytes with Kerosene's verified pose signature.
    uint8_t saved[19]{},expected[19]{};
    if(!peek(hook+0x20,saved,19) || !peek(host+0x4517F5,expected,19) ||
       memcmp(saved,expected,19))return false;
    return true;
}

bool connectHost(uintptr_t host) {
    uintptr_t hook=0;
    uint8_t hostActive=0,entry=0;
    if(!hostSlot(host,hook,hostActive) || !rd(host+kHostPose,entry) || entry!=0xE9 ||
       (g_owner.host && (host!=g_owner.host || hook!=g_owner.hook)))return false;
    auto* original=reinterpret_cast<void*>(host+kHostPose);
    auto* slot=reinterpret_cast<void* volatile*>(hook+0x10);
    __try {
        void* current=*slot;
        if(current && current!=original)return false;
        if(hostActive) {
            // A genuine Kerosene face/fit/animation feature now owns this slot.
            g_owner.supplied=false;
            if(!current)return false;
        } else if(!current) {
            const auto old=InterlockedCompareExchangePointer(slot,original,nullptr);
            if(old && old!=original)return false;
            if(!old)g_owner.supplied=true;
        }
        g_owner.host=host;
        g_owner.hook=hook;
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void checkPoseOwner(double now) {
    if(!poseConnected() || !g_owner.host || now<g_owner.next)return;
    g_owner.next=now+.3;
    // The previous host's late detachAll can clear the shared callback after
    // the new host has already started. Never act on a different module/site.
    const auto host=g_owner.host;
    if(!hostReady(host) || !connectHost(host)) {
        poseAttached(false);
        return;
    }
}
}  // namespace

bool activatePose(void* install) noexcept {
    if(!install || g_poseFault.load())return false;
    const auto host=uintptr_t(install)-kHostInstall;
    try {
        return check() && g_poseWhy.empty() && hostReady(host) &&
               callHostInstaller(host) && connectHost(host);
    } catch(...) {
        return false;
    }
}

void poseDetach() noexcept {
    poseAttached(false);
    const auto owner=g_owner;
    g_owner={};
    if(!owner.host || !owner.supplied || !hostReady(owner.host))return;
    uintptr_t hook=0;
    uint8_t hostActive=0;
    if(!hostSlot(owner.host,hook,hostActive) || hook!=owner.hook || hostActive)return;
    // Reverse only our empty -> original transition. Never clear a replacement
    // callback, remove the host's hook or touch the host's own enabled state.
    __try {
        InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(hook+0x10),
                                          nullptr,reinterpret_cast<void*>(owner.host+kHostPose));
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
}

// ---- Nude Plus sizes (task-58) -----------------------------------------------------------------------------------
const char* sizePartName(int part) { return part >= 0 && part < kSizePartCount ? kSizePartKey[part] : ""; }
float sizePartMin(int part) { return part >= 0 && part < kSizePartCount ? kSizePartLo[part] : 100.f; }
float sizePartMax(int part) { return part >= 0 && part < kSizePartCount ? kSizePartHi[part] : 100.f; }

bool sizeSlotReady(const Ped& p, int part) {
    if (part < 0 || part >= kSizePartCount) return false;
    if (!nudeplus::eligible(p)) return false;
    const bool male = PED::IS_PED_MALE(p) != FALSE;
    if(part<=kSizeScrotum) {
        if(!male || !check() || !g_poseWhy.empty() || g_poseFault.load()) return false;
        Skel s;
        const auto obj=metaped::pedObject(p);
        if(!obj || !openSkel(obj,s,true)) return false;
        auto has=[&](const char* name){return slotOf(s,boneIndex(s.obj,name))>=0;};
        if(part==kSizeHead) return has("mh_c_penishead");
        if(part==kSizeScrotum) return has("mh_c_scrotum") || (has("mh_l_testicle") && has("mh_r_testicle"));
        return has("mh_c_penisbase");
    }
    return !male && rigSupports(p,part);
}

bool sizePartSupported(const Ped& p,int part) {
    if(part>=0 && part<=kSizeScrotum && !poseConnected())return false;
    if(sizeSlotReady(p,part)) return true;
    // Jason's dressed skeleton does not always expose the optional chain.
    // Allow editing a pending profile, never fall back to a guessed bone.
    if(part>=0 && part<=kSizeScrotum && nudeplus::eligible(p) &&
       game::modelOf(p)==0xFBF1DAE41545B75Dull && check() &&
       g_poseWhy.empty() && !g_poseFault.load()) return true;
    return false;
}
bool sizeRead(const Ped& p, float* out, int count) {
    if (count < 0) count = 0;
    if (count > kSizePartCount) count = kSizePartCount;
    if (out) for (int i = 0; i < count; ++i) out[i] = 100.f;
    if (!out) return false;
    sizeLoad();
    if (!game::exists(p) || !game::isPed(p)) return false;
    const auto id=nudeplus::identityOf(p);
    const auto key=sizeProfileKey(p,id);
    if(key.empty())return false;
    if(PED::IS_PED_MALE(p)) {
        const auto vals=maleValues(p,id,key);
        for(int i=0;i<count;++i)out[i]=vals.pct[i];
        return true;
    }
    if(const auto* vals=femaleValues(p,key))
        for(int i=0;i<count;++i)out[i]=vals->pct[i];
    return true;
}

bool sizeWrite(const Ped& p, int part, float pct) {
    if (part < 0 || part >= kSizePartCount) return false;
    if (!sizePartSupported(p, part)) return false;
    sizeLoad();
    if(part<=kSizeScrotum)return editMale(p,part,pct);
    return editFemale(p,part,pct);
}

bool sizeReset(const Ped& p, int part) {
    if (part < 0 || part >= kSizePartCount) return false;
    if (!sizePartSupported(p, part)) return false;
    sizeLoad();
    if(part<=kSizeScrotum)return editMale(p,part,100.f);
    return editFemale(p,part,100.f);
}

bool sizeResetAll(const Ped& p) {
    if (!game::exists(p) || !game::isPed(p)) return false;
    sizeLoad();
    if(PED::IS_PED_MALE(p))return editMale(p,-1,100.f);
    return editFemale(p,-1,100.f);
}

bool sizeApply(const Ped& p) {
    sizeLoad();
    if(nudeplus::eligible(p) && !PED::IS_PED_MALE(p)) {
        if(!femaleValues(p,sizeProfileKey(p))) return false;
        trackRig(p); return true;
    }
    return nudeplus::eligible(p) && PED::IS_PED_MALE(p) && trackMale(p);
}

bool detailFit(const Ped& p,bool male,std::string* why,bool upper) {
    auto fail=[&](const char* s){if(why)*why=s; return false;};
    if(!check() || !g_poseWhy.empty() || g_poseFault.load()) return fail("无法验证骨架");
    Skel sk;
    auto obj=metaped::pedObject(p);
    if(!obj || !openSkel(obj,sk,true)) return fail("未读取到骨架");
    float a[3]{},b[3]{},c[3]{};
    auto read=[&](const char* name,float* pos) {
        int i=boneIndex(sk.obj,name);
        return i>=0 && i<int(sk.count) && worldPos(sk.obj,i,pos)
            && std::isfinite(pos[0]) && std::isfinite(pos[1]) && std::isfinite(pos[2]);
    };
    auto distance=[](const float* x,const float* y){
        float d=0;for(int i=0;i<3;++i) d+=(x[i]-y[i])*(x[i]-y[i]);
        return std::sqrt(d);
    };
    if(!read("skel_pelvis",a) || !read("skel_spine3",c)) return fail("未读取到骨盆或脊柱");
    const float spine=distance(a,c);
    if(!(spine>.06f && spine<.60f)) return fail("躯干锚点异常");
    if(!male && !upper) return true; // lower-only: pelvis/spine plausibility, no chest requirement
    const bool anchor=read(male?"mh_c_penisbase":"sec_l_full_breast",b);
    if(!anchor) {
        // A stock, covered Jason can lack the optional chain while only
        // a hair layer is missing. Do not certify a new part without a root.
        return fail("缺少匹配的身体骨骼");
    }
    const float d=distance(a,b);
    if(!(d>(male?.045f:.10f) && d<(male?.40f:.80f))) return fail("身体锚点间距异常");
    float other[3]{};
    if(!male) {
        if(!read("sec_r_full_breast",other)) return fail("未读取到另一侧身体锚点");
        const float span=distance(b,other);
        if(!(span>.025f && span<.58f && std::fabs(d-distance(a,other))<.20f)) return fail("左右身体锚点不匹配");
    } else if(read("mh_c_penishead",other) && distance(b,other)>.35f) return fail("根部与末端间距异常");
    if(nudeplus::verboseLog)util::log("nudeplus: skeleton only, spine %.4f m, pelvis to anchor %.4f m",spine,d);
    return true;
}
bool sizeRemember(const Ped& p) {
    if(!nudeplus::eligible(p))return false;
    sizeLoad();
    const auto id=nudeplus::identityOf(p);
    const auto k=sizeProfileKey(p,id);
    if(k.empty())return false;
    SizeVals vals;
    if(PED::IS_PED_MALE(p)) {
        const auto* b=findMale(p);
        if(!b || b->id!=id || b->key!=k) return true;
        vals=b->values;
    } else {
        const auto* active=femaleValues(p,k);
        if(!active)return true;
        vals=*active;
    }
    const auto old=g_remembered.find(k);
    const bool had=old!=g_remembered.end();
    SizeVals prior;
    if(had) prior=old->second;
    g_remembered[k]=vals;
    if(sizeSave()) {g_sizeProfiles[k]=vals;return true;}
    if(had) g_remembered[k]=prior; else g_remembered.erase(k);
    return false;
}
void sizeAuto(const Ped& p,uint64_t seed) {
    if(!seed || !nudeplus::eligible(p) || !PED::IS_PED_MALE(p))return;
    sizeLoad();
    const auto id=nudeplus::identityOf(p);
    const auto k=sizeProfileKey(p,id);
    if(k.empty())return;
    const auto* b=findMale(p);
    auto vals=maleValues(p,id,k);
    if(!g_remembered.count(k) && (seed!=id || !b || b->id!=id || b->key!=k || b->retire)) {
        const auto pick=appearance::proportions(seed);
        for(int i=0;i<4;++i)vals.pct[i]=sizeClampPct(i,pick.pct[i]);
    }
    if(!anyPenis(maleWant(vals)) && !b) return;
    if(!setMale(p,id,k,vals))util::log("bodyshape: no free size binding for this ped");
}
unsigned sizeWrittenMask(const Ped& p) {
    const auto* b=findMale(p);
    if(!b || b->dirty || b->neutral.load() || !b->live.load() || !poseConnected() ||
       !nudeplus::safeScene() || b->id!=nudeplus::identityOf(p))return 0;
    Skel current;
    if(openSkel(metaped::pedObject(p),current) && current.obj==b->live.load() &&
       current.n==b->pose.slots && current.count==b->pose.bones)return b->written.load();
    return 0;
}
void sizeRestore(const Ped& p) {
    if(!game::exists(p)) {
        if(auto* b=findMale(p)) releaseMale(*b);
        g_rigs.erase({p.a,p.b});
        return;
    }
    sizeLoad();
    const auto id=nudeplus::identityOf(p);
    const auto key=sizeProfileKey(p,id);
    if(PED::IS_PED_MALE(p)) {
        auto* b=findMale(p);
        if(key.empty() || (b && (b->id!=id || b->key!=key))) {
            if(b) releaseMale(*b);
            return;
        }
        const auto saved=g_remembered.find(key);
        if(!setMale(p,id,key,saved==g_remembered.end()?SizeVals{}:saved->second,true))
            util::log("bodyshape: saved size could not be rebound");
        return;
    }
    if(!key.empty())editFemale(p,-1,100.f,true);
}


bool poseConnected() noexcept {
    return g_poseAttached.load(std::memory_order_acquire) && !g_poseFault.load();
}

void poseAttached(bool attached) noexcept {
    g_poseAttached.store(attached,std::memory_order_release);
    if(!attached)silenceMales();
}

void poseAfter(uintptr_t skel) noexcept {
    if(!skel || !poseConnected())return;
    __try {
        penisPose(skel);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        // No allocation, logging, natives or synchronization with the script on a worker.
        g_poseFault.store(true,std::memory_order_release);
        silenceMales();
    }
}


void tick(double now) {
    checkPoseOwner(now);
    sizeLoad();
    sizeTickPenis(now);
    tickRigs(now);
}

void off() {
    // Called from the game script only. The next clean pose restores animation scales.
    silenceMales();
    clearMales();
    if(!g_rigs.empty() && g_state>0 && !g_coreFault.load() && nudeplus::safeScene())restoreRigs();
    g_rigs.clear();
    g_sizeProfiles.clear();
    g_remembered.clear();
    g_sizeLoaded=false;
}

void shutdown(bool /*processExit*/) {
    // Potential loader lock. The host bridge owns its callbacks and has to stop
    // forwarding them before unload. No game access, heap operations or waits here.
    poseAttached(false);
}
} // namespace bodyshape

