// Included inside namespace nudeplus. Versioned, per-process undo handoff.
// No object layout, heap addresses from Worn::def, raw structs, UI state,
// outstanding requests or keep flags cross the module boundary. ownerToken
// is an opaque equality check only; the decoder never dereferences it.
namespace session_data {
using Bytes = std::vector<BYTE>;
using Rows = std::vector<metaped::Worn>;
constexpr uint32_t magic = 0x3153504eu; // NPS1, little endian
constexpr uint32_t version = 1;
constexpr size_t maxRows = 512;          // metaped::kMaxComponents
constexpr int maxLooks = 128;           // looks::kMostLooks
constexpr DWORD maxFile = 6u * 1024u * 1024u;
constexpr DWORD maxPlain = maxFile - 65536u;
constexpr uint32_t absent = 0xffffffffu;
static_assert(kMaxStates * (80 + maxRows * (4 * 32 + 28)) + 24 < maxPlain);

struct File {
    HANDLE h;
    explicit File(HANDLE value) : h(value) {}
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    ~File() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
};
struct ProtectedBuffer {
    DATA_BLOB b{};
    ProtectedBuffer() = default;
    ProtectedBuffer(const ProtectedBuffer&) = delete;
    ProtectedBuffer& operator=(const ProtectedBuffer&) = delete;
    ~ProtectedBuffer() {
        if (b.pbData) {
            SecureZeroMemory(b.pbData, b.cbData);
            LocalFree(b.pbData);
        }
    }
};

struct Output {
    Bytes data;
    ~Output() { if (!data.empty()) SecureZeroMemory(data.data(), data.size()); }
    void u32(uint32_t n) {
        for (unsigned i = 0; i != 32; i += 8) data.push_back(BYTE(n >> i));
    }
    void u64(uint64_t n) { u32(uint32_t(n)); u32(uint32_t(n >> 32)); }
    DATA_BLOB blob() { return {DWORD(data.size()), data.data()}; }
};

struct Input {
    const BYTE* p;
    size_t left;
    bool good = true;
    uint32_t u32() {
        if (left < 4) { good = false; return 0; }
        const auto n = uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
                       (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
        p += 4;
        left -= 4;
        return n;
    }
    uint64_t u64() {
        const auto low = u32();
        return uint64_t(low) | (uint64_t(u32()) << 32);
    }
};

bool processStamp(Output& out) {
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user) ||
        !(created.dwLowDateTime || created.dwHighDateTime)) return false;
    out.u32(magic);
    out.u32(version);
    out.u32(GetCurrentProcessId());
    out.u32(created.dwLowDateTime);
    out.u32(created.dwHighDateTime);
    return true;
}

// Save-side validation uses only the memory snapshot. LOD bytes and type
// bits come from the original records and are not regenerated from Base.
bool validKey(const metaped::PieceKey& k, uint32_t item) {
    return item && uint32_t(k.lo) == item && (k.hi >> 24) == 0xff &&
           k.gender >= 0 && k.gender <= 15 && int((k.hi >> 4) & 15u) == k.gender;
}
bool validWorn(const metaped::Worn& w) {
    if (w.keyAt == -1) return !w.key.lo && !w.key.hi && w.key.gender == -1;
    return w.keyAt >= 0 && w.keyAt <= 0x20 && !(w.keyAt & 3) && validKey(w.key, w.item);
}
bool transferable(const PedState& s) {
    if (!s.ped.valid() || !s.model || !s.identity || !s.ownerToken || s.lastVerified.empty() ||
        s.unsettled || s.recoveryPending || !s.pausedBase.empty() || s.deferredDressUntil != 0 ||
        (s.savedClothes.empty() && s.added.empty() && !s.sized)) return false;
    if (s.savedClothes.size() > maxRows || s.savedClothes.empty() != s.original.empty() ||
        s.originalLook < -1 || s.originalLook >= maxLooks ||
        ((s.originalLook >= 0) != (s.lookToken != 0)) ||
        (s.originalLook >= 0 && s.original.empty())) return false;
    for (const auto* list : {&s.original, &s.lastVerified, &s.owned, &s.added})
        if (list->size() > maxRows || !std::all_of(list->begin(), list->end(), validWorn)) return false;
    for (const auto& c : s.savedClothes) {
        if (!c.item || !c.cat || !c.exact || uint32_t(c.key.lo) != c.item || !uint32_t(c.key.lo >> 32))
            return false;
        if (c.haveKey) {
            if (!validKey(c.key, c.item)) return false;
        } else if (c.key.hi || c.key.gender != -1) return false;
        const auto source = [&](const auto& w) {
            return c.item == w.item && c.cat == w.cat && uint32_t(c.key.lo >> 32) == wornVariant(w);
        };
        if (std::none_of(s.original.begin(), s.original.end(), source)) return false;
    }
    for (const auto& a : s.added) {
        const auto same = [&](const auto& w) { return matches(w, a); };
        if (!a.item || !a.cat || !wornVariant(a) ||
            std::count_if(s.lastVerified.begin(), s.lastVerified.end(), same) != 1 ||
            std::count_if(s.added.begin(), s.added.end(), same) != 1 ||
            std::any_of(s.original.begin(), s.original.end(), same) ||
            std::any_of(s.owned.begin(), s.owned.end(), same)) return false;
    }
    return true;
}

void putKey(Output& o, const metaped::PieceKey& k) {
    o.u64(k.lo);
    o.u32(k.hi);
    o.u32(k.gender < 0 ? absent : uint32_t(k.gender));
}
bool getKey(Input& in, metaped::PieceKey& k) {
    k.lo = in.u64();
    k.hi = in.u32();
    const auto g = in.u32();
    if (!in.good || (g != absent && g > 15)) return false;
    k.gender = g == absent ? -1 : int(g);
    return true;
}
void encode(Output& o, const PedState& s) {
    o.u64(s.ped.a);
    o.u64(s.ped.b);
    o.u64(s.model);
    o.u64(s.identity);
    o.u64(s.ownerToken);
    o.u32((s.wasPlayer ? 1u : 0u) | (s.bare ? 2u : 0u) | (s.sized ? 4u : 0u));
    o.u32(s.originalLook < 0 ? absent : uint32_t(s.originalLook));
    o.u32(s.lookToken);
    for (const auto* list : {&s.original, &s.lastVerified, &s.owned, &s.added}) {
        o.u32(uint32_t(list->size()));
        for (const auto& w : *list) {
            o.u32(w.item);
            o.u32(w.cat);
            o.u32(w.recordVariant);
            o.u32(w.keyAt < 0 ? absent : uint32_t(w.keyAt));
            putKey(o, w.key);
        }
    }
    o.u32(uint32_t(s.savedClothes.size()));
    for (const auto& c : s.savedClothes) {
        o.u32(c.item);
        o.u32(c.cat);
        o.u32((c.haveKey ? 1u : 0u) | (c.exact ? 2u : 0u));
        putKey(o, c.key);
    }
}
bool decode(Input& in, PedState& s) {
    s.ped.a = in.u64();
    s.ped.b = in.u64();
    s.model = in.u64();
    s.identity = in.u64();
    s.ownerToken = in.u64();
    const auto flags = in.u32();
    const auto look = in.u32();
    s.lookToken = in.u32();
    if (!in.good || flags > 7 || (look != absent && look >= uint32_t(maxLooks))) return false;
    s.wasPlayer = (flags & 1) != 0;
    s.bare = (flags & 2) != 0;
    s.sized = (flags & 4) != 0;
    s.originalLook = look == absent ? -1 : int(look);
    for (auto* list : {&s.original, &s.lastVerified, &s.owned, &s.added}) {
        const auto n = in.u32();
        if (!in.good || n > maxRows || n > in.left / 32) return false;
        list->resize(n);
        for (auto& w : *list) {
            w.def = 0;
            w.item = in.u32();
            w.cat = in.u32();
            w.recordVariant = in.u32();
            const auto pos = in.u32();
            if (pos != absent && (pos > 0x20 || (pos & 3))) return false;
            w.keyAt = pos == absent ? -1 : int(pos);
            if (!getKey(in, w.key)) return false;
        }
    }
    const auto n = in.u32();
    if (!in.good || n > maxRows || n > in.left / 28) return false;
    s.savedClothes.resize(n);
    for (auto& c : s.savedClothes) {
        c.item = in.u32();
        c.cat = in.u32();
        const auto cf = in.u32();
        if (cf != 2 && cf != 3) return false;
        c.exact = true;
        c.haveKey = (cf & 1) != 0;
        if (!getKey(in, c.key)) return false;
    }
    return in.good && transferable(s);
}

bool saveTo(const std::wstring& dest) {
    if (g_states.empty() || g_states.size() > kMaxStates) return false;
    Output stamp, body;
    if (!processStamp(stamp)) return false;
    std::vector<const PedState*> selected;
    for (const auto& entry : g_states) {
        const auto& s = entry.second;
        if (entry.first.first == s.ped.a && entry.first.second == s.ped.b && transferable(s))
            selected.push_back(&s);
    }
    if (selected.empty()) return false;
    body.data = stamp.data;
    body.u32(uint32_t(selected.size()));
    for (const auto* s : selected) encode(body, *s);
    if (body.data.size() > maxPlain) return false;
    auto context = stamp.blob();
    auto payload = body.blob();
    ProtectedBuffer sealed;
    if (!CryptProtectData(&payload, nullptr, &context, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &sealed.b) ||
        !sealed.b.pbData || !sealed.b.cbData || sealed.b.cbData > maxFile - 4) return false;

    const auto staging = dest + L".tmp";
    DeleteFileW(staging.c_str());
    bool ok = false;
    {
        File file(CreateFileW(staging.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr));
        if (file.h == INVALID_HANDLE_VALUE) return false;
        DWORD n = 0;
        ok = WriteFile(file.h, &sealed.b.cbData, 4, &n, nullptr) && n == 4 &&
             WriteFile(file.h, sealed.b.pbData, sealed.b.cbData, &n, nullptr) && n == sealed.b.cbData &&
             FlushFileBuffers(file.h);
    }
    if (ok && MoveFileExW(staging.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(staging.c_str());
    return false;
}

bool consume(const std::wstring& path, Bytes& ciphertext) {
    // Exclusive one-shot read: malformed, old and mismatched handoffs are
    // retired too. Do not follow a file reparse point.
    File file(CreateFileW(path.c_str(), GENERIC_READ | DELETE, 0, nullptr, OPEN_EXISTING,
                          FILE_FLAG_DELETE_ON_CLOSE | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (file.h == INVALID_HANDLE_VALUE || GetFileType(file.h) != FILE_TYPE_DISK) return false;
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file.h, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
        info.nNumberOfLinks != 1 || info.nFileSizeHigh || info.nFileSizeLow <= 4 || info.nFileSizeLow > maxFile)
        return false;
    DWORD size = 0, n = 0;
    if (!ReadFile(file.h, &size, 4, &n, nullptr) || n != 4 || size != info.nFileSizeLow - 4) return false;
    ciphertext.resize(size);
    return ReadFile(file.h, ciphertext.data(), size, &n, nullptr) && n == size;
}

bool readAll(const std::wstring& path, std::vector<PedState>& decoded) {
    Bytes ciphertext;
    if (!consume(path, ciphertext)) return false;
    Output stamp;
    if (!processStamp(stamp)) return false;
    auto context = stamp.blob();
    DATA_BLOB payload{DWORD(ciphertext.size()), ciphertext.data()};
    ProtectedBuffer plain;
    if (!CryptUnprotectData(&payload, nullptr, &context, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &plain.b) ||
        !plain.b.pbData || plain.b.cbData > maxPlain || plain.b.cbData < stamp.data.size() + 4 ||
        memcmp(plain.b.pbData, stamp.data.data(), stamp.data.size())) return false;
    Input in{plain.b.pbData + stamp.data.size(), plain.b.cbData - stamp.data.size()};
    const auto count = in.u32();
    if (!count || count > kMaxStates || count > in.left / 72) return false;
    decoded.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        PedState s{};
        if (!decode(in, s)) return false;
        for (const auto& prior : decoded) if (prior.ped == s.ped) return false;
        decoded.emplace_back(std::move(s));
    }
    return in.good && !in.left;
}

// The actor still has to be the live owner, in the same role and in the exact
// observed look. All entity checks are confined to resume on the script fiber.
bool confirm(const PedState& s) {
    const auto& p = s.ped;
    if (!game::exists(p) || game::modelOf(p) != s.model || (game::me() == p) != s.wasPlayer ||
        metaped::pedObject(p) != s.ownerToken || !eligible(p)) return false;
    Rows live;
    if (!metaped::worn(p, &live, nullptr) || !sameLook(s.lastVerified, live) ||
        fingerprint(p, live, nullptr) != s.identity ||
        (!s.original.empty() && fingerprint(p, s.original, nullptr) != s.identity)) return false;
    for (const auto& w : s.added) if (!isDetailCategory(w.cat)) return false;
    for (const auto& c : s.savedClothes)
        if (metaped::preserveOrnament(c.cat, c.item) || isDetailCategory(c.cat)) return false;
    return true;
}
} // namespace session_data

void saveSession() {
    std::wstring path;
    try {
        auto dir = util::dataDir();
        if (dir.empty()) return;
        path = dir + L"reload.bin";
        if (!session_data::saveTo(path)) DeleteFileW(path.c_str());
    } catch (...) {
        // The unload callback cannot consult the host, log, or propagate.
        if (!path.empty()) DeleteFileW(path.c_str());
    }
}

void resumeSession() {
    try {
        if (busy() || !safeScene()) return;
        auto dir = util::dataDir();
        if (dir.empty()) return;
        std::vector<PedState> records;
        if (!session_data::readAll(dir + L"reload.bin", records)) return;
        // Validate the entire byte stream before admitting any record. A
        // different or vanished actor invalidates only that actor's record.
        for (auto& s : records) {
            if (g_states.size() >= kMaxStates) break;
            const auto key = std::make_pair(s.ped.a, s.ped.b);
            if (g_states.count(key) || !session_data::confirm(s)) continue;
            if (s.originalLook >= 0 && !wardrobe::resumeLook(s.ped, s.originalLook, s.lookToken, s.original))
                continue;
            s.when = util::now();
            s.retryAt = s.when + 1.;
            g_states.emplace(key, std::move(s));
            ++g_revision;
        }
    } catch (...) {
        // No outfit is submitted, even on allocation or validation failure.
    }
}
