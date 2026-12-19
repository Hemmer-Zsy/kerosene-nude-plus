# Compatibility / 兼容性

[English guide](../README.md) · [中文指南](../README.zh-CN.md) · [Validation / 验收](validation.md)

## Tested setup / 实测环境

| Component / 组件 | Nude Plus 1.0 |
| --- | --- |
| Platform / 平台 | Windows x64 |
| Game / 游戏 | GTA VI · Xbox Series 1.0.2.1 · build `1794606036` |
| Mode / 模式 | Offline story mode / 离线故事模式 |
| Layer / 运行层 | VODKA 0.8.1 |
| Host / 宿主 | Kerosene 0.14.0-alpha · original LARP release / 原版 LARP 发行包 |
| Loader / 加载器 | ViceHook 0.20.0 |
| Addon / 扩展 | `previewplus.nudeplus` · version 1.0 · ABI 1.3 |

### Check your files / 核对文件

From the active profile’s `mods` directory, run these read-only commands in PowerShell. Compare the **file** hashes below, before compressing or after extracting.

在当前配置的 `mods` 目录下运行以下 PowerShell 只读命令。请核对解压后的单个文件，压缩包的校验值会不同。

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath .\Kerosene.asi
Get-FileHash -Algorithm SHA256 -LiteralPath .\ViceHook.dll
Get-FileHash -Algorithm SHA256 -LiteralPath .\KeroseneNudePlus.asi
```

| File / 文件 | SHA-256 |
| --- | --- |
| `Kerosene.asi` | `3CC14D1FA223CEA1742C6F8A2BBF14263FBAECF8A3D9FA5803C17AD80762D70D` |
| `ViceHook.dll` | `91795748AA4226A98A91B2A739508758C1B44F32978A7C6DC6FB537A4049A147` |
| `KeroseneNudePlus.asi` | `6B6FC5AB5F3DC0CE7F52EA38D12903BE7C6120FE0E9D2638934A3590AEC7356D` |

## What is checked

The addon checks Kerosene’s API, version, executable layout, file size, SHA-256 and the expected code at its integration points before activating. The ViceHook and Nude Plus hashes above identify the tested files for manual comparison. A matching version label alone is insufficient. Other layers, modified hosts and later versions have no verified compatibility.

Use one copy beside the original `Kerosene.asi`. Avoid builds with Nude Plus already integrated. A second addon that changes the same wardrobe or pose code can prevent activation. Simultaneous outfit edits can also make the saved look unsafe to apply.

### What to expect in game

- Use a living human character in free roam. A character switch, mission, camera transition or **Wear Their Look** can suspend an operation. Resume with the same character and a stable scene.
- A model missing its underlying body may keep covering clothing. Detachable gear can still come off. Unknown or shared parts can stop the change.
- Colors come from the available game variants. A fallback or estimate may be visible in some lighting. The addon adds no tan lines. Controls vary with the skeleton.
- The single-request restore applies to complete outfits recorded by Nude Plus. Kerosene handles its own records. Neither a model swap nor a game restart guarantees recovery. See [troubleshooting](troubleshooting.md) before removing the addon.

## 启用时检查什么

插件会核对 Kerosene 的接口、版本、程序布局、文件大小、SHA-256 和接入位置的代码。表中 ViceHook 与 Nude Plus 的哈希供手动比对。版本号相同仍可能是不同文件。其他运行层、改版宿主和后续版本均未验证。

原版 `Kerosene.asi` 旁只放一份插件。请避免与已经集成全裸优化的版本混用。其他扩展如果同时修改衣柜或骨骼姿势相关代码，可能影响启用。同时修改同一角色的外观也会让插件无法安全应用原装。

### 实机边界

- 在自由活动场景中使用存活的人类角色。切换角色、任务、镜头过渡或使用原版借用外观功能时，操作可能暂停。回到同一角色后，等场景稳定再操作。
- 模型缺少身体层时，遮挡衣物可能保留，能安全分离的装备仍可脱下。遇到未知部件或共用物品时，插件可能停止本次操作。
- 配色受游戏现有变体限制。估算或备用配色在部分光照下可能有色差。插件不添加晒痕。可用调整项取决于角色骨骼。
- 一次提交穿回适用于插件持有完整原装记录的情况。仅原版有记录时由原版处理。换模或重启游戏后不保证可以找回原装。卸载前如遇问题，请先看[恢复步骤](troubleshooting.md)。
