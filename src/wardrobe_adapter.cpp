// Standalone wardrobe bridge derived from Kerosene 0.14 wardrobe.cpp (MIT).
// Copyright (c) 2026 ACDevkit and the Kerosene contributors.
// This translation unit has no menu, tick, job queue, inventory writes or save hooks.
#include "wardrobe_adapter.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <iterator>
#include <utility>

namespace wardrobe {
namespace {
#include "wardrobe_keys.inc"
static_assert(std::size(kExtraItems) + 1 == std::size(kPackOffsets));
static_assert(kPackOffsets[std::size(kExtraItems)] == std::size(kPackRefs));
constexpr uint32_t kBase = 0x44E21C90u;
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
const KeroseneApiV1* host = nullptr;
void* context = nullptr;
unsigned generation = 0;

bool alive(const Ped& p) {
    return game::exists(p) && !PED::IS_PED_DEAD_OR_DYING(p, TRUE);
}

// Body Layers belongs to the host. Only read its file, never write or import
// it into the addon's settings. Refresh when the file is replaced or deleted.
struct LayerCache {
    std::wstring path;
    FILETIME stamp{};
    uint64_t bytes = 0;
    std::vector<std::pair<uint64_t, uint32_t>> off;
    bool valid = false;
} layers;

std::wstring layerFile() {
    auto dir = util::dataDir();
    if (dir.empty()) return {};
    std::replace(dir.begin(), dir.end(), L'/', L'\\');
    while (!dir.empty() && dir.back() == L'\\') dir.pop_back();
    const auto leaf = dir.rfind(L'\\');
    if (leaf == std::wstring::npos) return {};
    auto parent = dir.substr(0, leaf);
    const auto folder = parent.rfind(L'\\');
    if (folder != std::wstring::npos && _wcsicmp(parent.c_str() + folder + 1, L"addons") == 0)
        dir.resize(folder);
    return dir + L"\\body_layers.ini";
}

bool readLayers() {
    if (layers.path.empty()) layers.path = layerFile();
    if (layers.path.empty()) return false;
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    if (!GetFileAttributesExW(layers.path.c_str(), GetFileExInfoStandard, &attr)) {
        const auto error = GetLastError();
        layers.valid = false;
        layers.off.clear();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    const auto bytes = uint64_t(attr.nFileSizeHigh) << 32 | attr.nFileSizeLow;
    if (layers.valid && layers.bytes == bytes && !CompareFileTime(&layers.stamp, &attr.ftLastWriteTime))
        return true;
    layers.valid = false;
    util::Ini ini;
    if (!ini.load(layers.path)) return false;
    layers.off.clear();
    for (const auto& [k, v] : ini.kv) {
        unsigned long long model = 0, lo = 0;
        unsigned item = 0, cat = 0, hi = 0;
        int g = -1, keyed = 0;
        if (sscanf(k.c_str(), "%16llx.%8x", &model, &item) == 2 && model && item &&
            sscanf(v.c_str(), "%x %llx %x %d %d", &cat, &lo, &hi, &g, &keyed) == 5)
            layers.off.emplace_back(model, item);
    }
    layers.stamp = attr.ftLastWriteTime;
    layers.bytes = bytes;
    layers.valid = true;
    return true;
}

bool layerAllowed(uint64_t model, uint32_t item, std::string* why) {
    if (!readLayers()) {
        if (why) *why = "无法读取 Kerosene Body Layers，已暂停补件";
        return false;
    }
    if (std::find(layers.off.begin(), layers.off.end(), std::make_pair(model, item)) != layers.off.end()) {
        if (why) *why = "Body Layers 已关闭此项";
        return false;
    }
    return true;
}

// The game cannot build these non-catalogue keys. Restrict synthesis to an
// actual extra row (including a registered kit alias) and the actual pack.
// New detail requests go through metaped::detailKey and its registration checks.
bool extraKey(const Ped& p, uint32_t item, uint32_t pack, metaped::PieceKey* key) {
    const auto it = std::lower_bound(std::begin(kExtraItems), std::end(kExtraItems), item);
    if (it == std::end(kExtraItems) || *it != item) return false;
    const auto i = it - kExtraItems;
    for (unsigned j = kPackOffsets[i]; j < kPackOffsets[i + 1]; ++j) {
        const auto ref = kPackRefs[j];
        const auto variant = kPacks[ref & 0x7fffu];
        if (pack && variant != pack) continue;
        int gender = metaped::bodyGender(p);
        if (gender < 0) gender = (ref >> 15) & 1; // The exact row's known gender, as in extraKey.
        if (gender > 1 || !metaped::canWear(nullptr)) return false;
        key->lo = uint64_t(item) | (uint64_t(variant) << 32);
        key->hi = 0xFF0F0401u | (uint32_t(gender) << 4);
        key->gender = gender;
        return true;
    }
    return false;
}

bool builtKey(const Ped& p, uint32_t item, metaped::PieceKey* key, uint32_t pack) {
    if (!key) return false;
    *key = {};
    if (!item || !alive(p)) return false;
    // Catalogue and extra IDs are disjoint in 0.14 (checked at table generation).
    // A failed variant lookup can never silently turn into a different pack.
    if (extraKey(p, item, pack, key)) return true;
    metaped::PieceKey k;
    auto exact = [&](uint32_t requested) {
        return metaped::pieceKey(p, item, &k, nullptr, requested) && uint32_t(k.lo) == item &&
               (!pack || uint32_t(k.lo >> 32) == pack);
    };
    if (!exact(pack) && (!pack || !exact(0))) return false;
    *key = k;
    return true;
}

// A whole-look fallback is allowed only after verifying that the same model's
// own look can reproduce every original record. Keep no host-private pointers
// and never guess a look from a partial intersection of clothing IDs.
using Outfit = std::vector<std::array<uint32_t, 3>>;
struct VerifiedLook {
    Ped ped{};
    uint64_t model = 0, identity = 0;
    int index = -1;
    uint32_t lookId = 0;
    Outfit original;
};
std::vector<VerifiedLook> verified;

bool outfit(const Ped& p, Outfit& out) {
    std::vector<metaped::Worn> worn;
    out.clear();
    if (!alive(p) || !metaped::worn(p, &worn, nullptr) || worn.empty()) return false;
    out.reserve(worn.size());
    for (const auto& w : worn) {
        const auto v = w.recordVariant ? w.recordVariant : (w.keyAt >= 0 ? uint32_t(w.key.lo >> 32) : 0);
        out.push_back({w.cat, w.item, v});
    }
    std::sort(out.begin(), out.end());
    return true;
}

bool sameTarget(const VerifiedLook& look) {
    return alive(look.ped) && game::modelOf(look.ped) == look.model &&
           nudeplus::identityOf(look.ped) == look.identity;
}

bool sameIndex(const VerifiedLook& look) {
    std::vector<uint32_t> ids;
    return look.index >= 0 && looks::list(look.ped, &ids) && size_t(look.index) < ids.size() &&
           ids[size_t(look.index)] == look.lookId;
}

struct TrialPed {
    Ped ped{}, target{};
    uint64_t model = 0;
    bool created = false;
    bool valid() const {
        return created && ped != target && ped != game::me() &&
               game::exists(ped) && game::modelOf(ped) == model;
    }
    ~TrialPed() {
        if (valid() && !game::deleteEntity(ped))
            util::log("nudeplus: could not release hidden look probe for %016llX", (unsigned long long)model);
    }
};
} // namespace

void bindHost(const KeroseneApiV1* api, void* ctx) {
    if (api == host && ctx == context) return;
    ++generation;
    host = api;
    context = ctx;
    layers = {};
    verified.clear();
}

bool isStoryCharacter(const Ped& p) {
    if (!game::exists(p)) return false;
    for (const auto character : {kJason, kLucia})
        if (PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(character)) == p)
            return true;
    // Same fallback as controlledName(p) for a story body before the
    // persistent character record is available. No NPC display-name lookup.
    const auto model = game::modelOf(p);
    return model == 0xFBF1DAE41545B75Dull || model == 0x6B13B6B43F959856ull;
}

// Only a real story lead may consume its own saved vanilla outfit. Kerosene
// can leave _undressed in outfits.ini after an exact addon restoration.
// A saved list with no missing clothing is therefore not a pending restore.
bool storyOutfitPending(const Ped& p) {
    if(p!=game::me() || game::transformed() || wearlook::active())return false;
    auto dir=layerFile();
    if(dir.empty())return false;
    util::Ini ini;
    if(!ini.load(dir.substr(0,dir.find_last_of(L"\\/")+1)+L"outfits.ini"))return false;
    const auto model=game::modelOf(p);
    if(model!=0xFBF1DAE41545B75Dull && model!=0x6B13B6B43F959856ull)return false;
    const auto list=ini.get(model==0xFBF1DAE41545B75Dull?"jason_undressed":"lucia_undressed","");
    if(list.empty() || list.size()>65536)return false;
    std::vector<metaped::Worn> saved,live;
    for(size_t start=0;start<list.size();){
        auto end=list.find(',',start);
        auto token=util::trim(list.substr(start,end-start));
        unsigned item=0,cat=0;
        if(token.size()>=18 && token[0]=='=' && token[9]==':' && (token.size()==18 || token[18]==':') &&
           sscanf(token.c_str(),"=%8x:%8x",&item,&cat)==2 && item && cat &&
           !metaped::preserveOrnament(cat,item) && !metaped::detailCategory(cat))saved.push_back({item,cat});
        if(end==std::string::npos)break;
        start=end+1;
    }
    if(saved.empty() || !metaped::worn(p,&live) || live.empty())return false;
    for(const auto& w:saved)if(!metaped::bodyPart(w.cat) && !metaped::hair(w.cat) &&
        std::none_of(live.begin(),live.end(),[&](const auto& now){return now.item==w.item;}))return true;
    return false;
}
uint32_t verifiedLookId(const Ped& p,int index){
    if(index>=0)for(const auto& old:verified)if(old.ped==p && old.index==index)return old.lookId;
    return 0;
}
bool resumeLook(const Ped& p,int index,uint32_t id,const std::vector<metaped::Worn>& original){
    if(index<0 || !id || original.empty())return false;
    VerifiedLook saved;
    saved.ped=p; saved.index=index; saved.lookId=id;
    saved.model=game::modelOf(p); saved.identity=nudeplus::identityOf(p);
    if(!saved.identity || !sameTarget(saved) || !sameIndex(saved))return false;
    for(const auto& w:original)
        saved.original.push_back({w.cat,w.item,w.recordVariant?w.recordVariant:(w.keyAt>=0?uint32_t(w.key.lo>>32):0)});
    std::sort(saved.original.begin(),saved.original.end());
    verified.erase(std::remove_if(verified.begin(),verified.end(),[&](const auto& x){return x.ped==p;}),verified.end());
    if(verified.size()>=64)return false;
    verified.emplace_back(std::move(saved));
    return true;
}
bool buildKey(const Ped& p, uint32_t item, metaped::PieceKey* key, uint32_t pack) {
    return builtKey(p, item, key, pack);
}

bool retainOriginalKit(const Ped& p, const std::vector<metaped::Worn>&, std::string* why) {
    if (!alive(p)) return false;
    const auto model = game::modelOf(p);
    if (!model) return false;
    const auto r = looks::pinKit(model, why);
    if (nudeplus::verboseLog || r <= 0)
        util::log("nudeplus: target kit=%016llX pin=%d", (unsigned long long)model, r);
    if (r <= 0) {
        if (why && why->empty()) *why = "原角色资源无法保持，已停止整套请求";
        return false;
    }
    return alive(p) && game::modelOf(p) == model;
}

bool ensureDetailKit(const Ped& p, uint32_t item, uint32_t variant, const std::vector<uint64_t>& sources,
                     metaped::PieceKey* key, std::string* why, bool* yielded) {
    if (yielded) *yielded = false;
    if (!key) return false;
    *key = {};
    if (!alive(p) || !item || !variant || !nudeplus::enabled) return false;
    const auto model = game::modelOf(p);
    if (!model || !layerAllowed(model, item, why)) return false;
    const auto g = metaped::bodyGender(p);
    if (g < 0 || g > 1) return false;
    const auto session = generation;
    const uint64_t want = uint64_t(item) | (uint64_t(variant) << 32);
    auto ready = [&] {
        metaped::PieceKey candidate;
        if (!metaped::detailKey(p, item, variant, &candidate, why) || candidate.lo != want ||
            candidate.gender != g) return false;
        candidate.hi = (candidate.hi & ~0x00FF0000u) | 0x000F0000u;
        *key = candidate;
        return true;
    };
    if (ready() && (variant == kBase || metaped::pieceLoaded(*key) == 1)) return true;

    // A registered non-Base key alone is not proof of residency. Pin donor
    // looks first. The caller requests the exact piece and waits for its LODs.
    auto current = [&] {
        return session == generation && nudeplus::enabled && alive(p) && game::modelOf(p) == model &&
               nudeplus::safeScene();
    };
    const auto start = util::now();
    for (const auto source : sources) {
        if (!source) continue;
        const auto since = util::now();
        double ask = 0;
        while (util::now() - since < 2.5 && util::now() - start < 6.) {
            if (!current()) return false;
            if (util::now() >= ask) {
                int r = looks::pinKit(source, why);
                if (r >= 0 && ask == 0) {
                    const int n = looks::requestDetailLooks(p, source, PED::IS_PED_MALE(p) ? 8 : 16, why);
                    if (n < 0) return false;
                    r = std::max(n, r);
                }
                if (nudeplus::verboseLog)
                    util::log("nudeplus: source=%016llX item=%08X variant=%08X gender=%d pin=%d",
                              (unsigned long long)source, item, variant, g, r);
                if (r <= 0) break;
                ask = util::now() + 1.;
            }
            if (yielded) *yielded = true;
            WAIT(0);
            if (!current()) return false;
            if (ready()) return layerAllowed(model, item, why);
        }
    }
    return current() && ready() && layerAllowed(model, item, why);
}

int exactOriginalLook(const Ped& p) {
    if (!alive(p) || !nudeplus::enabled || !nudeplus::safeScene()) return -1;
    const auto session = generation;
    VerifiedLook candidate;
    candidate.ped = p;
    candidate.identity = nudeplus::identityOf(p);
    candidate.model = game::modelOf(p);
    if (!candidate.identity || !candidate.model || !outfit(p, candidate.original)) return -1;
    for (const auto& old : verified)
        if (old.ped == p && old.model == candidate.model && old.identity == candidate.identity &&
            old.original == candidate.original && sameIndex(old)) return old.index;

    // Old records for vanished actors cannot be reused across handle generations.
    verified.erase(std::remove_if(verified.begin(), verified.end(), [](const auto& old) {
        return !game::exists(old.ped) || game::modelOf(old.ped) != old.model ||
               !nudeplus::canDressBack(old.ped);
    }), verified.end());
    if (verified.size() >= 64) return -1;

    std::vector<int> loaded;
    std::vector<uint32_t> ids;
    if (!looks::loaded(p, &loaded) || loaded.empty() || !looks::list(p, &ids) || ids.empty()) return -1;
    const auto player = game::me();
    const auto current = [&] {
        return session == generation && nudeplus::enabled && player == game::me() &&
               nudeplus::safeScene() && sameTarget(candidate);
    };
    if (!alive(player)) return -1;
    auto pos = game::coords(player);
    pos.z -= 25.f;
    TrialPed trial;
    trial.target = p;
    trial.model = candidate.model;
    if (game::loadModel(candidate.model, 6000) && current())
        trial.created = game::createHelperPed(candidate.model, pos, game::heading(player), &trial.ped);
    game::releaseModel(candidate.model);
    if (!trial.valid() || !current()) return -1;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(trial.ped, TRUE, TRUE);
    ENTITY::SET_ENTITY_VISIBLE(trial.ped, FALSE);
    ENTITY::SET_ENTITY_COLLISION(trial.ped, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_INVINCIBLE(trial.ped, TRUE);
    game::teleport(trial.ped, pos);
    ENTITY::FREEZE_ENTITY_POSITION(trial.ped, TRUE);

    // No index is saved from a stale frame or a look that never landed.
    // Probe only resident options on the helper and stop at the first exact fit.
    Outfit before, now, check;
    const auto deadline = util::now() + 30.;
    for (const int index : loaded) {
        if (!current() || !trial.valid() || util::now() >= deadline) break;
        if (index < 0 || size_t(index) >= ids.size() || !ids[size_t(index)]) continue;
        if (!outfit(trial.ped, before)) continue;
        if (looks::wear(trial.ped, index) != looks::Result::Done) continue;
        if (!trial.valid() || !current()) break;
        ENTITY::SET_ENTITY_VISIBLE(trial.ped, FALSE);
        const auto until = util::now() + 0.65;
        int matched = 0;
        while (util::now() < until && matched < 3) {
            WAIT(50);
            if (!trial.valid() || !current()) return -1;
            if (!outfit(trial.ped, now) || now == before || now != candidate.original) matched = 0;
            else ++matched;
        }
        if (matched < 3) continue;
        candidate.index = index;
        candidate.lookId = ids[size_t(index)];
        if (!sameIndex(candidate) || !outfit(p, check) || check != candidate.original) return -1;
        verified.push_back(std::move(candidate));
        return index;
    }
    return -1;
}

bool restoreOriginalLook(const Ped& p, int index) {
    if (index < 0 || !alive(p) || !nudeplus::safeScene()) return false;
    const auto it = std::find_if(verified.begin(), verified.end(), [&](const auto& saved) {
        return saved.ped == p && saved.index == index && sameTarget(saved) && sameIndex(saved);
    });
    if (it == verified.end()) return false;

    // Copy before yielding. The core retains the recovery record and performs
    // its own readback, including any personal ornaments adjusted while bare.
    const auto entry = *it;
    const auto session = generation;
    if (looks::wear(p, index) != looks::Result::Done) return false;
    Outfit read;
    int confirmations = 0;
    for (int poll = 0; poll < 12; ++poll) {
        WAIT(150);
        if (session != generation || !alive(p) || game::modelOf(p) != entry.model) return false;
        confirmations = outfit(p, read) && read == entry.original ? confirmations + 1 : 0;
        if (confirmations >= 4) return sameTarget(entry);
    }
    return false;
}
} // namespace wardrobe
