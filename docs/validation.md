# Nude Plus 1.0 · Test results / 验收记录

[Environment / 测试环境](compatibility.md) · [Offline tests / 离线测试](../tests/README.md)

## Wardrobe paths / 衣柜入口

| [Kerosene 0.14.0-alpha](https://github.com/ACDevkit/Kerosene/releases/tag/v0.14.0-alpha) | Behavior / 行为 |
| --- | --- |
| `README.md` 107–109 | Wardrobe for Jason, Lucia and any ped / 支持主角及其他人物 |
| `src/metaped.cpp` 975–993 | Story characters use wardrobe body layers / 主角的身体层由衣柜提供 |
| `src/wardrobe.cpp` 3344–3379, 4622–4630 | `stripPed` for the selected NPC, `takeAll` for the current character / 选中 NPC 与当前人物的全脱入口 |

Nude Plus passes the same `Ped` to [stripWorker](../src/addon.cpp) for matching. [Eligibility checks](../src/nudeplus.cpp) run on that character. Single-item removal stays with Kerosene.

插件沿用原版传入的 `Ped`，在选中人物身上检查体型和部件。单件脱衣由原版处理。

## Catalog checks / 数据核对

All 2,540 keys, names and body codes matched the original catalog, including 304 animal entries. Only lowercase `m` and `f` qualify for the next check in game.

2,540 条模型记录的键、名称和体型编码逐项一致，含动物 304 条。标准体型取小写 `m` 和 `f`，共 2,180 条候选。

| Record / 项目 | Count / 数量 | Breakdown / 明细 |
| --- | ---: | --- |
| Model codes / 体型编码 | 2,540 | `m` 1,373 · `f` 807 · other / 其他 39 · unclassified / 未分类 321 |
| Skin / 原生肤色 | 126 | Six families used in male calibration / 男性配色校准分六组 |
| Base materials / 基础材质 | 325 | Upper / 上身 165 · lower / 下身 160 · excludes four outfit exceptions / 另有 4 条服装特例 |
| Styles / 原生款式 | 461 | Head, skin, lower and upper body / 按头部、皮肤、下身和上身组合去重 |
| Female head IDs / 女性头部物品 | 613 | Four fallback tiers from BBC’s `female_skin_table.rs` / 用于后备估色，分四档 |

## In-game restores / 实机穿回

An instrumented build used temporary, hidden characters. A pass required one submission and a complete outfit on the first observed change. Keep counts runs that started with Stay Undressed enabled. It ended off in all 42 runs.

测量版使用临时隐藏角色。通过条件为一次提交，脚本首次读到变化时原装完整。“保持”统计开始时开启保持的次数，结束时均已关闭。槽位按次累加。

| Model / 模型 | Game ID / 模型名 | Pass / 通过 | Keep / 保持 | Slots / 槽位 |
| --- | --- | ---: | ---: | ---: |
| Random-event man / 随机事件男性 | `ie_cstun_m_00` | 4/4 | 4 | 180 |
| Park ranger / 护林员 | `s_m_x_aa_parkranger_00` | 4/4 | 4 | 98 |
| Scuba boat man / 潜水船员模型 | `a_m_x_aa_scubaboat_mixed_mixed_mid_00` | 4/4 | 0 | 106 |
| Businesswoman / 商务女性 | `a_f_m_aa_corporate_formal_mixed_high_00` | 9/9 | 9 | 275 |
| Businessman / 商务男性 | `a_m_m_aa_corporate_formal_mixed_high_00` | 4/4 | 0 | 128 |
| Vicki / 维琪 | `cs_vicki` | 4/4 | 0 | 140 |
| Valentina / 瓦伦蒂娜 | `cs_valentina` | 4/4 | 0 | 132 |
| Jason copy / 杰森副本 | `player_story000_01` | 5/5 | 0 | 185 |
| Lucia copy / 露西亚副本 | `player_story000_00` | 4/4 | 0 | 120 |
| **Total / 合计** | **9** | **42/42** | **17** | **1,364** |

Median time to first match was 221 ms. Of 42 restores, 25 called the NPC worker directly and 17 used a menu callback. In 21 cases the samples straddled consecutive transition frames. No run covered every frame.

首次读到原装的耗时中位数约 221 毫秒。25 次直接调用 NPC 穿回流程，17 次经菜单回调。21 次采到切换点前后相邻帧，未做全程逐帧验证。

## Cold starts / 冷启动

| Setup / 环境 | Nude Plus pages / 插件页 | Active hooks / 已接入 | Result / 结果 |
| --- | ---: | ---: | --- |
| Original host / 卸载后 | 0 | 0/6 | All six sites matched stock code, 20 bytes each / 六处各 20 字节均与原版一致 |
| Nude Plus only / 仅装插件 | 1 | 6/6 | Fresh settings, 32 English rows / 全新配置，英文菜单 32 行 |
| With CarryFix and GoreVI / 三插件共存 | 1 | 6/6 | Three addons registered, 25 outfit slots restored in 204.5 ms / 三个扩展均注册，204.5 毫秒读回原装 25 项 |

These runs checked loading and registration. Initialization took 240.1 and 257.5 ms with the addon installed. Both exceeded the host’s 5 ms warning threshold. Long sessions, injury recovery and story transitions remain unverified.

冷启动检查了加载和注册。两次插件初始化耗时 240.1 和 257.5 毫秒，均超过宿主 5 毫秒提示线。长时间运行、受伤和剧情切换期间的保持效果尚未完整验证。
