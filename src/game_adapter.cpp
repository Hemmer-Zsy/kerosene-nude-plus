// Kerosene 0.14.0 game.cpp and weatherfix.cpp, reduced to the operations used
// by the addon. All native calls here are made on a ViceHook script fiber.
#include "kerosene.h"
#include "nudeplus.h"
#include "version.h"

#include <cmath>
#include <cstring>

namespace game {
namespace {
// The SDK's Hash wrappers narrow model keys. Keep all 64 bits in each call.
constexpr uint64_t getEntityModel = 0x6DEF2C9A2589560Cull;
constexpr uint64_t requestModel = 0x9DB903CF05D701C5ull;
constexpr uint64_t hasModelLoaded = 0x622A2E49ED7C4747ull;
constexpr uint64_t releaseModelNative = 0xD742B065B5269106ull;

// The worker only uses one probe at a time. Keep deletion local to that probe.
Ped probe{};
uint64_t probeModel = 0;

bool isProbe(const Entity& e) {
    return probe.valid() && e == probe && e != me() && isPed(e) && modelOf(e) == probeModel;
}
}  // namespace

Ped me() { return PLAYER::PLAYER_PED_ID(); }
bool exists(const Entity& e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e); }
bool isPed(const Entity& e) { return exists(e) && ENTITY::IS_ENTITY_A_PED(e); }
Vector3 coords(const Entity& e) { return ENTITY::GET_ENTITY_COORDS(e, FALSE); }
float heading(const Entity& e) { return ENTITY::GET_ENTITY_HEADING(e); }
uint64_t modelOf(const Entity& e) { return e.valid() ? vh::invoke<uint64_t>(getEntityModel, e) : 0; }
bool nativeOk(uint64_t id) { return nativeExists(id) != FALSE; }

bool transformed() {
    // This question is used for sharing a saved size with a story lead. Require
    // the original character reference as well as the model: a model changer
    // can give a stand-in the lead's exact model. Never create a missing record.
    const Ped p = me();
    if (!isPed(p)) return true;
    const uint64_t model = modelOf(p);
    const uint32_t lead = model == 0xFBF1DAE41545B75Dull ? 0x072B3FF4u :
                          model == 0x6B13B6B43F959856ull ? 0xD058819Fu : 0;
    if (!lead) return true;
    const Entity pc = PERSCHAR::VI_GET_PERSISTENT_CHARACTER(lead);
    if (pc.valid()) {
        const Ped owner = PERSCHAR::_GET_PERSCHAR_PED_INDEX(pc);
        if (owner.valid()) return owner != p;
    }
    const Entity record = PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(p);
    return !record.valid() || (pc.valid() && pc != record) ||
           uint32_t(PERSCHAR::VI_GET_PERSCHAR_CHARACTER_HASH(record)) != lead;
}

bool loadModel(uint64_t key, int timeoutMs) {
    if (!key) return false;
    for (int remaining = timeoutMs;;) {
        if (!nudeplus::enabled || !nudeplus::safeScene()) return false;
        vh::invoke<void>(requestModel, key, FALSE);
        if (vh::invoke<uint64_t>(hasModelLoaded, key) & 0xffu) return true;
        if (remaining <= 0) return false;
        const int delay = remaining < 50 ? remaining : 50;
        WAIT(delay);
        remaining -= delay;
    }
}

void releaseModel(uint64_t key) {
    if (key) vh::invoke<void>(releaseModelNative, key);
}

bool createHelperPed(uint64_t key, Vector3 pos, float yaw, Ped* out) {
    if (!out) return false;
    *out = Ped{};
    if (!key || !nudeplus::enabled || !nudeplus::safeScene() || exists(probe) ||
        !std::isfinite(yaw) || !std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z)) return false;
    Ped created{};
    // ViceHook waits for creation. The caller checks the session, target and
    // original outfit again after this yield and owns cleanup via TrialPed.
    if (!spawnPed(key, pos, yaw, &created) || !isPed(created) || created == me() || modelOf(created) != key)
        return false;
    probe = created;
    probeModel = key;
    *out = created;
    return true;
}

void teleport(const Entity& e, Vector3 pos) {
    if (isProbe(e)) ENTITY::SET_ENTITY_COORDS(e, pos, FALSE, FALSE, FALSE, FALSE, -1.0f);
}

bool deleteEntity(Entity& e) {
    if (!exists(e)) { e = Entity{}; return true; }
    if (!isProbe(e)) return false;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE);
    Entity ref = e;
    PED::DELETE_PED(reinterpret_cast<Any>(&ref));
    if (isProbe(e)) {
        ref = e;
        ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&ref));
    }
    const bool gone = !exists(e);
    if (!gone && isProbe(e)) {
        ref = e;
        ENTITY::SET_PED_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
    }
    probe = Ped{};
    probeModel = 0;
    if (gone) e = Entity{};
    return gone;
}
}  // namespace game

namespace weatherfix {
namespace {
// Only the two free-roam flags are needed. Do not initialise the host weather
// system or modify weather code. Check both instruction references before use.
constexpr uint32_t activity = 0x09E40E38u, mission = 0x098F84A8u;
constexpr uint32_t imageSize = 0x0B06D000u;

bool matchesReference(const uint8_t* base, uint32_t instruction, uint32_t target) {
    int32_t displacement = 0;
    std::memcpy(&displacement, base + instruction + 2, sizeof(displacement));
    return int64_t(instruction) + 6 + displacement == target;
}

const uint8_t* verifiedImage() {
    const auto* base = static_cast<const uint8_t*>(getGameBase());
    if (!base) return nullptr;
    __try {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0x40 || dos->e_lfanew > 0x1000)
            return nullptr;
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
            nt->FileHeader.TimeDateStamp != KEROSENE_GAME_BUILD ||
            nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
            nt->OptionalHeader.SizeOfImage != imageSize ||
            !matchesReference(base, 0x03E95DE0u, activity) || !matchesReference(base, 0x03EB0740u, mission))
            return nullptr;
        return base;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
}  // namespace

int missionNow() {
    static const volatile uint8_t* const base = verifiedImage();
    if (!base) return -1;
    __try {
        return base[mission] || base[activity] ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
}  // namespace weatherfix
