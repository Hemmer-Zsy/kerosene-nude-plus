// Kerosene 0.14.0 - Nude Plus ("全裸优化") core library.
//
// Detail operations run on the jobs worker. The wardrobe owns the session-only keep
// state for the controlled character and individually selected peds. Snapshots are taken
// before strip, not in the post-strip callback. UI functions never wait.
#pragma once

#include "kerosene.h"

#include <cstdint>
#include <string>
#include <vector>

namespace metaped {
// A key for a registered detail only. Never substitute a different variant.
bool detailKey(const Ped&, uint32_t item, uint32_t variant, PieceKey*, std::string* why);
bool whitelistNudePiece(const PieceKey&, std::string* why);
bool detailCategory(uint32_t cat);
bool detailBatchSupported(std::string* why);
int detailBatch(const Ped&,const std::vector<PieceKey>&,std::string* why,bool restoring=false,
                const std::vector<uint32_t>& removeItems={},uint32_t optionalMask=0,
                const std::vector<Worn>* original=nullptr);
}
namespace looks {
int requestDetailLooks(const Ped&,uint64_t source,int limit,std::string* why);
}
namespace wardrobe {
bool retainOriginalKit(const Ped&,const std::vector<metaped::Worn>&,std::string*);
bool ensureDetailKit(const Ped&, uint32_t item, uint32_t variant, const std::vector<uint64_t>& sources, metaped::PieceKey*, std::string*,bool* yielded);
bool keeping(const Ped&);
void setKeeping(const Ped&, bool on);
bool hasStripRecord(const Ped&);
int exactOriginalLook(const Ped&);
bool restoreOriginalLook(const Ped&,int index);
}
namespace wearlook { char registeredBody(uint64_t model); }
namespace bodyshape {
bool sizeSlotReady(const Ped&,int part);
bool sizeRemember(const Ped&);
unsigned sizeWrittenMask(const Ped&);
void sizeAuto(const Ped&, uint64_t seed);
void sizeRestore(const Ped&);
bool detailFit(const Ped&, bool male, std::string* why, bool upper=true);
}
namespace nudeplus {
bool eligible(const Ped& p, std::string* why = nullptr);
bool safeScene();
bool ours(const Ped&, const metaped::Worn&);
bool prepare(const Ped&, const std::string&, bool autoRepair = false);
// Only after prepare and the caller's original-outfit snapshot, on the same worker.
metaped::StripResult stripPrepared(const Ped&,bool story);
bool finishStrip(const Ped&, const std::string&, const metaped::StripResult&);
void dressed(const Ped&);
bool ensureOrnaments(const Ped&,uint64_t,const std::vector<metaped::Worn>&,bool automatic=false);
void checkKeep(const Ped&);
void onOutfit(const Ped&, bool allowBare);
void stopAll();
uint64_t identityOf(const Ped&);
void rememberProfile(const Ped&);
void tryProfile(const Ped&);
void setTier(const Ped&, int);
int profileTier(const Ped&);
int profileHair(const Ped&);
void setHair(const Ped&, int);
void resetProfile(const Ped&);
void forget(const Ped&);


// ---- switches (nudeplus.ini).  init() loads them once; saveSettings() writes them. ----
extern bool enabled;      // master gate: with false apply/fill/repair/afterTakeOff do nothing.  Undo still works.
extern bool autoSkin;     // true: use the head table and native tone measurements; false: use manualTier for generic peds.
extern int manualTier;    // 0 LightCaucasian, 1 DeepBrown, 2 OliveLatina, 3 FairAsian.  Also the male fallback.
extern bool verboseLog;   // one log line per key/load/wear step.
extern bool resultToast;  // true: a finished job also shows its one-line util::notify (the log is always written)

enum class Sex : int { Unknown = -1, Female = 0, Male = 1 };
enum class Detail : int { Nipples = 0, Areolas = 1, StageSkin = 2, Genitals = 3, PubicHair = 4, TanUpper = 5, TanLower = 6, Count = 7 };
enum class Character : int { Generic = 0, Lucia, Jason, Mandy, Vicki };
enum class ColourSource : uint8_t { Fallback, Manual, Personal, Original, Outfit, Lower, Upper, NativeBase, Head, Model };
enum class Tier : int { Unknown = -1, LightCaucasian = 0, DeepBrown = 1, OliveLatina = 2, FairAsian = 3 };

enum class Result : int {
    Ok = 0,          // the requested work is done (or details were complete)
    Disabled,        // nudeplus::enabled is false
    Unsupported,     // the game build has no usable MetaPed key/loader code
    NoPed,           // game::exists(p) is false
    NoGender,        // reserved: sex could not be determined (the current path reports Unknown through Snapshot)
    NothingToDo,     // nothing missing / nothing to undo / no saved outfit
    Failed,          // could not read the look, the game refused the piece, or verification failed (rolled back)
    Partial,         // only part of the work stuck (e.g. undo could not take every item)
    Busy             // a Nude Plus job is already pending; nothing new was posted
};

constexpr int kDetailCount = int(Detail::Count); // last two are optional and never affect missing
constexpr int kTierCount = 4;

// One detail category of this ped.  details[] in Snapshot is always kDetailCount long, in Detail order.
struct DetailView {
    Detail kind = Detail::Nipples;
    bool applicable = false;  // false: not a category this sex/character uses (e.g. nipples on a man), hide it
    bool present = false;     // this ped already has an item in this category (kept, never replaced)
    bool ours = false;        // present because Nude Plus added it (as opposed to the ped's own / another mod's)
    uint32_t item = 0;        // worn item hash in this category (0 if none)
    uint32_t variant = 0;
    uint32_t category = 0;    // its MetaPed category (0 if none)
};

// Read-only view of a ped.  inspect() never posts a job, never waits and never changes the ped.
struct Snapshot {
    bool readOk = false;            // metaped::worn succeeded
    Sex sex = Sex::Unknown;
    Character character = Character::Generic;  // model (Lucia/Jason/Mandy/Vicki), body-swap items win for Mandy/Vicki
    Tier tier = Tier::Unknown;      // the palette resolved for this inspection (fallback included)
    Tier upperTier = Tier::Unknown;
    ColourSource colourSource = ColourSource::Fallback;
    int bodyFamily = 0, upperFamily = 0;
    uint32_t upperItem=0,lowerItem=0;
    bool hairSharedOccupied=false, hairUncertain=false;
    bool stockPacks=false, tanReserved=false;
    bool approximate=false; // true for estimates even when an actual palette is available
    bool tierKnown = false;         // usable choice only. Check approximate/source for evidence
    bool tierFallback = false;      // true: no lookup match; manualTier was used as an explicit fallback
    bool autoSkin = true;           // the switch at inspection time
    bool nude = false;              // no clothing/accessory categories worn (metaped::clothing() == 0)
    uint64_t identity = 0;
    uint32_t skin = 0, head = 0;
    int missing = -1;               // applicable categories missing; -1 when !readOk
    std::string why;                // read error, "" when fine
    std::vector<DetailView> details;  // kDetailCount entries, even when !readOk (all present=false)
};

// ---- skin tone table --------------------------------------------------------------------------------------
// BBC's 613-entry female head skin table (nudeplus_data.inc), binary searched.  Returns -1 for an unknown item.
// 0 = LightCaucasian, 1 = DeepBrown/Black, 2 = Olive/Latina, 3 = FairAsian.
int nudeplusFemaleTier(uint32_t headItem);
int nativeShade(uint32_t item); // 0 unknown, 1..6 native skin base family
inline int femaleTier(uint32_t headItem) { return nudeplusFemaleTier(headItem); }

// ---- queries (UI-fiber safe) --------------------------------------------------------------------------------
bool supported(std::string* why = nullptr);           // metaped::canWear
Sex sexOf(const Ped& p);                               // agrees with the registered, supported standard body
Character characterOf(const Ped& p);                   // reads metaped::worn for the Mandy/Vicki body-swap items
bool detailApplicable(Sex sex, Character character, Detail detail);
const char* detailName(Detail detail);                 // stable English id: "nipples", "areolas", "stage skin", ...
const char* text(Result result);                       // short English description, for menus / logs

Snapshot inspect(const Ped& p);                        // per-category "present (kept) / missing"; UI safe
bool complete(const Ped& p, std::string* why = nullptr);  // all applicable categories present
bool isNude(const Ped& p, std::string* why = nullptr);    // no clothing/accessory categories worn
int clothingCount(const Ped& p);                       // categories metaped::clothing() counts; -1 unreadable
bool canUndo(const Ped& p);                            // Nude Plus has added pieces recorded for this ped
bool canDressBack(const Ped& p);                       // apply() saved the clothes it took off for this ped

// ---- jobs: these post work on the worker fiber and return at once (UI callbacks) -----------------------------
void apply(const Ped& p, const std::string& who = "");        // Take Off Everything, then fill the missing details
void fillMissing(const Ped& p, const std::string& who = "");  // only fill missing categories (own details kept)
void repair(const Ped& p, const std::string& who = "");       // alias of fillMissing (verify + refill what is missing)
void afterTakeOff(const Ped& p, const std::string& who = ""); // entry points call this after they took clothes off
void remove(const Ped& p, const std::string& who = "");       // undo: remove only the details Nude Plus added
void dressBack(const Ped& p, const std::string& who = "");    // put the saved clothes back, then remove Nude Plus details
void restoreAll(const Ped& p, const std::string& who = "");   // dressBack if clothes were saved, else remove

// ---- worker-fiber only (WAIT inside; never call from a UI callback) ------------------------------------------
Result applyNow(const Ped& p, const std::string& who = "");        // strip + fill (may take 5-15 s)
Result fillMissingNow(const Ped& p, const std::string& who = "");  // fill missing only (may take up to ~10 s per pass)
Result repairNow(const Ped& p, const std::string& who = "");       // == fillMissingNow
Result afterTakeOffNow(const Ped& p, const std::string& who = ""); // == fillMissingNow (synchronous for job callers)
Result removeNow(const Ped& p, const std::string& who = "");       // remove Nude Plus pieces; verifies
Result dressBackNow(const Ped& p, const std::string& who = "");    // re-dress saved look (best effort) then undo details
Result restoreAllNow(const Ped& p, const std::string& who = "");   // dressBackNow for an outfit, leave a detail-only edit untouched

// ---- async observation (UI fiber safe) ----------------------------------------------------------------------
bool busy();                      // a Nude Plus job is queued or running
Result lastResult();              // result of the most recent Nude Plus job
std::string lastMessage();        // one-line human summary of the most recent Nude Plus job (Chinese, for the menu)
unsigned long long revision();    // increments when a Nude Plus job finishes (poll to detect "done")
size_t pendingJobs();             // queued + running Nude Plus jobs

// ---- lifecycle / menu ---------------------------------------------------------------------------------------
void init();          // load nudeplus.ini once; safe to call repeatedly (from any fiber)
void saveSettings();  // write nudeplus.ini (nudeplus::dataDir)
void tick(double now);  // UI fiber, every frame: prune state + clean up after confirmed redress
void shutdown();      // DllMain detach: drop state (no game calls, no WAIT; settings are written by saveSettings)
}  // namespace nudeplus

namespace nudeplus {void saveSession(); void resumeSession();}
