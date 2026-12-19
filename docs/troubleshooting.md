# Troubleshooting / 常见问题

[English guide](../README.md) · [中文指南](../README.zh-CN.md) · [File checks / 文件校验](compatibility.md)

## If an outfit is still missing

1. Stay with the same character. Avoid swapping models, reloading plugins or restarting the game while the outfit record is needed.
2. Return to free roam and let any camera or outfit change finish. If a new accessory occupies an original equipment slot, take off just that accessory.
3. Choose **Put Clothes Back** once and wait for confirmation. For an NPC, use that NPC’s clothing menu. Turning off **Stay Undressed** alone leaves the outfit off.
4. **Restore incomplete. Outfit saved.** means the addon could not confirm the full outfit and kept the record. If another attempt in a stable scene fails, keep the character as is and note the message. **No saved clothes** means the addon page found no usable clothing record. A saved size profile cannot recreate an outfit.

## Other symptoms

| Symptom | What to check |
| --- | --- |
| No addon page | Confirm Kerosene opens. Check the active profile for exactly one `mods/KeroseneNudePlus.asi` beside `Kerosene.asi`. Open **Settings → Advanced → Addon Settings** and check the reported status. |
| Inactive or incompatible | Compare the [file hashes](compatibility.md). Use the supported original LARP build. Check for a second wardrobe or pose addon that changes the same functions. |
| Clothing stayed on | The character may lack a confirmed body underneath or wear equipment that shares a part with a protected accessory. Wait for the model to load. A check can leave the outfit intact or remove only loose equipment. |
| A part is missing or unclassified | Check Kerosene’s Body Layers choices. The addon respects disabled parts and avoids replacing an original it cannot identify. A color marked as estimated can differ from the surrounding skin. |
| Stay Undressed stopped | The Wardrobe and addon share a switch. Restoring clothes turns it off. A changed character, conflicting outfit or repeated failed checks can also stop it. Resolve the conflict before switching it back on. |
| No slider or a slider shows … | Only supported controls appear. **Pending** means a size change has yet to reach the skeleton. Some bones become available only after clothing is removed. Wait for the character to finish loading. |
| Saved adjustments disappeared | Confirm you chose **Save Profile** for that appearance and the addon data folder is writable. A changed model or body can select a different profile. See [settings](../settings/README.md). |
| Language changed only in part | The addon follows Kerosene. Some host text may update on reload. Put everyone’s clothes back before reloading. |

### Reporting a problem

Include the Nude Plus, Kerosene, ViceHook, game and layer versions, the model, outfit, menu path, whether **Stay Undressed** was on, and what happened. For a visual issue, mention the camera and lighting. In `mods/ViceHook.log`, look for `previewplus.nudeplus`, `Nude Plus` or `nudeplus:` near the event. A short [redacted excerpt](privacy.md) is enough. If needed, temporarily enable `verbose_log` using the [settings guide](../settings/README.md).

## 穿回遇到问题

1. 保留同一角色。还需要穿回记录时，先不要换模、重载插件或重启游戏。
2. 回到自由活动场景，等镜头切换或换装结束。如果提示新饰物占用原装备槽，只取下刚戴上的冲突饰物。
3. 点一次**穿回**，等结果提示。NPC 请使用对应人物的衣物菜单。单独关掉**保持全脱**不会自动穿衣。
4. **完整外观未还原，保留穿回记录**表示还没核实整套衣物，记录仍在。等场景稳定后再试一次。如果仍失败，请保持当前角色并记下提示。**没有保存的衣物**表示插件页没找到可用的衣物记录。大小档案无法重建原装。

## 其他常见情况

| 现象 | 建议 |
| --- | --- |
| 找不到扩展页 | 先确认能打开 Kerosene。检查当前配置的 `mods` 根目录，确保 `Kerosene.asi` 旁只有一份 `KeroseneNudePlus.asi`。到**设置 → 高级 → 扩展设置**查看状态。 |
| 无法启用或不兼容 | [核对文件哈希](compatibility.md)，使用支持的原版 LARP 发行包，检查是否有其他扩展同时修改相同的衣柜或骨骼姿势功能。 |
| 衣物仍在 | 先等模型加载完成。底下的身体层无法确认、装备与保留饰物共用部件时，可能保留原装或只移除可分离的装备。 |
| 部件缺失或无法分类 | 检查原版的身体层设置。插件会尊重禁用项，也会避开无法辨认的原件。标为估算的配色可能与周围皮肤有差异。 |
| 保持自动关闭 | 衣柜和扩展页共用一个开关。穿回、换人、外观冲突或连续核验失败都可能关闭保持。先排除冲突，再重新开启。 |
| 滑条缺失或带省略号 | 页面只显示支持的调整项。**待生效**表示骨骼还没有应用该数值。部分骨骼在脱下衣物后才可用，请等角色加载完成。 |
| 找不到保存的调整 | 确认已为这个外观点过**记住这套**，且插件数据目录可写。换模型或身体后可能使用另一份档案。详见[设置说明](../settings/README.md)。 |
| 只有部分文字切换了语言 | 扩展页跟随 Kerosene，原版部分文字可能需要重载才会更新。重载前请先为所有角色穿回。 |

### 如何反馈

请附 Nude Plus、Kerosene、ViceHook、游戏和运行层版本，注明模型、服装、菜单路径、是否开启保持及实际结果。外观问题还可说明镜头和光照。在 `mods/ViceHook.log` 中查找出问题时附近的 `previewplus.nudeplus`、`Nude Plus` 或 `nudeplus:`，只摘录[已去除私人信息](privacy.md)的相关几行。如需更多诊断，可按[设置说明](../settings/README.md)临时开启 `verbose_log`。
