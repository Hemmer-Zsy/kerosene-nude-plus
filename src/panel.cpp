#include "panel.h"
#include "kerosene.h"
#include "nudeplus.h"
#include "bridge.h"
#include "np_locale.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace peds { const char* knownName(uint64_t model); }

namespace npaddon {
using nptext::L;
namespace {
using nudeplus::Character;
using nudeplus::Detail;
using nudeplus::Sex;

constexpr Detail detailKinds[] = {
    Detail::Nipples, Detail::Areolas, Detail::Genitals, Detail::PubicHair, Detail::StageSkin
};
constexpr const char* detailNames[] = {"乳头", "乳晕", "下体", "阴毛", "肤色层"};
constexpr const char* partNames[] = {
    "长度", "粗细", "龟头大小", "睾丸大小", "胸围", "臀围", "胸部高度", "胸部间距", "胸部圆润度"
};
constexpr int detailCount = sizeof(detailKinds) / sizeof(*detailKinds);
constexpr int parts = bodyshape::kSizePartCount;
static_assert(sizeof(partNames) / sizeof(*partNames) == parts);
static_assert(sizeof(detailNames) / sizeof(*detailNames) == detailCount);

// Handles live for one activation. Never hand the host a pointer into a snapshot.
struct Row {
    KeroItem item = 0;
    bool visible = true;
    std::string text, description;
    const char* key=nullptr;
    const char* hint=nullptr;
};
struct Control {
    int part = 0, pct = 100;
    bool pending = false;
    Row slider, reset;
};
struct Panel {
    const KeroseneApiV1* api = nullptr;
    Ped ped{};
    uint64_t model = 0, identity = 0, revision = 0;
    bool requested = false, visited = false, open = false, dirty = true;
    double due = 0;
    Row take, keep, dress, person, details[detailCount], unavailable, save, discard, resetAll, help;
    bool translate=false;
    int keepShown = -1; // display cache only, never saved or used for game logic
    Control controls[parts];
};
Panel panel;

void show(Row& row, bool visible) {
    if (row.visible == visible) return;
    const auto* a = panel.api;
    if (a->item_set_visible(a->context, row.item, visible) == KEROSENE_OK) row.visible = visible;
}

void describe(Row& row, const std::string& value) {
    if (row.description == value) return;
    const auto* a = panel.api;
    if (a->item_set_description(a->context, row.item, value.c_str()) == KEROSENE_OK) row.description = value;
}

void KEROSENE_CALL readText(void* user, char* out, uint32_t capacity) {
    if (!out || !capacity) return;
    out[0] = 0;
    if (!panel.api) return;
    panel.requested = true;
    const auto& text = static_cast<Row*>(user)->text;
    size_t n = text.size();
    if (n >= capacity) {
        n = capacity - 1;
        while (n && (static_cast<unsigned char>(text[n]) & 0xC0) == 0x80) --n;
    }
    std::memcpy(out, text.data(), n);
    out[n] = 0;
}

std::string hexKey(uint64_t value, int digits = 8) {
    char out[20]{};
    std::snprintf(out, sizeof(out), "%0*llX", digits, static_cast<unsigned long long>(value));
    return out;
}

std::string person(const nudeplus::Snapshot& s, const char* modelName) {
    if (!panel.model) return L("暂无人物");
    if (!s.readOk) return L(s.sex == Sex::Unknown ? "无法确认体型" : "外观读取中");
    switch (s.character) {
    case Character::Lucia: return L("露西亚");
    case Character::Jason: return L("杰森");
    case Character::Mandy: return L("曼迪");
    case Character::Vicki: return L("维琪");
    default:
        if (modelName && *modelName) return modelName;
        return std::string(L(s.sex == Sex::Male ? "男" : "女")) + " · " + hexKey(s.head);
    }
}

// Display the actual pack, never a predicted style, colour or anatomical classification.
std::string packName(uint32_t variant) {
    switch (variant) {
    case 0: return L("未读到款式");
    case 0x44E21C90u: return L("基础款");
    case 0x339EBDBAu: return L("变体款");
    case 0x9D90363Bu: return "V2";
    case 0x8F1D1955u: return "V3";
    case 0xC152FDC0u: return "V4";
    default: return hexKey(variant);
    }
}

std::string style(const nudeplus::DetailView& d) {
    if (d.kind == Detail::Genitals) return packName(d.variant);
    if (d.kind == Detail::PubicHair) {
        switch (d.item) {
        case 0x7E843F4Du: case 0xAB811A72u: return L("款式一");
        case 0x1058A252u: case 0xD3D9803Du: return L("款式二");
        case 0x3ABED547u: case 0x5A0A328Bu: return L("款式三");
        case 0x76978833u: return L("杰森款");
        }
    }
    return hexKey(d.item);
}

void updateDetails(const nudeplus::Snapshot& snap) {
    const char* modelName = panel.model ? peds::knownName(panel.model) : nullptr;
    panel.person.text = person(snap, modelName);
    std::string description = L("请等待人物载入。");
    if (panel.model) {
        description = modelName ? std::string(modelName) + " · " : std::string(L("当前模型"))+" ";
        description += hexKey(panel.model, 16);
        if (snap.readOk) {
            description += std::string(" · ")+L(snap.sex == Sex::Male ? "男" : "女");
            description += std::string(" · ")+L("头部")+" "+hexKey(snap.head);
        } else description += std::string(" · ")+L("暂时无法读取完整外观。");
    }
    describe(panel.person, description);
    for (int i = 0; i < detailCount; ++i) {
        auto& row = panel.details[i];
        const auto index = static_cast<size_t>(detailKinds[i]);
        const bool visible = snap.readOk && index < snap.details.size() && snap.details[index].applicable;
        show(row, visible);
        if (!visible) continue;
        const auto& d = snap.details[index];
        if (d.present) {
            row.text = L(d.ours ? "已补" : "原有");
            if(d.kind!=Detail::Genitals || d.variant)row.text+=" · "+style(d);
            describe(row, std::string(L("当前部件"))+" " + hexKey(d.item) + " · "+ L("模型款式")+" " + packName(d.variant) +
                (d.variant ? " (" + hexKey(d.variant) + ")" : ""));
        } else if (d.kind == Detail::PubicHair && snap.hairUncertain) {
            row.text = L("原件未分类");
            describe(row, L("无法确认原件类型，保留现状。"));
        } else {
            row.text = L("缺失");
            describe(row, L("当前外观中未读到这项细节。"));
        }
    }
}

// A slider callback can arrive between a model change and the next refresh. Recheck
// the live identity here even if the game reused the same entity reference.
bool canEdit() {
    panel.requested = true;
    panel.dirty = true;
    return panel.api && panel.open && panel.identity && !nudeplus::busy() && nudeplus::safeScene() &&
        panel.ped == game::me() && nudeplus::eligible(panel.ped) &&
        panel.model == game::modelOf(panel.ped) && panel.identity == nudeplus::identityOf(panel.ped);
}

void rejected() {
    if (panel.api) panel.api->notify(panel.api->context, L("人物已变化或暂不可调整，未保存这次更改。"));
}
void syncKeep() {
    if(!panel.api || !panel.keep.item)return;
    const int value=bridge::playerKeeping()?1:0;
    if(value!=panel.keepShown &&
       panel.api->item_set_toggle(panel.api->context,panel.keep.item,value)==KEROSENE_OK)
        panel.keepShown=value;
}
bool readyToStart() {
    if(!panel.api || !bridge::live)return false;
    const Ped p=game::me();
    if(nudeplus::busy() || !nudeplus::safeScene() || !nudeplus::eligible(p) ||
       (panel.open && panel.identity && (panel.ped!=p || panel.model!=game::modelOf(p) ||
          panel.identity!=nudeplus::identityOf(p)))) {
        panel.api->notify(panel.api->context,L("人物或场景暂不可用，请稍后重试。"));
        return false;
    }
    return true;
}
void KEROSENE_CALL take(void*) {
    panel.dirty=panel.requested=true;
    if(readyToStart())bridge::playerTake();
    syncKeep();
}
void KEROSENE_CALL dress(void*) {
    panel.dirty=panel.requested=true;
    if(readyToStart())bridge::playerDress();
    syncKeep();
}
void KEROSENE_CALL keep(void*,int32_t value) {
    panel.dirty=panel.requested=true;
    // The host sets the widget before calling us. Re-read the real value
    // even if the attempt was denied, or the host turned itself off.
    panel.keepShown=-1;
    const bool want=value!=0;
    if(want!=bridge::playerKeeping() && (!want || readyToStart()))
        bridge::playerSetKeeping(want);
    syncKeep();
}

void KEROSENE_CALL adjust(void* user, int32_t pct) {
    auto& c = *static_cast<Control*>(user);
    if (canEdit() && c.slider.visible && bodyshape::sizeWrite(panel.ped, c.part, float(pct))) {
        c.pct = pct;
        return;
    }
    if (panel.api) panel.api->item_set_int(panel.api->context, c.slider.item, c.pct);
    rejected();
}

void KEROSENE_CALL resetOne(void* user) {
    const auto& c = *static_cast<Control*>(user);
    if (!canEdit() || !c.reset.visible || !bodyshape::sizeReset(panel.ped, c.part)) rejected();
}

void KEROSENE_CALL resetAll(void*) {
    if (!canEdit() || !panel.resetAll.visible || !bodyshape::sizeResetAll(panel.ped)) rejected();
}

void KEROSENE_CALL save(void*) {
    if (canEdit() && panel.save.visible) nudeplus::rememberProfile(panel.ped);
    else rejected();
}

void KEROSENE_CALL discard(void*) {
    if (canEdit() && panel.discard.visible) nudeplus::resetProfile(panel.ped);
    else rejected();
}

std::string literalLabel(const std::string&);
void updateSizes(const nudeplus::Snapshot& snap) {
    const auto* a = panel.api;
    const auto& p = panel.ped;
    const bool male = snap.sex == Sex::Male;
    float values[parts]{};
    const bool supported = panel.identity && nudeplus::eligible(p) && bodyshape::sizeRead(p, values, parts);
    const unsigned written = supported && male ? bodyshape::sizeWrittenMask(p) : 0;
    bool any = false;
    for (auto& c : panel.controls) {
        const int i = c.part;
        const bool visible = supported && (male == (i < bodyshape::kSizeBreast)) && bodyshape::sizePartSupported(p, i);
        show(c.slider, visible);
        const int pct = int(values[i] + .5f);
        show(c.reset, visible && pct != 100);
        if (!visible) continue;
        any = true;
        if (pct != c.pct && a->item_set_int(a->context, c.slider.item, pct) == KEROSENE_OK) c.pct = pct;
        const bool pending = male && pct != 100 && !(written & (1u << i));
        if (pending != c.pending) {
            const std::string label = std::string(L(partNames[i])) + (pending ? " …" : "");
            const std::string hint=(pending?std::string(L("待生效"))+" · ":"")+L(c.slider.hint);
            if (a->item_set_label(a->context, c.slider.item, literalLabel(label).c_str()) == KEROSENE_OK &&
                a->item_set_description(a->context,c.slider.item,hint.c_str())==KEROSENE_OK)c.pending=pending;
        }
    }
    show(panel.save, any);
    show(panel.discard, any);
    show(panel.resetAll, any);
    show(panel.unavailable, snap.readOk && !any);
}
std::string resetLabel(int part) {
    return std::string(L("恢复"))+(nptext::chinese()?"":" · ")+L(partNames[part]);
}
// All active and hidden rows change together. Keep handles, slider values,
// scroll position and the official toggle. Never call an action on relabel.
std::string literalLabel(const std::string& s) {
    // Avoid Kerosene translating English a second time when the user has
    // changed Language to English and the previous dictionary is still active.
    if(!strcmp(nptext::language(),"en-US") && strcmp(bridge::at<const char*>(0x708748),"en-US"))
        return s+"\xE2\x81\xA0";
    return s;
}
bool refreshText() {
    auto a=panel.api;
    bool ok=nptext::title();
    auto label=[&](Row& r,const std::string& value){
        if(a->item_set_label(a->context,r.item,literalLabel(value).c_str())!=KEROSENE_OK)ok=false;
    };
    auto hint=[&](Row& r,const char* value){
        if(a->item_set_description(a->context,r.item,L(value))!=KEROSENE_OK)ok=false;
    };
    auto fixed=[&](Row& r){
        if(r.key)label(r,L(r.key));
        if(r.hint)hint(r,r.hint);
    };
    fixed(panel.take);fixed(panel.keep);fixed(panel.dress);fixed(panel.person);
    fixed(panel.unavailable);fixed(panel.save);fixed(panel.discard);fixed(panel.resetAll);fixed(panel.help);
    panel.unavailable.text=L("当前无法调整");
    panel.person.text=L("读取中");
    for(auto& r:panel.details){fixed(r);r.text.clear();describe(r,"");}
    describe(panel.person,"");
    for(auto& c:panel.controls){
        std::string title=L(partNames[c.part]);
        if(c.pending)title+=" …";
        label(c.slider,title);
        if(c.pending){
            auto pending=std::string(L("待生效"))+" · "+L(c.slider.hint);
            if(a->item_set_description(a->context,c.slider.item,pending.c_str())!=KEROSENE_OK)ok=false;
        }else hint(c.slider,c.slider.hint);
        label(c.reset,resetLabel(c.part));
        hint(c.reset,c.reset.hint);
    }
    panel.dirty=true; panel.due=0;
    util::log("Nude Plus locale=%s title=%s action=%s toggle=%s dress=%s footer=%s %s rows=32 ok=%d",nptext::language(),L("全裸优化"),L("全脱"),L("保持全脱"),L("穿回"),L(panel.help.key),panel.help.text.c_str(),int(ok));
    return ok;
}
}  // namespace

void clearPanel() { panel = Panel{}; }

bool buildPanel(const KeroseneApiV1* api) {
    clearPanel();
    if (!api || api->abi_major != KEROSENE_ADDON_ABI_MAJOR || api->abi_minor < 3 ||
        !KEROSENE_API_HAS(api, get_state) || !api->get_state || !api->menu_create ||
        !api->add_info || !api->add_int || !api->add_action || !api->item_set_int || !api->item_set_label ||
        !api->add_toggle || !api->item_set_toggle ||
        !api->item_set_description || !api->item_set_visible || !api->notify) return false;
    auto* ctx = api->context;
    nptext::sync();
    const auto menu = api->menu_create(ctx, L("全裸优化"));
    if (!menu) return false;
    panel.api = api;
    bool ok = true;
    auto add = [&](Row& r, KeroItem handle, bool visible = false) {
        r.item = handle;
        if (!handle) { ok = false; return; }
        show(r, visible);
        if (r.visible != visible) ok = false;
    };
    auto info = [&](Row& r, const char* title, bool visible = false) {
        r.key=title;
        add(r, api->add_info(ctx, menu, L(title), "", readText, &r), visible);
    };
    panel.take.key="全脱"; panel.take.hint="脱下当前人物的衣物和装备，保留头面配件和首饰，补齐缺失的细节。";
    add(panel.take, api->add_action(ctx,menu,L(panel.take.key),L(panel.take.hint),take,nullptr),true);
    panel.keepShown=bridge::playerKeeping()?1:0;
    panel.keep.key="保持全脱"; panel.keep.hint="和衣柜共用同一个开关。关掉后不会自动穿衣，想穿回原装就点「穿回」。";
    add(panel.keep, api->add_toggle(ctx,menu,L(panel.keep.key),L(panel.keep.hint),panel.keepShown,keep,nullptr),true);
    panel.dress.key="穿回"; panel.dress.hint="关闭保持全脱，移除插件补件，穿回保存的原装并核对完整外观。";
    add(panel.dress,api->add_action(ctx,menu,L(panel.dress.key),L(panel.dress.hint),dress,nullptr),true);
    panel.person.text = L("读取中");
    info(panel.person, "当前人物", true);
    for (int i = 0; i < detailCount; ++i) info(panel.details[i], detailNames[i]);
    panel.unavailable.text = L("当前无法调整");
    info(panel.unavailable, "大小调整");
    for (int i = 0; i < parts; ++i) {
        auto& c = panel.controls[i];
        c.part = i;
        c.slider.hint="100% 为本人原始大小。选择「记住这套」后保存。";
        add(c.slider, api->add_int(ctx, menu, L(partNames[i]),
            L(c.slider.hint), 100, int(bodyshape::sizePartMin(i)),
            int(bodyshape::sizePartMax(i)), i < bodyshape::kSizeBreast ? 1 : 5, "%d%%", adjust, &c));
    }
    panel.save.key="记住这套"; panel.save.hint="保存当前人物的档案和大小。";
    add(panel.save, api->add_action(ctx,menu,L(panel.save.key),L(panel.save.hint), save, nullptr));
    panel.discard.key="放弃临时调整"; panel.discard.hint="回到上次保存的设置。";
    add(panel.discard, api->add_action(ctx,menu,L(panel.discard.key),L(panel.discard.hint), discard, nullptr));
    panel.resetAll.key="全部恢复 100%"; panel.resetAll.hint="还原当前人物的所有尺寸。";
    add(panel.resetAll, api->add_action(ctx,menu,L(panel.resetAll.key),L(panel.resetAll.hint), resetAll, nullptr));
    for (auto& c : panel.controls) {
        const auto label = resetLabel(c.part);
        c.reset.hint="只把这一项恢复到 100%。";
        add(c.reset, api->add_action(ctx, menu, label.c_str(), L(c.reset.hint), resetOne, &c));
    }
    panel.help.key="怎么用";
    panel.help.hint="在 Kerosene 的衣柜里照常点「全脱」或「保持全脱」就行。角色原有的细节不动，缺的会自动补上。这页也能全脱、保持全脱和穿回。想调大小，就用上面的滑条。";
    panel.help.text="v" NUDE_PLUS_VERSION;
    add(panel.help, api->add_info(ctx, menu, L(panel.help.key), L(panel.help.hint), readText, &panel.help), true);
    if(ok)ok=refreshText();
    if (!ok) clearPanel();  // caller must fail init so the host retires partial rows
    return ok;
}

void panelTick(double now) {
    const auto* a = panel.api;
    if(a && nptext::sync())panel.translate=true;
    if(a && panel.translate)panel.translate=!refreshText();
    syncKeep();
    if (!a || (!panel.requested && !panel.visited)) return;
    if (!(a->get_state(a->context) & KEROSENE_STATE_MENU_OPEN)) {
        panel.open = false;
        panel.requested = false;
        panel.dirty = true;
        panel.identity = 0;
        return;
    }
    // The host remembers its scroll position across close/reopen. A previous
    // visit may therefore resume directly on a slider with all info offscreen.
    panel.visited = panel.open = true;
    const uint64_t revision = nudeplus::revision();
    // 1.3 exposes global menu visibility only. Poll while our info rows
    // are actually drawn, and after edits or outfit changes when scrolled.
    if (!panel.requested && !panel.dirty && panel.revision == revision) return;
    panel.requested = false;
    if (!panel.dirty && now < panel.due && panel.revision == revision) return;
    panel.dirty = false;
    panel.due = now + .25;
    panel.revision = revision;
    panel.ped = game::me();
    panel.model = game::exists(panel.ped) ? game::modelOf(panel.ped) : 0;
    const auto snap = panel.model ? nudeplus::inspect(panel.ped) : nudeplus::Snapshot{};
    panel.identity = snap.readOk ? snap.identity : 0;
    updateDetails(snap);
    updateSizes(snap);
}
}  // namespace npaddon
