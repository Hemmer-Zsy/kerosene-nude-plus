#include "bridge.h"
#include "np_locale.h"
#include <array>
namespace bridge {
const KeroseneApiV1* api=nullptr;
uintptr_t host=0;
std::wstring path;
bool live=false;
struct Job { std::function<void()> fn; uintptr_t id=0; };
static std::array<Job,24> jobs_;
static uintptr_t serial=0;
void cancelQueued(){ for(auto& j:jobs_)j={}; }
static void KEROSENE_CALL dispatch(void* p) {
    if(!live)return;
    for(auto& j:jobs_) if(j.id==uintptr_t(p)){
        auto fn=std::move(j.fn); j={};
        entered(); struct Done{~Done(){drained();}}done; fn();
        return;
    }
}
}
namespace jobs {
bool busy(){ return !bridge::live || bridge::at<bool(*)()>(0x125920)(); }
bool post(const char* label, std::function<void()> fn) {
    using namespace bridge;
    if(!live || !fn)return false;
    for(auto& j:jobs_)if(!j.id) {
        j={std::move(fn),++serial};
        if(api->post_job(api->context,label,dispatch,(void*)j.id)==KEROSENE_OK)return true;
        j={}; return false;
    }
    return false;
}
}
namespace util {
std::wstring dataDir(){return bridge::path;}
std::string fmt(const char* f,...){
    char buf[2048]; va_list ap; va_start(ap,f); vsnprintf(buf,sizeof(buf),f,ap); va_end(ap);
    return buf;
}
void log(const char* f,...){
    char buf[2048]; va_list ap; va_start(ap,f); vsnprintf(buf,sizeof(buf),f,ap); va_end(ap);
    if(auto a=bridge::api)a->log(a->context,KEROSENE_LOG_INFO,buf);
}
void notify(const char* f,...){
    char buf[2048]; va_list ap; va_start(ap,f); vsnprintf(buf,sizeof(buf),f,ap); va_end(ap);
    if(auto a=bridge::api)a->notify(a->context,nptext::message(buf).c_str());
}
std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) {
        char c = *s;
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
        h += static_cast<uint8_t>(c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}
std::wstring toWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], n);
    return out;
}

bool fileExists(const std::wstring& p) {
    
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
void addLines(std::vector<std::string>& lines, std::string& cur, const char* buf, size_t n, bool first) {
    size_t i = 0;
    if (first && n >= 3 && (unsigned char)buf[0] == 0xEF && (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF)
        i = 3;  // UTF-8 BOM
    for (; i < n; ++i) {
        if (buf[i] == '\n') {
            if (!cur.empty() && cur.back() == '\r') cur.pop_back();
            lines.push_back(cur);
            cur.clear();
        } else {
            cur += buf[i];
        }
    }
}

std::vector<std::string> readLines(const std::wstring& path) {
    std::vector<std::string> lines;
    std::string cur;
    std::string pending;
    {
        FILE* f = _wfopen(path.c_str(), L"rb");
        if (!f) return lines;
        char buf[4096];
        size_t n;
        bool first = true;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
            addLines(lines, cur, buf, n, first);
            first = false;
        }
        fclose(f);
    }
    if (!cur.empty()) {
        if (cur.back() == '\r') cur.pop_back();
        lines.push_back(cur);
    }
    return lines;
}

// Write to a temp file and swap it in, so a crash mid-write never leaves a half file.
bool writeNow(const std::wstring& path, const std::string& text) {
    std::wstring tmp = path + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return false;
    bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    ok = fclose(f) == 0 && ok;
    if (!ok) { DeleteFileW(tmp.c_str()); return false; }
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}
bool writeFile(const std::wstring& path,const std::string& text){return writeNow(path,text);}
double now() {
    static const double inv = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return 1.0 / double(f.QuadPart);
    }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return double(c.QuadPart) * inv;
}
bool Ini::load(const std::wstring& path) {
    kv.clear();
    if (!fileExists(path)) return false;
    for (const std::string& raw : readLines(path)) {
        std::string l = trim(raw);
        if (l.empty() || l[0] == '#' || l[0] == ';' || l[0] == '[') continue;
        size_t eq = l.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(l.substr(0, eq));
        // Up to 0.10.1 Visuals saved settings.ini with "Kerosene settings" as its header, with no # and no line break, so
        // it stuck to the first key ("Kerosene settingsvis_ped"), once more with every save: the key is read back as it was.
        static const std::string kStuck = "Kerosene settings";
        while (key.size() > kStuck.size() && key.compare(0, kStuck.size(), kStuck) == 0) key.erase(0, kStuck.size());
        set(key, trim(l.substr(eq + 1)));
    }
    return true;
}

bool Ini::save(const std::wstring& path, const char* header) const {
    std::string out;
    if (header) out += header;
    for (const auto& p : kv) out += p.first + "=" + p.second + "\n";
    return writeFile(path, out);
}

void Ini::saveSoon(const std::wstring& path, const char* header) const {save(path,header);}
std::string Ini::get(const std::string& k, const std::string& def) const {
    for (const auto& p : kv)
        if (p.first == k) return p.second;
    return def;
}

float Ini::getf(const std::string& k, float def) const {
    std::string v = get(k);
    if (v.empty()) return def;
    char* end = nullptr;
    float f = strtof(v.c_str(), &end);
    return (end && end != v.c_str() && std::isfinite(f)) ? f : def;
}

int Ini::geti(const std::string& k, int def) const {
    std::string v = get(k);
    if (v.empty()) return def;
    char* end = nullptr;
    long n = strtol(v.c_str(), &end, 0);
    return (end && end != v.c_str()) ? int(n) : def;
}

void Ini::set(const std::string& k, const std::string& v) {
    for (auto& p : kv)
        if (p.first == k) { p.second = v; return; }
    kv.emplace_back(k, v);
}

void Ini::setf(const std::string& k, float v) { set(k, fmt("%.4f", v)); }
void Ini::seti(const std::string& k, int v) { set(k, fmt("%d", v)); }

}  // namespace util

