// Kerosene 0.14.0 - Nude Plus ("全裸优化") core library.  See nudeplus.h for the contract.
//
// Data provenance (all item / category / variant hashes are copied from the BBC "intimacy" and "vi-body"
// sources, not invented):
//   - undress.rs: FemaleNudeProfile (Lucia / Mandy / stripper tiers), MaleNudeProfile, ITEM_* constants,
//     BASE_VARIANT 0x44E21C90, GENITAL_VARIANT_V2 0x9D90363B, GENITAL_VARIANT_V4 0xC152FDC0.
//   - obody_naked.rs: FemaleNudeProfile::ambient_tier and Vicki's profile (pubic hair is 0 there; the plan
//     asks every woman to get pubic hair, so Nude Plus fills a missing one with the shared female short-hair item).
//   - NUDE-ASSETS-CENSUS.zh-CN.md: the complete 33 wearable detail items.
//   - female_skin_table.rs: 613 head item hashes -> tier 0..3, in nudeplus_data.inc.
//
#include "nudeplus.h"
#include "wardrobe_adapter.h"
#include "np_locale.h"
#include <wincrypt.h>
#include "appearance_profiles.h"

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <utility>

namespace nudeplus {
namespace {

// ---- generated female head-skin table (613 rows, sorted ascending) ----------------------------------------
struct FemaleSkinRow {
    uint32_t item;
    int8_t tier;
};
static constexpr FemaleSkinRow kFemaleHeadSkin[] = {
#include "nudeplus_data.inc"
};
constexpr size_t kFemaleHeadSkinCount = sizeof(kFemaleHeadSkin) / sizeof(kFemaleHeadSkin[0]);
static_assert(kFemaleHeadSkinCount == 613, "nudeplus_data.inc must hold the 613 BBC female head-skin rows");
static_assert(kFemaleHeadSkin[0].item == 0x0014ef91u && kFemaleHeadSkin[0].tier == 0, "unexpected first skin row");
static_assert(kFemaleHeadSkin[612].item == 0xffe14b5eu && kFemaleHeadSkin[612].tier == 0, "unexpected last skin row");

}  // namespace

// ---- public switches (nudeplus.ini) -------------------------------------------------------------------------
bool enabled = true;
bool autoSkin = true;
int manualTier = 0;
bool verboseLog = false;

bool resultToast = true;

// BBC's female_skin_table.rs lookup: 0 LightCaucasian, 1 DeepBrown/Black, 2 Olive/Latina, 3 FairAsian, -1 unknown.
int nudeplusFemaleTier(uint32_t headItem) {
    size_t lo = 0, hi = kFemaleHeadSkinCount;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (kFemaleHeadSkin[mid].item < headItem) lo = mid + 1;
        else hi = mid;
    }
    if (lo < kFemaleHeadSkinCount && kFemaleHeadSkin[lo].item == headItem) return kFemaleHeadSkin[lo].tier;
    return -1;
}

namespace {

// ---- constants --------------------------------------------------------------------------------------------
constexpr uint32_t kPackBase = 0x44E21C90u;  // BBC BASE_VARIANT, joaat("Base"), the default pack of the key builder
constexpr uint32_t kPackV2 = 0x9D90363Bu;    // BBC GENITAL_VARIANT_V2, joaat("v2")
constexpr uint32_t kPackV4 = 0xC152FDC0u;    // BBC GENITAL_VARIANT_V4, joaat("v4")

// MetaPed categories (see NUDE-ASSETS-CENSUS.zh-CN.md section 2).
constexpr uint32_t kCatNipples = 0x560BFB65u;       // BODYNIPPLES
constexpr uint32_t kCatAreolas = 0x0458B227u;       // AREOLAS
constexpr uint32_t kCatStageSkin = 0x8F42DC14u;     // VICKI_STAGE_SKIN
constexpr uint32_t kCatFemaleGenitals = 0xC8BC4E01u;
constexpr uint32_t kCatMaleGenitals = 0x2A7A13A4u;
constexpr uint32_t kCatPubicShort = 0xA228CC57u;    // BODYHAIR_GENITALS (bodyhairgenitals)
constexpr uint32_t kCatPubicFull = 0x8C8F5410u;     // GENITALHAIRFULL (genitalhairfull)

// BBC item hashes (every one is in NUDE-ASSETS-CENSUS.zh-CN.md; none is a new asset).
// Female nipples.
constexpr uint32_t kItemLuciaNipples = 0xC4A50FF5u;
constexpr uint32_t kItemMandyNipples = 0x768F20FBu;
constexpr uint32_t kItemDeepBrownNipples = 0x42D6759Au;
constexpr uint32_t kItemOliveNipples = 0xC13281A0u;
constexpr uint32_t kItemFairAsianNipples = 0x1E0360B1u;
constexpr uint32_t kItemVickiNipples = 0xC4F3ABEAu;
// Female areolas.
constexpr uint32_t kItemLuciaAreolas = 0x9DF06B83u;
constexpr uint32_t kItemLightAreolas = 0x5B0D65BEu;
constexpr uint32_t kItemDeepBrownAreolas = 0xB3ACD627u;
constexpr uint32_t kItemOliveAreolas = 0x7998A2D4u;
constexpr uint32_t kItemVickiAreolas = 0xB6EB5CA8u;
// Vicki's stage skin overlay.
constexpr uint32_t kItemVickiStageSkin = 0xCE4DEE0Eu;
// Female genitals.
constexpr uint32_t kItemLuciaGenitals = 0x5BA5864Bu;
constexpr uint32_t kItemLightCauGenitals = 0x1EE1EFB2u;   // also Mandy's (with Base; ambient LightCau uses v2)
constexpr uint32_t kItemDeepBrownGenitals = 0xCDA1A082u;
constexpr uint32_t kItemOliveGenitals = 0x2B55A578u;
constexpr uint32_t kItemFairAsianGenitals = 0xF4E0C036u;
constexpr uint32_t kItemVickiGenitals = 0x0D0F4C0Du;
// Pubic hair.
constexpr uint32_t kItemFemalePubic = 0x1058A252u;  // bodyhairgenitals_fr1_000_curly_thick_full, Lucia's default
constexpr uint32_t kItemMalePubic = 0x76978833u;    // genitalhairfull_mr1_000_curly_thick_full, Jason's stock
// Male genitals.
constexpr uint32_t kItemJasonGenitals = 0x7D49E472u;
constexpr uint32_t kItemMaleCauGenitals = 0xF0B420A0u;
constexpr uint32_t kItemMaleBlkGenitals = 0x557EEA34u;
constexpr uint32_t kItemMaleTanGenitals = 0x1D30F999u;
constexpr uint32_t kItemMaleFairGenitals = 0x0E675C06u;

// Body-swap markers: Lucia wearing Mandy's or Vicki's body is detected from these (undress.rs).
constexpr uint32_t kItemMandyBodyUpper = 0x806B7D17u;
constexpr uint32_t kItemMandyBodyLower = 0x2D338191u;
constexpr uint32_t kItemVickiBodyUpper = 0x0E906361u;
constexpr uint32_t kItemVickiBodyLower = 0x322B75C7u;

// 64-bit model keys (MurmurHash3 of the model names; verified against BBC rva.rs and Kerosene's own game.cpp).
constexpr uint64_t kModelLucia = 0x6B13B6B43F959856ull;  // player_story000_00
constexpr uint64_t kModelJason = 0xFBF1DAE41545B75Dull;  // player_story000_01
constexpr uint64_t kModelMandy = 0x95460BFDB3907738ull;  // cs_mandy
constexpr uint64_t kModelVicki = 0x63073D1EE4A0783Aull;  // cs_vicki

// Timing.  These calls only ever run on a worker fiber (WAIT).
constexpr double kLoadWaitSingle = 6.0;
constexpr double kLoadWaitMany = 10.0;
constexpr double kConfirmSeconds = 3.5;
// Yield only while the original outfit is still intact. Never split Build.
constexpr double kPrepareSlice = .00060;
constexpr size_t kMaxStates = 64;

constexpr uint32_t kLodMask = 0x00FF0000u;
constexpr uint32_t kLodAll = 0x000F0000u;

// ---- shared little helpers ---------------------------------------------------------------------------------
bool containsU32(const std::vector<uint32_t>& v, uint32_t x) {
    return std::find(v.begin(), v.end(), x) != v.end();
}
uint32_t wornVariant(const metaped::Worn& w) {
    return w.recordVariant ? w.recordVariant : (w.keyAt>=0 ? uint32_t(w.key.lo>>32) : 0);
}
bool isDetailCategory(uint32_t cat) { return metaped::detailCategory(cat); }

bool categoryHasDetail(uint32_t cat, Detail d) {
    switch (d) {
    case Detail::Nipples: return cat == kCatNipples;
    case Detail::Areolas: return cat == kCatAreolas;
    case Detail::StageSkin: return cat == kCatStageSkin;
    case Detail::Genitals: return cat == kCatFemaleGenitals || cat == kCatMaleGenitals;
    case Detail::PubicHair: return cat == kCatPubicShort || cat == kCatPubicFull;
    case Detail::TanUpper:return cat==0xDAFC38D7u;
    case Detail::TanLower:return cat==0x7DEF79EAu;
    default: return false;
    }
}

const char* zhDetail(Detail d) {
    switch (d) {
    case Detail::Nipples: return "乳头";
    case Detail::Areolas: return "乳晕";
    case Detail::StageSkin: return "舞台肤色层";
    case Detail::Genitals: return "下体";
    case Detail::PubicHair: return "阴毛";
    case Detail::TanUpper:return "上身晒痕";
    case Detail::TanLower:return "下身晒痕";
    default: return "细节";
    }
}

int clampTier(int t) { return t < 0 ? 0 : t > 3 ? 3 : t; }

// ---- the per-ped state -------------------------------------------------------------------------------------
struct SavedPiece {
    uint32_t item = 0;
    metaped::PieceKey key;
    bool haveKey = false, exact=false;
    uint32_t cat=0;
};
struct Attempt;
struct PedState {
    // Only allocated when publication is still unconfirmed at timeout.
    std::shared_ptr<Attempt> unsettled;
    Ped ped;
    uint64_t model = 0;
    std::string who;
    double when = 0;
    std::vector<metaped::Worn> owned, added, original, lastVerified;
    uint64_t ownerToken=0;
    uint32_t lookToken=0;
    bool wasPlayer=false;
    int originalLook=-1;
    bool bare = false, recoveryPending = false, sized=false;
    // The game can switch cameras after accepting the wardrobe removal but
    // before the first readback. Preserve context without holding the worker.
    bool pausedSelf=false;
    double deferredDressUntil=0;
    std::vector<metaped::Worn> pausedBase;
    double retryAt = 0;
    unsigned failed = 0;
    uint64_t identity = 0;
    std::vector<SavedPiece> savedClothes;  // what apply() took off (empty: nothing saved / already put back)
};

std::map<std::pair<uint64_t, uint64_t>, PedState> g_states;
int g_pending = 0;
Result g_lastResult = Result::NothingToDo;
std::string g_lastMessage;
unsigned long long g_revision = 0;
bool g_inited = false;


PedState* stateOf(const Ped& p) {
    const auto it = g_states.find({p.a, p.b});
    if (it == g_states.end()) return nullptr;
    if (it->second.model != game::modelOf(p)) return nullptr;
    return &it->second;
}

// inspect() already has a coherent look. Never re-read the entire ped for
// every detail in that same look (especially on the UI fiber).
bool addedIn(const PedState* st,uint64_t id,const metaped::Worn& w) {
    if(!st || !id || st->identity!=id) return false;
    for(const auto& a:st->added)
        if(a.cat==w.cat && a.item==w.item && wornVariant(a)==wornVariant(w)) return true;
    return false;
}

PedState& stateFor(const Ped& p,const std::vector<metaped::Worn>* known=nullptr) {
    const auto key = std::make_pair(p.a, p.b);
    const uint64_t model = game::modelOf(p);
    auto it = g_states.find(key);
    if (it == g_states.end() || it->second.model != model) {
        if (it != g_states.end()) g_states.erase(it);
        PedState st;
        st.ped = p;
        st.model = model;
        st.when = util::now();
        std::vector<metaped::Worn> worn;
        if (known || metaped::worn(p, &worn, nullptr))
            for (const metaped::Worn& w : (known?*known:worn))
                if (w.item && isDetailCategory(w.cat)) st.owned.push_back(w);
        it = g_states.emplace(key, std::move(st)).first;
    } else {
        it->second.ped = p;
        it->second.when = util::now();
    }
    while (g_states.size() > kMaxStates) {
        auto old = g_states.begin();
        for (auto jt = g_states.begin(); jt != g_states.end(); ++jt)
            if (jt->second.when < old->second.when) old = jt;
        if (old == it) break;
        g_states.erase(old);
    }
    return it->second;
}

void pruneStates() {
    for (auto it = g_states.begin(); it != g_states.end();) {
        if (!game::exists(it->second.ped)) it = g_states.erase(it);
        else ++it;
    }
    while (g_states.size() > kMaxStates) {
        auto old = g_states.begin();
        for (auto jt = g_states.begin(); jt != g_states.end(); ++jt)
            if (jt->second.when < old->second.when) old = jt;
        g_states.erase(old);
    }
}

// ---- result bookkeeping -------------------------------------------------------------------------------------
void noteResult(Result r, std::string msg) {
    ++g_revision;
    g_lastResult = r;
    if (!msg.empty()) g_lastMessage = std::move(msg);
}

Result finish(bool toast, Result r, const std::string& msg) {
    util::log("nudeplus: %s", msg.c_str());
    if (toast && resultToast) util::notify("%s", msg.c_str());
    noteResult(r, msg);
    return r;
}

// ---- character / tier / palette -----------------------------------------------------------------------------
Character characterFrom(const Ped& p, const std::vector<metaped::Worn>& worn) {
    // Only Lucia can wear Mandy's or Vicki's body as a look.  Other models (e.g. Valentina) may wear the same
    // body pieces as their own body; they are NOT Mandy/Vicki and must use their own skin-tone palette.
    const uint64_t model = game::modelOf(p);
    if (model == kModelLucia) {
        for (const metaped::Worn& w : worn)
            if (w.item == kItemMandyBodyUpper || w.item == kItemMandyBodyLower) return Character::Mandy;
        for (const metaped::Worn& w : worn)
            if (w.item == kItemVickiBodyUpper || w.item == kItemVickiBodyLower) return Character::Vicki;
    }
    switch (model) {
    case kModelLucia: return Character::Lucia;
    case kModelJason: return Character::Jason;
    case kModelMandy: return Character::Mandy;
    case kModelVicki: return Character::Vicki;
    default: return Character::Generic;
    }
}

struct TierResult {
    Tier tier = Tier::Unknown;
    bool known = false;
    bool fallback = false;
};

// Stock chromophore values and the original skin base family from the catalogue.
struct NativeTone { uint32_t item; uint16_t mel,blend,hemo,family; };
constexpr NativeTone tones[] = {
#include "nudeplus_tones.inc"
};
constexpr bool validTones() {
    uint32_t last=0;
    for(auto t:tones) {
        if(t.item<=last || t.mel>1000 || t.blend>1000 || t.hemo>1000 || !t.family || t.family>6) return false;
        last=t.item;
    }
    return true;
}
static_assert(sizeof tones/sizeof *tones==126 && validTones());
const NativeTone* nativeTone(uint32_t item) {
    if(!item) return nullptr;
    auto it=std::lower_bound(std::begin(tones),std::end(tones),item,
        [](const NativeTone& a,uint32_t b){return a.item<b;});
    return it!=std::end(tones) && it->item==item ? it : nullptr;
}
// The native family is an attribute of CSkinBase. Melanin ranges overlap
// between families. Use it only when the worn material cannot be identified.
int shadeOf(uint32_t item) {
    auto t=nativeTone(item);
    return t ? t->family : 0;
}
constexpr int colourTier(Sex sex,int family) {
    // Nearest retail colour on the same UVs. Male variants cover 1,2,4,5;
    // generic female variants cover 2,3,4,5. The fourth menu entry differs.
    constexpr int male[]={-1,3,0,2,2,1,1};
    constexpr int female[]={-1,0,0,3,2,1,1};
    if(family<1 || family>6) return -1;
    return sex==Sex::Male ? male[family] : female[family];
}

struct BodyColour { uint32_t item, variant; uint8_t family; bool lower; };
struct OriginalColour { uint32_t head,skin,lower,upper; int tier; };
#include "nudeplus_materials.inc"
constexpr uint64_t colourKey(uint32_t item,uint32_t variant) {return (uint64_t(item)<<32)|variant;}
constexpr bool validColours() {
    uint64_t last=0;
    for(const auto& t:bodyColours) {
        auto k=colourKey(t.item,t.variant);
        if(!t.item || !t.variant || t.family<1 || t.family>6 || k<=last) return false;
        last=k;
    }
    for(const auto& r:originalColours)
        if(!r.head || !r.skin || !r.lower || !r.upper || r.tier<0 || r.tier>3) return false;
    return true;
}
static_assert(validColours());
struct LayerColour {
    uint32_t item=0,pack=0;
    int family=0;
    bool conflict=false;
    void add(const metaped::Worn& w,bool lower) {
        if(conflict || !w.item) return;
        const auto v=wornVariant(w);
        if(item && (item!=w.item || pack!=v)) {
            conflict=true; family=0;
            return;
        }
        item=w.item; pack=v;
        const auto k=colourKey(item,pack);
        auto it=std::lower_bound(std::begin(bodyColours),std::end(bodyColours),k,
            [](const BodyColour& t,uint64_t key){return colourKey(t.item,t.variant)<key;});
        if(it!=std::end(bodyColours) && it->item==item && it->variant==pack && it->lower==lower)
            family=it->family;
    }
};

struct Profile { int tier = -1, hair = 0; unsigned trial = 0; };
std::map<uint64_t,Profile> g_profiles;
util::Ini g_profileIni;
std::wstring profilePath() { return util::dataDir() + L"nudeplus_profiles.ini"; }
std::string prefix(uint64_t id) { return util::fmt("%016llx.",(unsigned long long)id); }
Profile profile(uint64_t id) {
    const auto it = g_profiles.find(id);
    if (it != g_profiles.end()) return it->second;
    const auto key = prefix(id);
    Profile p;
    p.tier = std::clamp(g_profileIni.geti(key+"tier",-1),-1,3);
    p.hair = std::clamp(g_profileIni.geti(key+"hair",0),0,3);
    return p;
}

uint64_t fingerprint(const Ped& p, const std::vector<metaped::Worn>& worn, Snapshot* s) {
    uint32_t head=0, upper=0, lower=0, skin=0;
    for (const auto& w:worn) {
        switch(w.cat) {
        case 0x378AD10Cu: case 0xC43CD230u: case 0x61326BC9u: head=w.item; break;
        case 0x3817131Du: case 0xCFDFF07Du: case 0x71D870ADu: upper=w.item; break;
        case 0x44925BFDu: case 0x4B894C48u: case 0xA684DF51u: lower=w.item; break;
        case 0x2B7F9BC8u: skin=w.item; break;
        }
    }
    if (s) { s->head=head; s->skin=skin; }
    uint64_t h=game::modelOf(p);
    if(!head || !h) return 0;
    for (uint32_t v:{head,upper,lower,skin}) h=(h^v)*1099511628211ull;
    return h ? h : 1;
}

constexpr uint64_t maleSources[] = {0x2A48446C69F9D5FAull,0x1AC332332A7E7C3Full,0x81379303F4ECADD1ull,0x2B7C732FAAC1D224ull};
constexpr uint32_t kModelAlt=0x339EBDBAu;
struct NativeStyle { uint32_t head,skin,lower,upper,male,pack,nipple,areola,hair; };
constexpr NativeStyle originalStyles[]={
#include "nudeplus_styles.inc"
};
const NativeStyle* nativeStyle(const Snapshot& s) {
    if(!s.stockPacks || !s.head || !s.skin || !s.lowerItem || !s.upperItem) return nullptr;
    auto it=std::lower_bound(std::begin(originalStyles),std::end(originalStyles),s.head,
        [](const auto& r,uint32_t h){return r.head<h;});
    for(;it!=std::end(originalStyles) && it->head==s.head;++it)
        if(it->skin==s.skin && it->upper==s.upperItem && it->lower==s.lowerItem) return it;
    return nullptr;
}
bool localHair(uint32_t item) {
    switch(item) {
    case 0x1058A252u: case 0x87F58D72u: case 0x3ABED547u: case 0x7E843F4Du:
    case 0xD3D9803Du: case 0x5A0A328Bu: case 0xAB811A72u: case 0x76978833u:return true;
    default:return false;
    }
}
bool otherBodyHair(uint32_t item) {
    switch(item) {
    case 0xA40E9906u:case 0xB1DFB4A8u:case 0x9635E229u:case 0xD37E3406u:
    case 0xA645D992u:case 0xD770593Cu:case 0x6EDD85EFu:case 0xD2960A0Au:
    case 0x7A2EC2B0u:case 0x3E54A1EBu:case 0x5780E79Bu:case 0x8017B3C4u:return true;
    default:return false;
    }
}

bool tanSlot(uint32_t c) {
    return c==0xDAFC38D7u || c==0x7DEF79EAu || c==0x0CAF711Bu || c==0xD5BF26C2u;
}
// Read legacy slots for ownership and exact restoration only. Never choose or
// request additional skin overlays, even for a missing slot or a refreshed ped.
TierResult resolveTier(const Ped& p, Snapshot& s, const std::vector<metaped::Worn>& worn) {
    using Src=ColourSource;
    LayerColour upper,lower;
    const auto* state=stateOf(p);
    int original=-1,originalUpper=-1;
    for(const auto& w:worn) {
        switch(w.cat) {
        case 0x3817131Du: case 0xCFDFF07Du: case 0x71D870ADu: upper.add(w,false); break;
        case 0x44925BFDu: case 0x4B894C48u: case 0xA684DF51u: lower.add(w,true); break;
        }
    }
    s.upperItem=upper.item; s.lowerItem=lower.item;
    s.stockPacks=!upper.conflict && !lower.conflict && upper.pack==kPackBase && lower.pack==kPackBase;
    for(const auto& w:worn) {
        if(w.cat==0x378AD10Cu || w.cat==0xC43CD230u || w.cat==0x61326BC9u || w.cat==0x2B7F9BC8u)
            if(wornVariant(w)!=kPackBase || w.item!=(w.cat==0x2B7F9BC8u?s.skin:s.head)) s.stockPacks=false;
        if(tanSlot(w.cat) && !addedIn(state,s.identity,w))s.tanReserved=true;
        if(w.cat==kCatPubicShort && w.item) s.hairSharedOccupied=true;
        if(w.item && categoryHasDetail(w.cat,Detail::PubicHair) && !localHair(w.item) &&
           (w.cat!=kCatPubicShort || !otherBodyHair(w.item))) s.hairUncertain=true;
    }
    auto stock=[&](const metaped::Worn& w) {
        if(tanSlot(w.cat))s.tanReserved=true;
        if(addedIn(state,s.identity,w)) return;
        constexpr uint32_t male[]={kItemMaleCauGenitals,kItemMaleBlkGenitals,kItemMaleTanGenitals,kItemMaleFairGenitals};
        constexpr uint32_t female[]={kItemLightCauGenitals,kItemDeepBrownGenitals,kItemOliveGenitals,kItemFairAsianGenitals};
        constexpr uint32_t top[]={kItemMandyNipples,kItemDeepBrownNipples,kItemOliveNipples,kItemFairAsianNipples};
        for(int i=0;i<4;++i) {
            if(s.sex==Sex::Male && w.cat==kCatMaleGenitals && w.item==male[i]) original=i;
            if(s.sex==Sex::Female && w.cat==kCatFemaleGenitals && w.item==female[i]) original=i;
            if(s.sex==Sex::Female && w.cat==kCatNipples && w.item==top[i]) originalUpper=i;
        }
    };
    if(state && state->identity==s.identity) for(const auto& w:state->owned) stock(w);
    for(const auto& w:worn) if(w.cat==kCatMaleGenitals || w.cat==kCatFemaleGenitals || w.cat==kCatNipples) stock(w);
    s.bodyFamily=lower.family ? lower.family : upper.family ? upper.family : shadeOf(s.skin);
    s.upperFamily=upper.family;
    auto pick=[&](int t,Src source) {
        s.colourSource=source;
        s.upperTier=Tier(t);
        if(s.sex==Sex::Female && s.character==Character::Generic && source!=Src::Manual) {
            // Areolas have no unique reverse colour mapping. Never infer skin
            // from an overlay or hair. Both upper details use the upper body.
            if(originalUpper>=0) s.upperTier=Tier(originalUpper);
            else if(upper.family) {
                s.upperTier=Tier(colourTier(s.sex,upper.family));
                if(const auto* row=nativeStyle(s);row && row->nipple) {
                    constexpr uint32_t ids[]={kItemMandyNipples,kItemDeepBrownNipples,kItemOliveNipples,kItemFairAsianNipples};
                    for(int i=0;i<4;++i)if(ids[i]==row->nipple)s.upperTier=Tier(i);
                }
            }
        }
        return TierResult{Tier(t),source!=Src::Fallback,source==Src::Fallback};
    };
    if(s.character!=Character::Generic) {
        const int dedicated=s.character==Character::Lucia?2:s.character==Character::Vicki?3:0;
        return pick(dedicated,Src::Personal);
    }
    const int overrideTier=profile(s.identity).tier;
    if(overrideTier>=0) return pick(overrideTier,Src::Manual);
    const int fallback=clampTier(manualTier);
    if(!autoSkin) return pick(fallback,Src::Manual);
    if(original>=0) return pick(original,Src::Original);
    if(s.sex==Sex::Male && upper.family && lower.family && s.stockPacks)
        for(const auto& r:originalColours)
            if(r.head==s.head && r.skin==s.skin && r.lower==lower.item && r.upper==upper.item)
                return pick(r.tier,Src::Outfit);
    if(lower.family) return pick(colourTier(s.sex,lower.family),Src::Lower);
    if(upper.family) return pick(colourTier(s.sex,upper.family),Src::Upper);
    if(originalUpper>=0) return pick(originalUpper,Src::Upper);
    if(const int f=shadeOf(s.skin)) return pick(colourTier(s.sex,f),Src::NativeBase);
    if(s.sex==Sex::Female) {
        const int t=nudeplusFemaleTier(s.head);
        if(t>=0) return pick(t,Src::Head);
    }
    if(s.sex==Sex::Male) {
        for(int i=0;i<4;++i) if(game::modelOf(p)==maleSources[i]) return pick(i,Src::Model);
    }
    return pick(fallback,Src::Fallback);
}

struct Pick {
    uint32_t item = 0;
    uint32_t pack = kPackBase;
};

struct Palette {
    Pick detail[kDetailCount];
};

Pick pickOf(uint32_t item, uint32_t pack = kPackBase) { return Pick{item, pack}; }

Palette paletteFor(Sex sex, Character ch, Tier tier, Tier upperTier=Tier::Unknown) {
    Palette pal{};
    if (sex == Sex::Female) {
        // Lucia: her story set (ALL FOUR are her own, even though the census also lists them as an item).
        if (ch == Character::Lucia) {
            pal.detail[int(Detail::Nipples)] = pickOf(kItemLuciaNipples);
            pal.detail[int(Detail::Areolas)] = pickOf(kItemLuciaAreolas);
            pal.detail[int(Detail::Genitals)] = pickOf(kItemLuciaGenitals);
            pal.detail[int(Detail::PubicHair)] = pickOf(kItemFemalePubic);
            return pal;
        }
        // Mandy: her own tone-matched nipples and genitals; areola and pubic hair by her (light) tone (the plan).
        if (ch == Character::Mandy) {
            pal.detail[int(Detail::Nipples)] = pickOf(kItemMandyNipples);
            pal.detail[int(Detail::Areolas)] = pickOf(kItemLightAreolas);
            pal.detail[int(Detail::Genitals)] = pickOf(kItemLightCauGenitals, kPackBase);  // Mandy's own look = Base
            pal.detail[int(Detail::PubicHair)] = pickOf(kItemFemalePubic);
            return pal;
        }
        // Vicki: her own nipples, areolas, stage skin and genitals.  She has no separate pubic-hair item; the
        // plan asks for every woman to have it, so a missing one is filled with the shared female short hair.
        if (ch == Character::Vicki) {
            pal.detail[int(Detail::Nipples)] = pickOf(kItemVickiNipples);
            pal.detail[int(Detail::Areolas)] = pickOf(kItemVickiAreolas);
            pal.detail[int(Detail::StageSkin)] = pickOf(kItemVickiStageSkin);
            pal.detail[int(Detail::Genitals)] = pickOf(kItemVickiGenitals);
            pal.detail[int(Detail::PubicHair)] = pickOf(kItemFemalePubic);
            return pal;
        }
        // Generic female: BBC's four stripper tiers (undress.rs detect_ambient_female_profile_from_worn).
        const int t = clampTier(int(tier));
        static const uint32_t kNipples[kTierCount] = {kItemMandyNipples, kItemDeepBrownNipples, kItemOliveNipples, kItemFairAsianNipples};
        static const uint32_t kAreolas[kTierCount] = {kItemLightAreolas, kItemDeepBrownAreolas, kItemOliveAreolas, kItemOliveAreolas};
        static const uint32_t kGenitals[kTierCount] = {kItemLightCauGenitals, kItemDeepBrownGenitals, kItemOliveGenitals, kItemFairAsianGenitals};
        static const uint32_t kGenitalPack[kTierCount] = {kPackV2, kPackV2, kPackV4, kPackV2};
        const int upper=upperTier==Tier::Unknown ? t : clampTier(int(upperTier));
        pal.detail[int(Detail::Nipples)] = pickOf(kNipples[upper]);
        pal.detail[int(Detail::Areolas)] = pickOf(kAreolas[upper]);
        pal.detail[int(Detail::Genitals)] = pickOf(kGenitals[t], kGenitalPack[t]);
        pal.detail[int(Detail::PubicHair)] = pickOf(kItemFemalePubic);
        return pal;
    }
    if (sex == Sex::Male) {
        if (ch == Character::Jason) {
            pal.detail[int(Detail::Genitals)] = pickOf(kItemJasonGenitals);
            pal.detail[int(Detail::PubicHair)] = pickOf(kItemMalePubic);
            return pal;
        }
        const int t = clampTier(int(tier));
        static const uint32_t kMaleGenitals[kTierCount] = {kItemMaleCauGenitals, kItemMaleBlkGenitals, kItemMaleTanGenitals, kItemMaleFairGenitals};
        pal.detail[int(Detail::Genitals)] = pickOf(kMaleGenitals[t]);  // all four are Base (BBC MaleNudeProfile)
        pal.detail[int(Detail::PubicHair)] = pickOf(kItemMalePubic);
        return pal;
    }
    return pal;
}

// ---- async loading / wearing helpers (worker fiber only) -----------------------------------------------------
struct LoadSlot {
    metaped::PieceKey key;
    bool loaded = false;
    bool refused = false;
};

void prepLods(LoadSlot& s) { s.key.hi = (s.key.hi & ~kLodMask) | kLodAll; }

void waitLoad(const Ped& p, const std::vector<LoadSlot*>& slots, double limit) {
    const double t0 = util::now();
    double nextAsk = 0;
    for (;;) {
        bool all = true;
        for (LoadSlot* s : slots) {
            if (s->loaded || s->refused) continue;
            const int r = metaped::pieceLoaded(s->key);
            if (r == 1) { s->loaded = true; continue; }
            if (r < 0) { s->refused = true; continue; }
            all = false;
        }
        if (all || util::now() - t0 >= limit || !game::exists(p)) break;
        if (util::now() >= nextAsk) {
            for (LoadSlot* s : slots)
                if (!s->loaded && !s->refused) {
                    std::string why;
                    s->refused=!metaped::requestPiece(s->key,&why);
                    if(s->refused || verboseLog) util::log("nudeplus: request %08X accepted=%d %s",uint32_t(s->key.lo),!s->refused,why.c_str());
                }
            nextAsk = util::now() + 1.0;
        }
        WAIT(0);
    }
}

}  // namespace

// ---- public, UI-fiber-safe queries --------------------------------------------------------------------------
bool supported(std::string* why) { return metaped::canWear(why); }

Sex sexOf(const Ped& p) {
    if(!game::exists(p) || !game::isPed(p) || !PED::IS_PED_HUMAN(p))return Sex::Unknown;
    const char body=wearlook::registeredBody(game::modelOf(p));
    if(PED::IS_PED_MALE(p))return body=='m'?Sex::Male:Sex::Unknown;
    return body=='f'?Sex::Female:Sex::Unknown;
}

Character characterOf(const Ped& p) { return inspect(p).character; }

bool detailApplicable(Sex sex, Character ch, Detail d) {
    if (sex == Sex::Female) {
        if (d == Detail::StageSkin) return ch == Character::Vicki;
        return d == Detail::Nipples || d == Detail::Areolas || d == Detail::Genitals || d == Detail::PubicHair;
    }
    if (sex == Sex::Male) return d == Detail::Genitals || d == Detail::PubicHair;
    return false;
}

const char* detailName(Detail d) {
    switch (d) {
    case Detail::Nipples: return "nipples";
    case Detail::Areolas: return "areolas";
    case Detail::StageSkin: return "stage skin";
    case Detail::Genitals: return "genitals";
    case Detail::PubicHair: return "pubic hair";
    case Detail::TanUpper:return "upper tan";
    case Detail::TanLower:return "lower tan";
    default: return "detail";
    }
}

const char* text(Result r) {
    switch (r) {
    case Result::Ok: return "ok";
    case Result::Disabled: return "disabled";
    case Result::Unsupported: return "unsupported";
    case Result::NoPed: return "no ped";
    case Result::NoGender: return "gender unknown";
    case Result::NothingToDo: return "nothing to do";
    case Result::Failed: return "failed";
    case Result::Partial: return "partial";
    case Result::Busy: return "busy";
    default: return "failed";
    }
}

int nativeShade(uint32_t item) { return shadeOf(item); }
static Snapshot inspectRows(const Ped& p,std::vector<metaped::Worn>& worn,bool haveRows=false) {
    Snapshot s;
    s.autoSkin = autoSkin;
    s.details.resize(kDetailCount);
    for (int i = 0; i < kDetailCount; ++i) s.details[size_t(i)].kind = Detail(i);
    if (!game::exists(p)) { s.why = "no such ped"; return s; }

    s.sex=sexOf(p);
    if(s.sex==Sex::Unknown){s.why="未确认标准体型，或人物性别与模型记录冲突";return s;}
    std::string why;
    if ((!haveRows && !metaped::worn(p, &worn, &why)) || worn.empty()) { s.why = why.empty() ? "can't read the look" : why; return s; }
    s.readOk = true;
    s.character = characterFrom(p, worn);

    s.identity = fingerprint(p,worn,&s);
    if(!s.identity){s.readOk=false;s.why="头部或人物记录尚未就绪";return s;}
    s.autoSkin = autoSkin && profile(s.identity).tier < 0;
    const TierResult tr = resolveTier(p,s,worn);
    s.tier = tr.tier;
    s.tierKnown = tr.known;
    s.tierFallback = tr.fallback;
    using Src=ColourSource;
    s.approximate=s.colourSource==Src::Fallback || s.colourSource==Src::Head || s.colourSource==Src::Model ||
        s.colourSource==Src::Upper || s.colourSource==Src::NativeBase ||
        (s.colourSource==Src::Lower && (s.bodyFamily==6 || s.bodyFamily==(s.sex==Sex::Male?3:1) ||
            (s.sex==Sex::Female && (s.upperFamily==1 || s.upperFamily==6 || !s.upperFamily))));

    const auto* prior=stateOf(p);
    int missing = 0;
    for (int i = 0; i < kDetailCount; ++i) {
        DetailView& dv = s.details[size_t(i)];
        dv.kind = Detail(i);
        dv.applicable = detailApplicable(s.sex, s.character, dv.kind);
        for (const metaped::Worn& w : worn) {
            if (!w.item || !categoryHasDetail(w.cat, dv.kind)) continue;
            if(dv.kind==Detail::PubicHair && !localHair(w.item)) continue;
            if (dv.kind == Detail::Genitals && w.cat != (s.sex==Sex::Male ? kCatMaleGenitals : kCatFemaleGenitals)) continue;
            if (!dv.present) {
                dv.present = true;
                dv.item = w.item;
                dv.category = w.cat;
                dv.variant = wornVariant(w);
                dv.ours = addedIn(prior,s.identity,w);
            }

        }
        if (dv.applicable && !dv.present) ++missing;
    }
    s.missing = missing;

    s.nude = metaped::planWorn(worn,true).requested.empty();
    return s;
}
Snapshot inspect(const Ped& p) {
    std::vector<metaped::Worn> rows;
    return inspectRows(p,rows);
}

bool complete(const Ped& p, std::string* why) {
    const Snapshot s = inspect(p);
    if (!s.readOk) {
        if (why) *why = s.why;
        return false;
    }
    if (s.missing == 0) {
        if (why) why->clear();
        return true;
    }
    if (why) {
        std::string names;
        for (const DetailView& dv : s.details) {
            if (!dv.applicable || dv.present) continue;
            if (!names.empty()) names += ", ";
            names += detailName(dv.kind);
        }
        *why = "missing " + names;
    }
    return false;
}

int clothingCount(const Ped& p) {
    metaped::StripResult r;
    if (!metaped::readPlan(p,true,&r) || r.seen.empty()) return -1;
    return int(r.requested.size());
}

bool isNude(const Ped& p, std::string* why) {
    metaped::StripResult r;
    return metaped::readPlan(p,true,&r,why) && !r.seen.empty() && r.requested.empty();
}

bool canUndo(const Ped& p) {
    const PedState* st = stateOf(p);
    return st && (st->unsettled || !st->added.empty() || st->sized);
}

bool canDressBack(const Ped& p) {
    const PedState* st = stateOf(p);
    return st && !st->savedClothes.empty();
}

bool ours(const Ped& p, const metaped::Worn& w) {
    const auto* st = stateOf(p);
    if (!st || !isDetailCategory(w.cat)) return false;
    // The game allocates new component definitions on every composed look.
    // The ped, appearance identity, category, item and variant survive it.
    return addedIn(st,st->identity,w) && st->identity==identityOf(p);
}

bool safeScene() {
#if defined(_WIN32) && defined(_MSC_VER)
    return !STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() && CAM::IS_SCREEN_FADED_IN() &&
           CAM::IS_GAMEPLAY_CAM_RENDERING() && weatherfix::missionNow()==0 && !wearlook::active();
#else
    return true;
#endif
}
bool eligible(const Ped& p,std::string* why) {
    auto reject = [&](const char* msg){ if(why)*why=msg; return false; };
    if (!game::exists(p) || !game::isPed(p) || PED::IS_PED_DEAD_OR_DYING(p,TRUE) || !PED::IS_PED_HUMAN(p))
        return reject("目标不是可操作的存活人物");
    if(sexOf(p)==Sex::Unknown) return reject("体型没有匹配的细节，未改动");
    if (wearlook::lookOn(p)) return reject("外观由其他功能保持，请先还原外观");
    return true;
}

uint64_t identityOf(const Ped& p) {
    std::vector<metaped::Worn> w;
    return game::exists(p) && metaped::worn(p,&w,nullptr) && !w.empty() ? fingerprint(p,w,nullptr) : 0;
}
int profileTier(const Ped& p) { return profile(identityOf(p)).tier; }
int profileHair(const Ped& p) { return profile(identityOf(p)).hair; }
void setTier(const Ped& p,int tier) {
    if(const auto id=identityOf(p)) { auto v=profile(id); v.tier=std::clamp(tier,-1,3); g_profiles[id]=v; }
}
void setHair(const Ped& p,int hair) {
    if(const auto id=identityOf(p)) { auto v=profile(id); v.hair=std::clamp(hair,0,3); g_profiles[id]=v; }
}
void rememberProfile(const Ped& p) {
    const auto s=inspect(p);
    if (!s.readOk || !eligible(p)) return;
    const auto pr=profile(s.identity);
    const auto key=prefix(s.identity);
    g_profileIni.seti(key+"tier",pr.tier);
    g_profileIni.seti(key+"hair",pr.hair);
    const bool sizes=bodyshape::sizeRemember(p);
    const bool saved=g_profileIni.save(profilePath(),"# Nude Plus profiles\n");
    util::notify(saved?(sizes?"已记住当前人物的设置":"肤色和款式已保存，大小保存失败"):
                       (sizes?"肤色和款式保存失败":"档案写入失败"));
}
void resetProfile(const Ped& p) {
    g_profiles.erase(identityOf(p));
    bodyshape::sizeRestore(p);
}
void tryProfile(const Ped& p) {
    const auto s=inspect(p);
    if (!s.readOk || !eligible(p) || s.character!=Character::Generic) return;
    auto pr=profile(s.identity);
    ++pr.trial;
    pr.hair=1+(pr.hair?pr.hair:appearance::hairStyle(s.identity))%3;
    g_profiles[s.identity]=pr;
    if(s.sex==Sex::Male) bodyshape::sizeAuto(p,s.identity^pr.trial);
}
bool busy() { return g_pending > 0 || jobs::busy(); }
Result lastResult() { return g_lastResult; }
std::string lastMessage() { return g_lastMessage; }
unsigned long long revision() { return g_revision; }
size_t pendingJobs() { return g_pending > 0 ? size_t(g_pending) : 0; }

namespace {
struct Need {
    Detail kind;
    Pick pick;
    LoadSlot load;
    bool original=false, sent=false, observed=false, rebind=false, selected=false;
    metaped::Worn rejected{}; // first post-dispatch read only, never becomes a saved addition
};
struct Attempt {
    uint64_t id=0;
    int look=-1;
    Ped target{};
    bool submitted=false, changed=false, checked=false, conflict=false;
    std::vector<metaped::Worn> candidate;
    Snapshot verified;
    size_t first=0;
    double deadline=0;
    double sliceStart=0;
    bool substitute=false;
    bool newSave=false, automatic=false, self=false, strip=false, gearOnly=false;
    std::vector<Need> needs;
    std::vector<SavedPiece> clothes;
    std::vector<metaped::Worn> before;
    std::string why;
};
// The wardrobe serializes workers. Keep no map references across WAIT.
Attempt attempt;
bool sameTarget(const Ped& p,const Attempt& a) {
    return p==a.target && (a.self == (game::me()==p)) && a.id && identityOf(p)==a.id;
}
// Check at observation, dispatch and after every yield during preparation.
bool keepScene(const Ped& p) {
    if(!safeScene()) return false;
#if defined(_WIN32) && defined(_MSC_VER)
    if(INTERIOR::GET_INTERIOR_FROM_ENTITY(game::me())!=0 ||
       PED::IS_PED_RAGDOLL(p) || (game::nativeOk(0x0D0FF113D58B1E2Aull) && TASK::IS_PED_GETTING_UP(p))) return false;
#endif
    return true;
}
bool permitted(const Ped& p,const Attempt& a) {
    return p==a.target && enabled && a.self==(game::me()==p) && eligible(p) &&
           (a.automatic ? (wardrobe::keeping(p) && keepScene(p)) : safeScene());
}
bool active(const Ped& p,const Attempt& a) {
    return permitted(p,a) && a.id && identityOf(p)==a.id;
}
bool current(const Ped& p,const Attempt& a,std::vector<metaped::Worn>& rows) {
    return permitted(p,a) && a.id && metaped::worn(p,&rows,nullptr) && !rows.empty() &&
           fingerprint(p,rows,nullptr)==a.id;
}
bool matches(const metaped::Worn& w,const metaped::Worn& x) {
    return w.cat==x.cat && w.item==x.item &&
        wornVariant(w)==wornVariant(x);
}
std::vector<uint64_t> sourcesFor(const Snapshot& s,const Need& n) {
    const auto item=n.pick.item;
    if(n.kind==Detail::PubicHair) {
        if(s.sex==Sex::Male && item!=kItemMalePubic)
            return {0x121F5C184679ADE1ull,0xEFF0471ECD97C00Eull,maleSources[item==0xAB811A72u?1:0]};
        if(s.sex==Sex::Female && item!=kItemFemalePubic) return {0x0C336006DF2628F4ull,kModelLucia};
    }
    if (s.sex==Sex::Male) {
        const uint32_t ids[]={kItemMaleCauGenitals,kItemMaleBlkGenitals,kItemMaleTanGenitals,kItemMaleFairGenitals};
        for(int i=0;i<4;++i) if(item==ids[i]) return {maleSources[i],0xEFF0471ECD97C00Eull};
        return {kModelJason};
    }
    constexpr uint64_t light=0x60C2ED33168CA0ABull, tones=0x0C336006DF2628F4ull;
    if(item==kItemVickiGenitals) return {0x701B45ECE9EEF895ull};
    if(item==kItemVickiNipples || item==kItemVickiAreolas || item==kItemVickiStageSkin) return {kModelVicki};
    if(n.kind==Detail::PubicHair || s.character==Character::Lucia) return {kModelLucia};
    if(n.pick.pack==kPackBase && (item==kItemMandyNipples || item==kItemLightCauGenitals || item==kItemLightAreolas))
        return {light,tones,kModelLucia};
    if(n.kind==Detail::Areolas)return {tones,0x56B067BC55B53E42ull,light};
    return {tones,kModelLucia};
}
constexpr uint32_t kPackV3=0x8F1D1955u;
struct FemaleVariant {uint32_t head,skin,lower,upper,item,mask;};
constexpr FemaleVariant femaleVariants[]={
#include "nudeplus_female_variants.inc"
};
Pick femaleShape(const Snapshot& s,Pick fallback) {
    if(!s.autoSkin || !s.stockPacks || !s.identity || !s.skin)return fallback;
    uint32_t choices=0;
    for(const auto& r:femaleVariants) {
        if(r.item!=fallback.item || r.lower!=s.lowerItem || r.upper!=s.upperItem)continue;
        if(r.head==s.head && r.skin==s.skin) {choices=r.mask;break;}
        choices|=r.mask;
    }
    if(!choices)return fallback;
    constexpr uint32_t packs[]={kPackV2,kPackV3,kPackV4};
    unsigned count=0;
    for(unsigned i=0;i<3;++i)if(choices&(1u<<i))++count;
    if(!count)return fallback;
    auto which=appearance::draw(s.identity,27)%count;
    for(unsigned i=0;i<3;++i)if((choices&(1u<<i)) && !which--)return pickOf(fallback.item,packs[i]);
    return fallback;
}

// Distinct retail presets attested with each upper-body palette. The player
// may override the palette. A verified native outfit outranks generated style.
Pick styleFor(const Snapshot& s,Detail kind,Pick fallback) {
    const auto pr=profile(s.identity);
    if(kind==Detail::PubicHair) {
        const bool male=s.sex==Sex::Male;
        if(!pr.hair && s.character!=Character::Generic && (male || !s.hairSharedOccupied))return fallback;
        if(!pr.hair) if(auto* a=nativeStyle(s);a && a->hair && (a->male!=0)==male)
            return pickOf(a->hair);
        if(!pr.hair) if(auto r=nativeStyle(s);r && r->hair) {
            const bool forMale=r->hair==0xAB811A72u || r->hair==0xD3D9803Du || r->hair==0x5A0A328Bu;
            if(forMale==male)return pickOf(r->hair);
        }
        int hair=pr.hair ? pr.hair : appearance::hairStyle(s.identity);
        constexpr uint32_t female[]={0x7E843F4Du,kItemFemalePubic,0x3ABED547u};
        constexpr uint32_t men[]={0xAB811A72u,0xD3D9803Du,0x5A0A328Bu};
        if(!male && s.hairSharedOccupied && hair==2) hair=appearance::draw(s.identity,12)&1?1:3;
        return pickOf((male?men:female)[hair-1]);
    }
    if(s.character!=Character::Generic) return fallback;
    const NativeStyle* native=s.autoSkin?nativeStyle(s):nullptr;
    if(s.sex==Sex::Male && kind==Detail::Genitals) {
        if(native && native->male==fallback.item) return pickOf(fallback.item,native->pack);
        // Do not infer anatomy from skin, name or measurements. Only use
        // retail shapes attested on exactly the same Base lower and material.
        if(s.stockPacks && s.colourSource!=ColourSource::Fallback && appearance::draw(s.identity,17)%3==0 &&
            std::any_of(std::begin(originalStyles),std::end(originalStyles),[&](const auto& r){
                return r.lower==s.lowerItem && r.male==fallback.item && r.pack==kModelAlt;
            }))
            return pickOf(fallback.item,kModelAlt);
    }
    if(s.sex!=Sex::Female)return fallback;
    if(kind==Detail::Genitals)return femaleShape(s,fallback);
    if(kind==Detail::Nipples && native && native->nipple) return pickOf(native->nipple);
    if(kind==Detail::Areolas) {
        const auto& anchor=s.details[int(Detail::Nipples)];
        if(native && native->areola && (!anchor.present || !native->nipple || anchor.item==native->nipple))
            return pickOf(native->areola);
        if(!s.upperFamily && s.colourSource==ColourSource::Fallback)return fallback;
        if(s.upperFamily==1 && s.autoSkin)return pickOf(kItemVickiAreolas);
        const auto v=appearance::draw(s.identity,19);
        switch(int(s.upperTier)) {
        case 0: {constexpr uint32_t light[]={0xBA216314u,0x5B0D65BEu,0x7998A2D4u,0xB6EB5CA8u};return pickOf(light[v%4]);}
        case 1: {constexpr uint32_t brown[]={0xB3ACD627u,0xB3339615u,0xC66BFBA5u,0x7998A2D4u};return pickOf(brown[v%4]);}
        case 2: {constexpr uint32_t olive[]={0x7998A2D4u,0xB3339615u,0xC66BFBA5u,0xB3ACD627u};return pickOf(olive[v%4]);}
        case 3: {constexpr uint32_t warm[]={0xB6EB5CA8u,0xC66BFBA5u,0xB3ACD627u};return pickOf(warm[v%3]);}
        }
    }
    return fallback;
}

bool preload(const Ped& p,const Snapshot& s,Attempt& a) {
    const auto pal=paletteFor(s.sex,s.character,s.tier,s.upperTier);
    const auto owned=stateFor(p).owned;
    const double deadline=util::now()+16.;
    // A verified snapshot covers consecutive key lookups on this fiber.
    // A cold donor can yield internally, so revalidate immediately on return.
    auto load=[&](Need& n,const std::vector<uint64_t>& donors,std::string& why) {
        if(util::now()-a.sliceStart>kPrepareSlice) {
            WAIT(0);
            a.sliceStart=util::now();
            if(!active(p,a))return false;
        }
        bool yielded=false;
        const bool ok=wardrobe::ensureDetailKit(p,n.pick.item,n.pick.pack,donors,&n.load.key,&why,&yielded);
        if(yielded) {
            a.sliceStart=util::now();
            if(!active(p,a))return false;
        }
        return ok;
    };
    if(verboseLog) util::log("nudeplus: model=%016llX head=%08X skin=%08X tier=%d fallback=%d kept_existing=%zu missing=%d shade=%d family=%d upper=%d source=%d choice=%08X estimated=%d nativeBody=%d",
        (unsigned long long)game::modelOf(p),s.head,s.skin,int(s.tier),s.tierFallback,owned.size(),s.missing,nativeShade(s.skin),
        s.bodyFamily,int(s.upperTier),int(s.colourSource),pal.detail[int(Detail::Genitals)].item,s.approximate,nativeStyle(s)!=nullptr);
    for(const auto& d:s.details) {
        if(!d.applicable || d.present) continue;
        if(d.kind==Detail::PubicHair && s.hairUncertain){a.why="未能区分现有毛发，避免覆盖";return false;}
        Need n{d.kind,styleFor(s,d.kind,pal.detail[int(d.kind)])};
        for(const auto& w:owned) {
            if(!categoryHasDetail(w.cat,d.kind)) continue;
            if(d.kind==Detail::Genitals && w.cat!=(s.sex==Sex::Male?kCatMaleGenitals:kCatFemaleGenitals)) continue;
            if(d.kind==Detail::PubicHair && !localHair(w.item))continue;
            if(!wornVariant(w)){a.why="无法确认原件变体";return false;}
            n.pick=pickOf(w.item,wornVariant(w));
            n.original=true;
            break;
        }
        std::string why;
        if(util::now()>=deadline) {a.why="套件请求超时";return false;}
        auto ready=[&]{
            auto donors=sourcesFor(s,n);
            if(n.original) {
                const auto model=game::modelOf(p);
                if(model && std::find(donors.begin(),donors.end(),model)==donors.end()) donors.insert(donors.begin(),model);
            }
            return load(n,donors,why);
        };
        bool ok=ready();
        if(!ok && !n.original && why.find("Body Layers")==std::string::npos && active(p,a) && util::now()<deadline) {
            const auto base=pal.detail[int(d.kind)];
            const bool automaticHair=d.kind==Detail::PubicHair && !profile(s.identity).hair && !s.hairSharedOccupied;
            const bool alt=d.kind==Detail::Genitals && n.pick.item==base.item && n.pick.pack!=base.pack;
            // Never cross palettes or use an unobserved warm overlay as a fallback.
            const bool alternateOverlay=d.kind==Detail::Areolas && s.upperTier!=Tier::FairAsian && s.upperFamily!=1;
            if((automaticHair || alt || alternateOverlay) && (n.pick.item!=base.item || n.pick.pack!=base.pack)) {
                util::log("nudeplus: automatic style %08X/%08X unavailable, checking %08X/%08X",n.pick.item,n.pick.pack,base.item,base.pack);
                n.pick=base;
                ok=ready();
                a.substitute|=ok;
            }
        }
        if(!ok) {
            a.why=util::fmt("%s %08X 未注册或不兼容 (%s)",zhDetail(n.kind),n.pick.item,why.c_str());
            return false;
        }
        prepLods(n.load);
        a.needs.push_back(n);
    }
    // A stock Jason may report his original item but have only the covered
    // rig. Request that exact registered variant once, in the same batch.
    // Do not change the model or count the record as a plugin addition.
    const auto& root=s.details[int(Detail::Genitals)];
    if(s.character==Character::Jason && (a.strip || s.nude) && root.present && !root.ours &&
       root.item==kItemJasonGenitals && (root.variant==kPackBase || root.variant==kModelAlt) &&
       !bodyshape::sizeSlotReady(p,0) && std::count_if(a.before.begin(),a.before.end(),[](const auto& x){
           return x.cat==kCatMaleGenitals || x.item==kItemJasonGenitals;
       })==1) {
        Need n{Detail::Genitals,pickOf(root.item,root.variant)};
        n.rebind=n.original=true;
        std::string why;
        if(load(n,{kModelJason},why)) {
            prepLods(n.load);
            a.needs.push_back(n);
        } else util::log("nudeplus: original rig remains pending (%s)",why.c_str());
    }
    if(!a.needs.empty() && !metaped::detailBatchSupported(&a.why)) return false;
    std::vector<LoadSlot*> slots;
    for(auto& n:a.needs) slots.push_back(&n.load);
    if(!slots.empty()) waitLoad(p,slots,std::min(deadline-util::now(),slots.size()==1?kLoadWaitSingle:kLoadWaitMany));
    for(const auto& n:a.needs) {
        if(verboseLog || !n.load.loaded) util::log("nudeplus: item=%08X pack=%08X hi=%08X resident=%d refused=%d original=%d",n.pick.item,n.pick.pack,
            n.load.key.hi,n.load.loaded,n.load.refused,n.original);
        if(!n.load.loaded) {
            if(n.rebind)continue;
            a.why=util::fmt("%s %08X %s",zhDetail(n.kind),n.pick.item,n.load.refused?"加载被拒绝":"加载超时");
            return false;
        }
    }
    a.needs.erase(std::remove_if(a.needs.begin(),a.needs.end(),[](const auto& n){
        return n.rebind && !n.load.loaded;
    }),a.needs.end());
    if(!active(p,a)) { a.why="目标或场景已变化"; return false; }
    for(auto& n:a.needs) {
        if(!n.original && n.kind==Detail::Genitals && n.pick.item!=kItemJasonGenitals && n.pick.item!=kItemLuciaGenitals &&
           !metaped::whitelistNudePiece(n.load.key,&a.why)) return false;
    }
    return true;
}
bool sameLook(const std::vector<metaped::Worn>&,const std::vector<metaped::Worn>&);
bool observeRows(const Ped& p,Attempt& a,std::vector<metaped::Worn>& worn) {
    if(p!=a.target || (a.self!=(game::me()==p)) || !a.id || fingerprint(p,worn,nullptr)!=a.id)return false;
    auto* st=stateOf(p);
    if(!st || st->identity!=a.id) return false;
    bool exact=true;
    // Count the original pieces that the operation did not target. A batch
    // can be accepted but silently omit e.g. an accessory from another kit.
    for(const auto& x:a.before) {
        if(a.strip && std::any_of(a.clothes.begin(),a.clothes.end(),[&](const auto& c){return c.cat==x.cat && c.item==x.item;})) continue;
        auto same=[&](const auto& w){return matches(w,x);};
        if(std::count_if(a.before.begin(),a.before.end(),same)!=std::count_if(worn.begin(),worn.end(),same))exact=false;
    }
    for(const auto& x:st->owned) {
        if(!std::any_of(worn.begin(),worn.end(),[&](const auto& w){
            return w.item==x.item && w.cat==x.cat && (!wornVariant(x) || wornVariant(x)==wornVariant(w));
        })) exact=false;
    }
    for(auto& n:a.needs) {
        if(!n.sent) continue;
        bool found=false;
        if(std::count_if(worn.begin(),worn.end(),[&](const auto& w){return w.item==n.pick.item;})>1) {
            exact=false;
            continue;
        }
        for(const auto& w:worn) {
            if(w.item!=n.pick.item || !categoryHasDetail(w.cat,n.kind)) continue;
            const auto actual=wornVariant(w);
            if(actual==n.pick.pack) {
                found=true;
                n.rejected={};
                if(!n.original && !addedIn(st,a.id,w))st->added.push_back(w);
            }
            else {
                if(!n.original && !n.observed && !found && actual &&
                   std::none_of(a.before.begin(),a.before.end(),[&](const auto& x){return x.cat==w.cat || x.item==w.item;}) &&
                   std::count_if(worn.begin(),worn.end(),[&](const auto& x){return x.item==w.item || x.cat==w.cat;})==1)
                    n.rejected=w;
                if(verboseLog)util::log("nudeplus: variant item=%08X expected=%08X actual=%08X",w.item,n.pick.pack,actual);
            }
        }
        n.observed=true;
        if(!found) {
            if(verboseLog) util::log("nudeplus: missing or mismatched item=%08X variant=%08X",n.pick.item,n.pick.pack);
            exact=false;
        }
    }
    if(!exact)return false;
    a.verified=inspectRows(p,worn,true);
    return a.verified.readOk && !a.verified.missing && (!a.strip || a.verified.nude);
}
// The caller has already saved its wardrobe snapshot. Work only on the
// temporary collection until Build accepts it. "busy" precedes allocation.
bool submit(const Ped& p,Attempt& a) {
    std::vector<uint32_t> drops;
    for(const auto& x:a.clothes)if(!containsU32(drops,x.item))drops.push_back(x.item);
    std::vector<metaped::PieceKey> keys;
    std::vector<metaped::Worn> live;
    const double limit=util::now()+1.;
    if(util::now()-a.sliceStart>kPrepareSlice)WAIT(0);
    for(;;) {
        if(!current(p,a,live) || !sameLook(a.before,live)){
            a.why="提交前人物、场景或原外观已发生变化";
            return false;
        }
        auto* st=stateOf(p);
        if(!st || st->identity!=a.id || st->recoveryPending)return false;
        keys.clear();
        for(auto& n:a.needs) {
            // Everything (including hair sharing and reserved layers) must
            // still be precisely the preflight snapshot after every yield.
            n.selected=!n.rebind || !bodyshape::sizeSlotReady(p,0);
            if(n.selected) keys.push_back(n.load.key);
        }
        if(keys.empty() && drops.empty())return true;
        const int rc=metaped::detailBatch(p,keys,&a.why,false,drops,0,&a.before);
        if(rc==2 && util::now()<limit) { WAIT(0); continue; }
        if(rc!=1 && rc!=-2) {
            if(rc==2)a.why="外观请求持续忙碌";
            else if(a.why.empty())a.why="资源已卸载或整套请求不可用";
            return false;
        }
        a.submitted=true;
        st->lastVerified.clear();
        a.deadline=util::now()+kConfirmSeconds;
        for(auto& n:a.needs)n.sent=n.selected;
        if(a.strip && !a.clothes.empty() && st->savedClothes.empty()) {
            // Persist immediately after acceptance and before the first yield.
            st->savedClothes=a.clothes;
            st->originalLook=a.look;
            st->original.clear();
            for(const auto& x:a.before)if(!addedIn(st,a.id,x))st->original.push_back(x);
            a.newSave=true;
        }
        return rc==1;
    }
}
// A third-party hat or uniform changing on the same ped is not evidence
// that our request completed. Do not claim it or roll an old outfit over it.
bool compatible(const Attempt& a,const std::vector<metaped::Worn>& live) {
    for(const auto& w:live) {
        if(std::any_of(a.before.begin(),a.before.end(),[&](const auto& x){return matches(x,w);}))continue;
        if(std::none_of(a.needs.begin(),a.needs.end(),[&](const auto& n){
            return n.sent && n.pick.item==w.item && categoryHasDetail(w.cat,n.kind);
        }))return false;
    }
    return true;
}
bool ourDelta(const Attempt& a,const std::vector<metaped::Worn>& live) {
    for(const auto& c:a.clothes)if(std::none_of(live.begin(),live.end(),[&](const auto& w){
        return w.cat==c.cat && w.item==c.item;
    }))return true;
    for(const auto& n:a.needs) if(n.sent && !n.rebind && std::any_of(live.begin(),live.end(),[&](const auto& w){
        return n.pick.item==w.item && categoryHasDetail(w.cat,n.kind);
    }))return true;
    return false;
}
bool verify(const Ped& p,Attempt& a,metaped::StripResult* result) {
    std::vector<metaped::Worn> live,previous;
    // Rebinding an already present original has no visible component delta.
    const bool delta=!a.clothes.empty() || std::any_of(a.needs.begin(),a.needs.end(),
        [](const auto& n){return n.sent && !n.rebind;});
    bool first=true;
    do {
        if(!first)WAIT(0);
        first=false;
        if(!permitted(p,a)) {a.why="目标或场景已变化，停止验证";return false;}
        if(!metaped::worn(p,&live,nullptr) || live.empty() || !fingerprint(p,live,nullptr)) {
            previous.clear();
            continue;
        }
        if(fingerprint(p,live,nullptr)!=a.id || !compatible(a,live)) {
            a.conflict=true;
            a.why="人物身份或第三方外观发生变化";
            return false;
        }
        if(a.submitted && delta && !ourDelta(a,live)) {
            previous.clear();
            continue;  // The old outfit is still visible. Never mark it as a failed variant.
        }
        a.changed=true;
        bool ok=false;
        if(a.gearOnly) {
            auto expected=a.before;
            expected.erase(std::remove_if(expected.begin(),expected.end(),[&](const auto& w){
                return std::any_of(a.clothes.begin(),a.clothes.end(),[&](const auto& x){return x.cat==w.cat && x.item==w.item;});
            }),expected.end());
            ok=sameLook(expected,live);
        } else ok=observeRows(p,a,live);
        if(!ok) {previous.clear();continue;}
        if(!a.submitted || (!previous.empty() && sameLook(previous,live))) {
            if(result) {
                auto after=metaped::planWorn(live,true);
                result->baseKept=!result->base || after.base;
                for(auto c:result->requested)
                    (containsU32(after.requested,c)?result->returned:result->removed).push_back(c);
            }
            if(auto st=stateOf(p))st->lastVerified=live;
            return a.checked=true;
        }
        previous=live;
    } while(a.submitted && util::now()<a.deadline);
    if(a.changed && !a.gearOnly && current(p,a,live) && compatible(a,live) && ourDelta(a,live) &&
       std::any_of(a.before.begin(),a.before.end(),[](const auto& w){return metaped::preserveOrnament(w.cat,w.item);})) {
        // Exceptional recovery only. Never resubmit a normal outfit.
        if(!ensureOrnaments(p,a.id,a.before,a.automatic)) {a.why="头面配件或首饰未能原样保留";return false;}
        if(current(p,a,previous) && observeRows(p,a,previous)) {
            WAIT(0);
            if(current(p,a,live) && sameLook(previous,live) && observeRows(p,a,live)){
                if(result) result->removed=result->requested;
                if(auto st=stateOf(p))st->lastVerified=live;
            return a.checked=true;
            }
        }
    }
    a.why="两次回读未确认全部项目或原有细节有变化";
    return false;
}

bool sameLook(const std::vector<metaped::Worn>& a,const std::vector<metaped::Worn>& b) {
    return a.size()==b.size() && std::is_permutation(a.begin(),a.end(),b.begin(),[](const auto& x,const auto& y){
        return x.item==y.item && x.cat==y.cat && wornVariant(x)==wornVariant(y);
    });
}
// ---- saved clothes (apply) / put clothes back ---------------------------------------------------------------
bool captureClothes(const Ped& p, const std::vector<metaped::Worn>& worn,
                    const metaped::StripResult& plan, std::vector<SavedPiece>& saved) {
    std::vector<SavedPiece> list;
    for (const metaped::Worn& w : worn) {
        if (!containsU32(plan.requested,w.cat) || metaped::preserveOrnament(w.cat,w.item)) continue;
        if (!w.item) return false;
        // One asset can populate several alt/proxy records. Preserve every
        // expected slot for readback. Deduplicate only the submitted keys.
        SavedPiece sp;
        sp.item = w.item;
        sp.cat=w.cat;
        const auto variant=wornVariant(w);
        // A generated Base key describes what the catalogue offers. It
        // cannot prove which variant was worn before the transaction.
        if(!variant)return false;
        sp.exact=true;
        if(w.keyAt>=0 && uint32_t(w.key.lo)==w.item && uint32_t(w.key.lo>>32)==variant) {
            sp.key=w.key;
            sp.haveKey=true;
        } else {
            metaped::PieceKey k;
            // The ordinary wardrobe may substitute Base. An undo must not.
            sp.haveKey=((wardrobe::buildKey(p,w.item,&k,variant) && uint32_t(k.lo>>32)==variant) ||
                        metaped::pieceKey(p,w.item,&k,nullptr,variant)) &&
                        uint32_t(k.lo)==w.item && uint32_t(k.lo>>32)==variant;
            if(sp.haveKey) sp.key=k;
            else sp.key.lo=uint64_t(w.item)|(uint64_t(variant)<<32);
        }
        list.push_back(sp);
    }
    saved.swap(list);
    return true;
}

// Only compare immutable (category, item, variant) identities. The engine
// recreates the component pointers on every full outfit publication.
using RestoreRows=std::vector<metaped::Worn>;
struct RestoreDelta {
    std::vector<metaped::PieceKey> put;
    std::vector<uint32_t> drop;
};
bool planReturn(const RestoreRows& live,const RestoreRows& target,const RestoreRows& owned,
                const std::vector<SavedPiece>& clothes,RestoreDelta& plan) {
    if(live.empty() || target.empty())return false;
    RestoreRows missing=target;
    for(const auto& w:live) {
        auto found=std::find_if(missing.begin(),missing.end(),[&](const auto& t){return matches(t,w);});
        if(found!=missing.end()){missing.erase(found);continue;}
        // Drop operates by item. Never remove a shared asset, a foreign edit,
        // a new variant of an addition, or a piece needed by the target.
        if(!w.item || !wornVariant(w) || !isDetailCategory(w.cat) ||
           std::count_if(live.begin(),live.end(),[&](const auto& r){return r.item==w.item;})!=1 ||
           std::none_of(owned.begin(),owned.end(),[&](const auto& r){return matches(r,w);}) ||
           std::any_of(target.begin(),target.end(),[&](const auto& r){return r.item==w.item;}))return false;
        plan.drop.push_back(w.item);
    }
    for(const auto& w:missing) {
        const auto pack=wornVariant(w);
        if(!w.item || !pack)return false;
        const uint64_t ref=uint64_t(w.item)|(uint64_t(pack)<<32);
        const bool saved=std::any_of(clothes.begin(),clothes.end(),[&](const auto& c){
            return c.exact && c.cat==w.cat && c.item==w.item && c.key.lo==ref;
        });
        if(!saved && !metaped::preserveOrnament(w.cat,w.item) && !isDetailCategory(w.cat))return false;
        // A single collection reference can populate multiple proxy slots.
        // Never submit a guessed pack or replace an unrelated live variant.
        if(std::any_of(live.begin(),live.end(),[&](const auto& r){return r.item==w.item;}))return false;
        auto prior=std::find_if(plan.put.begin(),plan.put.end(),[&](const auto& k){return uint32_t(k.lo)==w.item;});
        if(prior!=plan.put.end()){
            if(prior->lo!=ref)return false;
            continue;
        }
        // The collection API consumes exactly two words (item, pack), even
        // when the original record has no reusable streamer key.
        metaped::PieceKey key{};
        key.lo=ref;
        plan.put.push_back(key);
    }
    return plan.put.size()<=64 && plan.drop.size()<=64;
}

// Stream an exact, privately edited clone. No live removal, wearPiece,
// secondary outfit, or optimistic timeout retry is permitted on this path.
bool publishReturn(const Ped& p,uint64_t id,const RestoreRows& base,const RestoreRows& target,
                   const RestoreRows& owned,const std::vector<SavedPiece>& clothes,
                   bool rollback,bool& sent) {
    sent=false;
    const auto started=util::now();
    const auto object=metaped::pedObject(p);
    const bool self=p==game::me();
    const auto* st=stateOf(p);
    if(!id || !object || !st || st->identity!=id ||
       (st->ownerToken && (st->ownerToken!=object || st->wasPlayer!=self)))return false;
    RestoreDelta plan;
    if(!planReturn(base,target,owned,clothes,plan)){
        util::log("Nude Plus return stopped: ambiguous delta live=%zu target=%zu",base.size(),target.size());
        return false;
    }
    RestoreRows rows;
    auto read=[&]{
        auto* s=stateOf(p);
        return s && s->identity==id && game::exists(p) && (game::me()==p)==self &&
            metaped::pedObject(p)==object && metaped::worn(p,&rows,nullptr) &&
            !rows.empty() && fingerprint(p,rows,nullptr)==id;
    };
    const bool edit=!plan.put.empty() || !plan.drop.empty();
    std::string why;
    if(edit && !wardrobe::retainOriginalKit(p,target,&why))return false;
    const auto until=util::now()+1.;
    for(;;) {
        if(!enabled || !safeScene() || !eligible(p) || !read() || !sameLook(rows,base) ||
           (!rollback && wardrobe::keeping(p)))return false;
        if(!edit)break;
        const auto rc=metaped::detailBatch(p,plan.put,&why,true,plan.drop,0,&base);
        if(rc==2 && util::now()<until){WAIT(0);continue;} // no collection allocated
        if(rc!=1 && rc!=-2)return false;
        sent=true; // -2 means ownership may already have transferred
        break;
    }
    const auto untilRead=util::now()+kConfirmSeconds;
    int exact=0,unread=0,partial=0;
    double first=-1;
    do {
        WAIT(0);
        if(!read()){
            exact=0;++unread;
            if(!game::exists(p) || metaped::pedObject(p)!=object || (game::me()==p)!=self)break;
            continue;
        }
        if(!sameLook(rows,target)){
            exact=0;
            if(!sameLook(rows,base))++partial;
            continue;
        }
        if(first<0)first=1000.*(util::now()-started);
        if(++exact>=2)break;
    }while(util::now()<untilRead);
    util::log("Nude Plus return mode=%s submit=%d add=%zu drop=%zu original=%zu firstMs=%.1f partial=%d unread=%d exact=%d",
        rollback?"rollback":"dress",int(sent),plan.put.size(),plan.drop.size(),target.size(),first,partial,unread,exact);
    return exact>=2;
}


bool removeAdded(const Ped& p,size_t from=0) {
    auto* st=stateOf(p);
    if(!st || st->added.size()<=from) return true;
    const auto id=st->identity;
    if(identityOf(p)!=id) return false;
    std::vector<metaped::Worn> now;
    if(!metaped::worn(p,&now,nullptr) || now.empty()) return false;
    bool sent=false;
    for(size_t i=from;i<st->added.size();++i) {
        const auto& x=st->added[i];
        if(std::count_if(now.begin(),now.end(),[&](const auto& w){return w.item==x.item;})!=1) continue;
        if(std::any_of(now.begin(),now.end(),[&](const auto& w){return matches(w,x);}))
            sent|=metaped::removeItem(p,x.item,nullptr);
    }
    if(sent) WAIT(400);
    if(identityOf(p)!=id || !metaped::worn(p,&now,nullptr) || now.empty()) return false;
    st=stateOf(p);
    if(!st || st->identity!=id || st->added.size()<from) return false;
    auto& v=st->added;
    v.erase(std::remove_if(v.begin()+from,v.end(),[&](const auto& x){
        return !std::any_of(now.begin(),now.end(),[&](const auto& w){return matches(w,x);});
    }),v.end());
    return v.size()==from;
}
bool begin(const Ped& p,const std::string& who,bool strip,bool automatic) {
    init();
    attempt={};
    auto& a=attempt;
    a.sliceStart=util::now();
    a.target=p; a.self=p==game::me(); a.strip=strip; a.automatic=automatic;
    const auto s=inspectRows(p,a.before);
    auto fail=[&](std::string msg){
        if(auto* st=stateOf(p)) {
            st->retryAt=util::now()+std::min(60.,2.*(1u<<std::min(5u,st->failed)));
            ++st->failed;
        }
        finish(!automatic,Result::Failed,who+"：预检未通过，未改动衣物。"+msg);
        return false;
    };
    if(!enabled) {finish(!automatic,Result::Disabled,"全裸优化已停用");return false;}
    if(!s.readOk || !eligible(p,&a.why) || !supported(&a.why) || !safeScene())
        return fail(!a.why.empty()?a.why:!s.readOk?s.why:"当前场景不可用");
    a.id=s.identity;
    if(automatic && (!wardrobe::keeping(p) || !keepScene(p))) return false;
    if(const auto* prior=stateOf(p); prior && prior->identity==a.id) {
        if(prior->recoveryPending) {
            finish(!automatic,Result::Partial,who+"：上次恢复尚未完成，请先穿回或撤销");
            return false;
        }
        if(prior->failed && util::now()<prior->retryAt) {
            finish(!automatic,Result::Busy,who+"：上次操作失败，请稍后再试");
            return false;
        }
    }
    const auto plan=metaped::planWorn(a.before,wardrobe::isStoryCharacter(p));
    if(auto* st=stateOf(p);st && st->identity && st->identity!=a.id) {
        if(st->sized || st->recoveryPending || !st->original.empty() || !st->savedClothes.empty() || !st->added.empty()) {
            finish(!automatic,Result::Partial,who+"：人物身份发生变化，保留上次恢复记录");
            return false;
        }
        g_states.erase({p.a,p.b});
    }
    if(!stateOf(p)) {
        pruneStates();
        for(auto it=g_states.begin();it!=g_states.end() && g_states.size()>=kMaxStates;) {
            if(!it->second.sized && !it->second.recoveryPending && it->second.original.empty() && it->second.added.empty() && it->second.savedClothes.empty() && !wardrobe::keeping(it->second.ped))
                it=g_states.erase(it);
            else ++it;
        }
    }
    if(!stateOf(p) && g_states.size()>=kMaxStates) return fail("可恢复记录已满");
    auto& st=stateFor(p,&a.before);
    st.identity=a.id; st.who=who;
    if(!plan.base && !plan.bodyAssumed) {
        // A transient rebuild is not evidence of a permanently missing body.
        // No substitute body, no detail writes and no removal of the last
        // covering layer. Limit a stable outfit to its detachable equipment.
        if(!strip || plan.requested.empty() || !s.head) return fail("未确认完整身体层");
        WAIT(500);
        std::vector<metaped::Worn> stable;
        if(!current(p,a,stable) || !sameLook(stable,a.before))
            return fail("身体层或装备正在刷新");
        a.gearOnly=true;
    }
    auto& owner=stateFor(p);
    a.first=owner.added.size();
    for(const auto& w:a.before) {
        if(!w.item || !isDetailCategory(w.cat) || addedIn(&owner,a.id,w)) continue;
        auto it=std::find_if(owner.owned.begin(),owner.owned.end(),[&](const auto& x){return x.cat==w.cat;});
        if(it==owner.owned.end()) owner.owned.push_back(w); else *it=w;
    }
    if(strip) {
        if(!captureClothes(p,a.before,plan,a.clothes)) return fail("无法准确区分原装备，已保留原装");
        for(const auto& w:a.before) {
            if(!w.item || std::none_of(a.clothes.begin(),a.clothes.end(),[&](const auto& x){return x.item==w.item;}))continue;
            if(metaped::preserveOrnament(w.cat,w.item) || !containsU32(plan.requested,w.cat))
                return fail("装备与保留项共用同一物品，已保留原装");
        }
        for(auto c:plan.requested) {
            if(std::none_of(a.clothes.begin(),a.clothes.end(),[&](const auto& x){return x.cat==c;}))
                return fail("无法保存完整原衣物");
        }
        if(std::any_of(a.clothes.begin(),a.clothes.end(),[](const auto& c){return !c.haveKey;})) {
            a.look=wardrobe::exactOriginalLook(p);
            if(a.look<0 && !wardrobe::isStoryCharacter(p)) return fail("原衣物没有可用钥匙，也未确认相同的整套外观");
            if(!active(p,a)) return fail("目标已变化");
        }
    }
    if(!a.gearOnly && !preload(p,s,a)) return fail(a.why);
    if(util::now()-a.sliceStart>kPrepareSlice) {
        WAIT(0);
        a.sliceStart=util::now();
        if(!active(p,a))return fail("预载后人物或场景已变化");
    }
    if(!a.needs.empty() || !a.clothes.empty()) {
        if(!wardrobe::retainOriginalKit(p,a.before,&a.why)) return fail(a.why);
    }
    // Validate before the wardrobe saves its own snapshot and again before
    // publishing if the worker yields or the engine reports busy.
    std::vector<metaped::Worn> now;
    if(!current(p,a,now) || !sameLook(a.before,now))return fail("加载期间外观或场景已变动");
    return true;
}
// Remember outstanding work on the actual owner, not just the worker's
// scratch attempt. Concurrent edits and old/clothed reads never qualify.
void rememberPending(const Ped& p,const Attempt& a) {
    auto it=g_states.find({p.a,p.b});
    if(it==g_states.end() || it->second.identity!=a.id || !a.submitted)return;
    auto& st=it->second;
    st.bare=false;
    st.recoveryPending=true;
    st.unsettled=std::make_shared<Attempt>(a);
    st.unsettled->candidate.clear();
    st.retryAt=util::now()+.5;
}
bool settlePending(const Ped& p,PedState& st) {
    if(!st.unsettled)return true;
    auto& a=*st.unsettled;
    std::vector<metaped::Worn> live;
    if(a.target!=p || a.self!=(game::me()==p) || !eligible(p) || !safeScene() ||
       !metaped::worn(p,&live,nullptr) || fingerprint(p,live,nullptr)!=a.id ||
       !compatible(a,live) || !ourDelta(a,live)) {
        a.candidate.clear();
        return false;
    }
    if(a.candidate.empty() || !sameLook(a.candidate,live)){
        a.candidate=live;
        return false;
    }
    if(a.gearOnly) {
        auto expected=a.before;
        expected.erase(std::remove_if(expected.begin(),expected.end(),[&](const auto& w){
            return std::any_of(a.clothes.begin(),a.clothes.end(),[&](const auto& x){return x.cat==w.cat && x.item==w.item;});
        }),expected.end());
        if(!sameLook(expected,live))return false;
    } else if(!observeRows(p,a,live))return false;
    st.unsettled.reset();
    st.recoveryPending=false;
    st.bare=false; // keep is stopped. The user can now undo or dress back.
    return true;
}
Result conclude(const Ped& p,const std::string& who,bool ok) {
    auto& a=attempt;
    if(!sameTarget(p,a) || !stateOf(p)) {
        rememberPending(p,a);
        return finish(!a.automatic,a.submitted?Result::Partial:Result::Failed,who+"：目标已改变，停止处理");
    }
    const auto first=a.first;
    if(ok && !a.strip)ok=submit(p,a) && verify(p,a,nullptr);
    if(ok && !a.checked)ok=false;
    if(!ok && !a.submitted) {
        // No collection was published. Never dress or remove pieces here.
        auto* owner=stateOf(p);
        if(!owner || owner->identity!=a.id || !sameTarget(p,a))
            return finish(!a.automatic,Result::Failed,who+"：提交前目标已变化，未写入");
        auto& st=*owner;
        st.retryAt=util::now()+std::min(60.,2.*(1u<<std::min(5u,st.failed)));
        ++st.failed;
        return finish(!a.automatic,Result::Failed,who+"：未提交外观，保留原装。"+a.why);
    }
    if(ok)if(auto* st=stateOf(p)){
        st->ownerToken=metaped::pedObject(p);
        st->wasPlayer=p==game::me();
        st->lookToken=wardrobe::verifiedLookId(p,st->originalLook);
    }
    if(ok && a.gearOnly) {
        if(a.automatic) wardrobe::setKeeping(p,false);
        if(auto* st=stateOf(p)) { st->bare=false; st->failed=0; }
        return finish(true,Result::Partial,who+"：缺少身体层，已移除可分离装备，保留遮挡衣物，可穿回");
    }
    bool upper=false,lower=false;
    for(const auto& n:a.needs) if(n.sent && !n.rebind) {
        lower|=n.kind==Detail::Genitals;
        upper|=n.kind==Detail::Nipples || n.kind==Detail::Areolas;
    }
    if(ok && (upper||lower) && !bodyshape::detailFit(p,sexOf(p)==Sex::Male,&a.why,upper))ok=false;
    if(ok) {
        auto& st=stateFor(p);
        st.pausedBase.clear();
        st.deferredDressUntil=0;
        st.failed=0; st.retryAt=util::now()+1.;
        const auto& s=a.verified;
        st.bare=s.readOk && s.nude;
        if(s.sex==Sex::Male && s.details[int(Detail::Genitals)].present) {
            bodyshape::sizeAuto(p,s.identity);
            st.sized=true;
        }
        else bodyshape::sizeApply(p);
        const bool waitingRig=s.sex==Sex::Male && !bodyshape::sizeSlotReady(p,0);
        return finish(!a.automatic,Result::Ok,who+"：已核对细节槽位"+(waitingRig?"（骨骼尚未就绪）":"")+(a.substitute?"（使用替代款）":"")+(s.tierFallback?"（使用备用肤色）":s.approximate?"（配色估算）":""));
    }
    std::vector<metaped::Worn> observed;
    const bool identity=sameTarget(p,a) && stateOf(p) && stateOf(p)->identity==a.id;
    const bool cleanContext=identity && metaped::worn(p,&observed,nullptr) && !observed.empty() &&
        fingerprint(p,observed,nullptr)==a.id && compatible(a,observed);
    const bool attributable=cleanContext && ourDelta(a,observed);
    if(!cleanContext || a.conflict || (!a.changed && !attributable) ||
       (a.automatic && !wardrobe::keeping(p))) {
        if(!a.changed)rememberPending(p,a);
        else if(identity)stateOf(p)->recoveryPending=true;
        if(identity)wardrobe::setKeeping(p,false);
        return finish(!a.automatic,Result::Partial,who+"：外观变更或尚未确认落地，保留恢复记录");
    }
    const bool landed=attributable && observeRows(p,a,observed);
    if(attributable)a.changed=true;
    if(a.automatic && wardrobe::keeping(p) && !keepScene(p) && landed) {
        // No component batch is in flight. Defer the readback only. The
        // old outfit must never be written over a mission outfit here.
        auto& st=stateFor(p);
        st.pausedBase.clear();
        st.pausedSelf=a.self;
        for(const auto& x:a.before) {
            if(std::any_of(a.clothes.begin(),a.clothes.end(),[&](const auto& y){
                return x.cat==y.cat && x.item==y.item;
            })) continue;
            if(!isDetailCategory(x.cat)) st.pausedBase.push_back(x);
        }
        st.retryAt=util::now()+.5;
        st.bare=false;
        return finish(false,Result::Busy,who+"：场景暂停，保留原装并等候复核");
    }
    if(!safeScene() || (a.automatic && !keepScene(p))) {
        if(auto* st=stateOf(p);st && st->identity==a.id) {
            st->recoveryPending=true;
            st->bare=false;
            // An interrupted, fresh manual operation may only undo the
            // accepted removal. Never queue a new outfit over a mission,
            // another user's edit, a story wardrobe or an outstanding batch.
            if(!a.automatic && a.newSave && a.look<0 && !wardrobe::isStoryCharacter(p) &&
               landed && !a.clothes.empty()) {
                st->pausedBase=observed;
                st->pausedSelf=a.self;
                st->deferredDressUntil=util::now()+180.;
                st->retryAt=util::now()+1.;
            }
            wardrobe::setKeeping(p,false);
        }
        return finish(!a.automatic,Result::Partial,who+"：场景已变更，暂停写入并保留恢复记录");
    }
    // Rollback has the same single-publication rule. A rejected variant is
    // attributable only inside the operation that just observed it.
    RestoreRows live,owned;
    bool sent=false,clean=false;
    if(current(p,a,live) && compatible(a,live)){
        auto* st=stateOf(p);
        if(st && st->identity==a.id && first<=st->added.size()){
            owned.assign(st->added.begin()+first,st->added.end());
            for(const auto& n:a.needs)if(n.sent && n.rejected.item)owned.push_back(n.rejected);
            clean=publishReturn(p,a.id,live,a.before,owned,a.clothes,true,sent);
        }
    }
    if(auto* st=stateOf(p);st && st->identity==a.id) {
        if(clean && first<=st->added.size()){
            st->added.resize(first);
            st->lastVerified=a.before;
        }
        st->retryAt=util::now()+std::min(60.,2.*(1u<<std::min(5u,st->failed)));
        ++st->failed;
        if(clean && a.newSave) { st->savedClothes.clear(); st->original.clear(); }
        st->recoveryPending=!clean;
        if(!clean) { st->bare=false; wardrobe::setKeeping(p,false); }
    }
    return finish(!a.automatic,clean?Result::Failed:Result::Partial,who+"："+(a.why.empty()?"衣物或身体层校验失败":a.why)+
        (clean?"，已验证恢复原外观":"，未能确认完整回滚，请使用穿回衣物"));
}
} // namespace

// Verify the exact ornament records from this operation. A rebuild may lose a
// resident piece even if its category never went into the removal request.
bool ensureOrnaments(const Ped& p,uint64_t id,const std::vector<metaped::Worn>& before,bool automatic) {
    std::vector<metaped::Worn> wanted;
    for(const auto& w:before) if(metaped::preserveOrnament(w.cat,w.item)) wanted.push_back(w);
    if(wanted.empty()) return true;
    const bool self=p==game::me();
    auto valid=[&] {
        return id && self==(p==game::me()) && game::exists(p) && identityOf(p)==id &&
               (automatic ? (enabled && wardrobe::keeping(p) && keepScene(p)) : safeScene());
    };
    auto read=[&](std::vector<metaped::Worn>& now) {
        return valid() && metaped::worn(p,&now,nullptr) && !now.empty();
    };
    auto intact=[&](const std::vector<metaped::Worn>& live) {
        for(const auto& x:wanted) {
            auto same=[&](const auto& y){return matches(x,y);};
            if(std::count_if(live.begin(),live.end(),same)!=std::count_if(wanted.begin(),wanted.end(),same)) return false;
        }
        return true;
    };
    std::vector<metaped::Worn> now,prior;
    if(!read(now)) return false;
    if(intact(now)) return true;
    prior=now;
    WAIT(300);
    if(!read(now)) return false;
    if(intact(now)) return true;
    if(!sameLook(prior,now)) return false;
    std::vector<metaped::PieceKey> keys;
    for(const auto& x:wanted) {
        if(std::any_of(now.begin(),now.end(),[&](const auto& w){return matches(w,x);})) continue;
        // Don't replace an item or a different variant selected by a player or script.
        if(!x.item || !wornVariant(x) || std::any_of(now.begin(),now.end(),[&](const auto& w){
            return w.cat==x.cat || w.item==x.item;
        })) return false;
        const uint32_t variant=wornVariant(x);
        const uint64_t exact=uint64_t(x.item) | (uint64_t(variant)<<32);
        metaped::PieceKey key{};
        if(x.keyAt>=0 && x.key.lo==exact) key=x.key;
        else if((!wardrobe::buildKey(p,x.item,&key,variant) || key.lo!=exact) &&
                (!metaped::pieceKey(p,x.item,&key,nullptr,variant) || key.lo!=exact)) return false;
        keys.push_back(key);
    }
    if(keys.empty() || !read(now) || !sameLook(prior,now) || metaped::detailBatch(p,keys,nullptr,true)!=1) return false;
    util::log("wardrobe: restoring %zu missing original ornaments",keys.size());
    int seen=0;
    for(int i=0;i<16;i++){
        WAIT(150);
        if(!read(now)) return false;
        seen=intact(now)?seen+1:0;
        if(seen==2) return true;
    }
    return false;
}

bool prepare(const Ped& p,const std::string& who,bool automatic) {return begin(p,who,true,automatic);}
metaped::StripResult stripPrepared(const Ped& p,bool story) {
    auto& a=attempt;
    auto r=metaped::planWorn(a.before,story);
    if(a.strip && !a.submitted && !a.checked && submit(p,a))r.ok=verify(p,a,&r);
    if(!r.ok)r.why=a.why;
    return r;
}
bool finishStrip(const Ped& p,const std::string& who,const metaped::StripResult& r) {
    if(!r.why.empty()) attempt.why=r.why;
    return conclude(p,who,r.ok && r.baseKept && (r.leftOn.empty() || attempt.gearOnly) && r.returned.empty())==Result::Ok;
}
Result applyNow(const Ped& p,const std::string& who) {
    if(!prepare(p,who)) return lastResult();
    finishStrip(p,who,stripPrepared(p,wardrobe::isStoryCharacter(p)));
    return lastResult();
}
Result fillMissingNow(const Ped& p,const std::string& who) {
    if(!begin(p,who,false,false)) return lastResult();
    return conclude(p,who,true);
}
Result repairNow(const Ped& p,const std::string& who) {return fillMissingNow(p,who);}
Result afterTakeOffNow(const Ped& p,const std::string& who) {return fillMissingNow(p,who);}
Result removeNow(const Ped& p,const std::string& who) {
    wardrobe::setKeeping(p,false);
    if(!canUndo(p)) return finish(true,Result::NothingToDo,"没有可撤销的补件");
    if(!settlePending(p,*stateOf(p)) || identityOf(p)!=stateOf(p)->identity || !removeAdded(p)) return finish(true,Result::Partial,who+"：仍有未撤销的补件");
    if(auto* st=stateOf(p)) {
        st->bare=false;
        st->sized=false;
        if(st->savedClothes.empty()) st->recoveryPending=false;
    }
    bodyshape::sizeRestore(p);
    return finish(true,Result::Ok,who+"：已撤销插件补件");
}
void dressed(const Ped& p) {
    auto* prior=stateOf(p);
    if(!prior || prior->unsettled || identityOf(p)!=prior->identity) return;
    if(prior->recoveryPending) {
        std::vector<metaped::Worn> now;
        if(prior->original.empty() || !metaped::worn(p,&now,nullptr) || !sameLook(prior->original,now)) return;
    }
    if(!prior->savedClothes.empty()){
        // External outfit change already put back the clothes. Never run the
        // old live, per-item undo over a pending or unrelated outfit.
        RestoreRows now;
        if(!metaped::worn(p,&now,nullptr))return;
        if(!sameLook(prior->original,now)){
            if(!wardrobe::keeping(p) && safeScene())dressBackNow(p,"穿回");
            return;
        }
    }
    if(!prior->savedClothes.empty() || removeAdded(p)) {
        bodyshape::sizeRestore(p);
        g_states.erase({p.a,p.b});
    }
    else finish(false,Result::Partial,"衣物已恢复，部分补件未能撤销");
}
Result dressBackNow(const Ped& p,const std::string& who) {
    if(!canDressBack(p)) return finish(true,Result::NothingToDo,"没有保存的衣物");
    auto* st=stateOf(p);
    if(!st->identity || st->identity!=identityOf(p) || (st->ownerToken &&
       (st->ownerToken!=metaped::pedObject(p) || st->wasPlayer!=(game::me()==p))))
        return finish(true,Result::Failed,"目标外观已变更");
    wardrobe::setKeeping(p,false);
    if(!settlePending(p,*st))return finish(true,Result::Busy,who+"：上一笔外观请求尚未稳定");
    st->deferredDressUntil=0;
    st->pausedBase.clear();
    if(identityOf(p)!=st->identity) return finish(true,Result::Failed,"目标外观已变更");
    const auto id=st->identity;
    const auto clothes=st->savedClothes;
    auto expected=st->original;
    bool sent=false;
    auto partial=[&]{
        if(auto* cur=stateOf(p);sent && cur && cur->identity==id) {
            cur->original=expected;
            cur->lastVerified.clear();
            cur->recoveryPending=true;
            cur->bare=false;
        }
        return finish(true,Result::Partial,who+"：完整外观未还原，保留穿回记录");
    };
    // Keep headgear and jewellery the user put on while the outfit was off.
    // Rebase only those slots. The saved clothes and all body records stay exact.
    std::vector<metaped::Worn> current;
    if(!safeScene() || !metaped::worn(p,&current,nullptr) || current.empty()) return partial();
    // A newly chosen head wrap or jewel can share a slot with original
    // equipment. Do not replace it or mutate the recovery snapshot on conflict.
    for(const auto& x:current) if(metaped::preserveOrnament(x.cat,x.item) &&
        std::any_of(clothes.begin(),clothes.end(),[&](const auto& c){return c.cat==x.cat;}) &&
        std::none_of(expected.begin(),expected.end(),[&](const auto& y){return matches(x,y);}))
        return finish(true,Result::Partial,who+"：新饰物占用原装备槽，已保留穿回记录");
    if(!st->recoveryPending) {
        // For a slot present before, use the live selection if it changed.
        // Keep absent originals recoverable if an engine refresh dropped them.
        expected.erase(std::remove_if(expected.begin(),expected.end(),[&](const auto& x){
            return metaped::preserveOrnament(x.cat,x.item) &&
                   std::any_of(current.begin(),current.end(),[&](const auto& w){return x.cat==w.cat && metaped::preserveOrnament(w.cat,w.item);});
        }),expected.end());
        for(const auto& x:current) if(metaped::preserveOrnament(x.cat,x.item)) expected.push_back(x);
    }
    const auto added=st->added;
    if(!publishReturn(p,id,current,expected,added,clothes,false,sent))return partial();
    wardrobe::setKeeping(p,false);
    bodyshape::sizeRestore(p);
    g_states.erase({p.a,p.b});
    return finish(true,Result::Ok,who+"：已穿回衣物");
}
Result restoreAllNow(const Ped& p,const std::string& who) {
    if(canDressBack(p))return dressBackNow(p,who);
    return finish(true,Result::NothingToDo,"没有保存的衣物");
}

// ---- async wrappers (UI-fiber safe) --------------------------------------------------------------------------
namespace {

void postJob(const char* label, std::function<Result()> fn, bool allowQueue = false) {
    init();
    if (g_pending > 0 && !allowQueue) {
        noteResult(Result::Busy, "全裸优化：上一个操作还没完成");
        util::log("nudeplus: busy, not posting %s", label);
        return;
    }
    ++g_pending;
    const bool queued = jobs::post(label, [fn]() {
        fn();
        --g_pending;
    });
    if (!queued) {
        --g_pending;
        noteResult(Result::Busy, "全裸优化：任务队列已满");
        util::log("nudeplus: jobs::post refused %s", label);
    }
}

}  // namespace

void apply(const Ped& p, const std::string& who) {
    postJob(nptext::L("全脱"), [p, who] { return applyNow(p, who); });
}
void fillMissing(const Ped& p, const std::string& who) {
    postJob(nptext::L("全裸优化"), [p, who] { return fillMissingNow(p, who); });
}
void repair(const Ped& p, const std::string& who) {
    postJob(nptext::L("全裸优化"), [p, who] { return repairNow(p, who); });
}
void afterTakeOff(const Ped& p, const std::string& who) {
    // Entry points may call this from a job: let it queue behind a running Nude Plus job rather than drop it.
    postJob(nptext::L("全裸优化"), [p, who] { return afterTakeOffNow(p, who); }, true);
}
void remove(const Ped& p, const std::string& who) {
    postJob(nptext::L("全裸优化"), [p, who] { return removeNow(p, who); });
}
void dressBack(const Ped& p, const std::string& who) {
    postJob(nptext::L("穿回"), [p, who] { return dressBackNow(p, who); });
}
void restoreAll(const Ped& p, const std::string& who) {
    postJob(nptext::L("穿回"), [p, who] { return restoreAllNow(p, who); });
}

// ---- settings / lifecycle ------------------------------------------------------------------------------------
namespace {
std::wstring settingsPath() { return util::dataDir() + L"nudeplus.ini"; }
}  // namespace

void init() {
    if (g_inited) return;
    g_inited = true;
    g_profileIni.load(profilePath());
    util::Ini ini;
    if (!ini.load(settingsPath())) return;
    enabled = ini.geti("enabled", 1) != 0;
    autoSkin = ini.geti("auto_skin", 1) != 0;
    manualTier = clampTier(ini.geti("manual_tier", 0));

    verboseLog = ini.geti("verbose_log", 0) != 0;
    resultToast = ini.geti("result_toast", 1) != 0;
}

void saveSettings() {
    init();  // never overwrite an existing file before its values were read
    util::Ini ini;
    ini.seti("enabled", enabled ? 1 : 0);
    ini.seti("auto_skin", autoSkin ? 1 : 0);
    ini.seti("manual_tier", clampTier(manualTier));

    ini.seti("verbose_log", verboseLog ? 1 : 0);
    ini.seti("result_toast", resultToast ? 1 : 0);
    ini.save(settingsPath(), "# Kerosene Nude Plus (全裸优化) settings\n");
}

void checkKeep(const Ped& p) {
    if(!enabled || busy() || !wardrobe::keeping(p) || !eligible(p) || !keepScene(p)) return;
    if(auto* st=stateOf(p)) {
        if(st->recoveryPending) { wardrobe::setKeeping(p,false); return; }
        if(util::now()<st->retryAt) return;
        if(!st->pausedBase.empty()) {
            std::vector<metaped::Worn> live;
            const auto snap=inspect(p);
            if(!snap.readOk || !snap.head || !snap.identity || !metaped::worn(p,&live,nullptr) || live.empty()) {
                st->retryAt=util::now()+1.;
                return;
            }
            if(st->identity!=snap.identity || st->pausedSelf!=(p==game::me()) ||
               !std::all_of(st->pausedBase.begin(),st->pausedBase.end(),[&](const auto& x) {
                    return std::any_of(live.begin(),live.end(),[&](const auto& y){return matches(x,y);});
               })) {
                st->recoveryPending=true;
                st->pausedBase.clear();
                wardrobe::setKeeping(p,false);
                finish(true,Result::Partial,"镜头恢复后目标或保留项已变化，已暂停保持并保留原装");
                return;
            }
            st->pausedBase.clear();
            st->bare=snap.nude && !snap.missing;
            util::log("wardrobe: resumed after scene, original records verified, complete=%d",st->bare);
            if(st->bare) {
                finish(false,Result::Ok,"镜头恢复后已核对原有配件和衣物状态");
                return;
            }
        }
    }
    if(const auto* prior=stateOf(p);prior && prior->bare && prior->identity) {
        metaped::StripResult live;
        if(!metaped::readPlan(p,true,&live) || live.seen.empty()) return;
        if(live.requested.empty()) {
            const auto& cats=live.seen;
            // Use the previous completed slot set as a cheap negative test.
            // A changed or missing category still takes the full path below.
            auto intact=[&](const auto& list) {
                for(const auto& x:list)
                    if(std::find(cats.begin(),cats.end(),x.cat)==cats.end()) return false;
                return true;
            };
            if(intact(prior->owned) && intact(prior->added) &&
               (!prior->owned.empty() || !prior->added.empty())) return;
        }
    }
    const auto s=inspect(p);
    if(!s.readOk || !s.head || !s.identity || (s.nude && !s.missing)) return;
    // A partial rebuild can temporarily lose the head or skin. Never discard
    // the recovery snapshot or move an active keep job to a different face.
    if(auto* old=stateOf(p); old && old->identity && old->identity!=s.identity) return;
    if(auto* st=stateOf(p);st && st->identity==s.identity && st->failed>=4) {
        wardrobe::setKeeping(p,false);
        finish(true,Result::Failed,"多次预检或恢复失败，已停止保持");
        return;
    }
    const bool self=p==game::me();
    const auto id=s.identity;
    jobs::post(nptext::L("保持全脱"),[p,id,self]{
        if(!enabled || self!=(p==game::me()) || !wardrobe::keeping(p) || !eligible(p) || !keepScene(p) || id!=identityOf(p)) return;
        if(self) failsafe::beforeChange("Stay Undressed");
        if(!prepare(p,"保持全裸",true)) return;
        finishStrip(p,"保持全裸",stripPrepared(p,wardrobe::isStoryCharacter(p)));
    });
}
void onOutfit(const Ped& p,bool allowBare) {
    if(!game::exists(p) || wardrobe::keeping(p)) return;
    const auto s=inspect(p);
    if(!s.readOk) return;
    if(!s.nude) { dressed(p); return; }
    const bool autoProfile=s.sex==Sex::Male;
    if(allowBare && enabled && safeScene() && eligible(p) && (s.missing || autoProfile)) {
        postJob(nptext::L("全裸优化"),[p,id=s.identity] {
            auto current=inspect(p);
            if(!current.readOk || current.identity!=id || !current.nude || !enabled || !safeScene()) return Result::NothingToDo;
            return afterTakeOffNow(p,"外观切换");
        },true);
    }
}
void forget(const Ped& p) { if(!busy()) g_states.erase({p.a,p.b}); }
void stopAll() {
    for(const auto& it:g_states) wardrobe::setKeeping(it.second.ped,false);
}
void tick(double now) {
    static double next=0;
    static size_t cursor=0;
    if(g_states.empty() || now<next || busy()) return;
    next=now+1.;
    pruneStates();
    if(g_states.empty() || !safeScene()) return;
    auto it=g_states.begin();
    std::advance(it,cursor++%g_states.size());
    auto& st=it->second;
    const auto p=st.ped;
    if(st.unsettled) {
        if(now>=st.retryAt) {
            st.retryAt=now+1.;
            settlePending(p,st);
        }
        return;
    }
    if(st.deferredDressUntil>0) {
        if(!enabled || now>st.deferredDressUntil || !st.recoveryPending || wardrobe::keeping(p) ||
           st.pausedSelf!=(game::me()==p) || !eligible(p)) {
            st.deferredDressUntil=0;
            st.pausedBase.clear();
            return;
        }
        if(now<st.retryAt || !keepScene(p)) return;
        const auto id=st.identity;
        const auto deadline=st.deferredDressUntil;
        st.retryAt=now+1.;
        jobs::post(nptext::L("穿回"),[p,id,deadline]{
            auto valid=[&] {
                auto* cur=stateOf(p);
                return cur && cur->identity==id && cur->recoveryPending && cur->deferredDressUntil==deadline &&
                    util::now()<=deadline && enabled && cur->pausedSelf==(game::me()==p) && eligible(p) &&
                    !wardrobe::keeping(p) && keepScene(p);
            };
            if(!valid()) return;
            const auto base=stateOf(p)->pausedBase;
            auto unchanged=[&] {
                std::vector<metaped::Worn> live;
                return !base.empty() && identityOf(p)==id && metaped::worn(p,&live,nullptr) && sameLook(base,live);
            };
            const bool first=unchanged();
            WAIT(250);
            if(!valid()) return;
            if(!first || !unchanged()) {
                stateOf(p)->deferredDressUntil=0;
                stateOf(p)->pausedBase.clear();
                util::log("wardrobe: interrupted restore cancelled, current outfit changed");
                return;
            }
            util::log("wardrobe: verified interrupted removal, restoring original outfit");
            dressBackNow(p,"恢复中断前的衣物");
        });
        return;
    }
    if(!st.bare || now<st.retryAt || wardrobe::keeping(p) || !eligible(p)) return;
    // No keep: a cheap category pass is enough until clothing reappears.
    // No new piece, shape or ownership decisions on this path.
    if(clothingCount(p)<=0 || identityOf(p)!=st.identity) return;
    st.retryAt=now+5;
    jobs::post(nptext::L("全裸优化"),[p,id=st.identity]{
        WAIT(200);
        if(wardrobe::keeping(p) || !safeScene() || identityOf(p)!=id || clothingCount(p)<=0) return;
        auto* cur=stateOf(p);
        if(!cur || cur->identity!=id || cur->recoveryPending) return;
        // A single returning belt/patch is not proof that the original
        // outfit is back. Keep the exact undo until every saved item returns.
        if(!cur->savedClothes.empty()) {
            std::vector<metaped::Worn> live;
            if(!metaped::worn(p,&live,nullptr)) return;
            for(const auto& x:cur->savedClothes)
                if(std::none_of(live.begin(),live.end(),[&](const auto& w){
                    return w.cat==x.cat && w.item==x.item &&
                           (!x.exact || wornVariant(w)==uint32_t(x.key.lo>>32));
                })) return;
        }
        dressed(p);
    });
}
void shutdown() { g_states.clear(); g_profiles.clear(); g_pending=0; attempt={}; g_inited=false; }

#include "session.inc"
} // namespace nudeplus
