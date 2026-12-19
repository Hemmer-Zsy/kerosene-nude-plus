# Local data and privacy / 本地数据与隐私

[English guide](../README.md) · [中文指南](../README.zh-CN.md) · [Settings / 设置](../settings/README.md)

## What stays on this computer

Nude Plus 1.0 works offline. It has no telemetry, account login, automatic update check or upload feature. This describes the addon itself. Kerosene, ViceHook, the game and any other installed tools have their own behavior.

The addon reads the current character’s model, body, worn parts and available skeleton data to choose parts and check the result. Profiles use game identifiers derived from the appearance. Two NPCs with the same identifying parts can share a profile.

When present, the following files live in `mods/Kerosene/addons/previewplus.nudeplus/`.

| File | Purpose |
| --- | --- |
| `nudeplus.ini` | Optional matching, notification and diagnostic preferences. Defaults work without it. |
| `nudeplus_profiles.ini` | Saved appearance keys and tone or hair preferences. |
| `size_plus.ini` | Saved slider values associated with a story character or appearance key. |
| `reload.bin` | Temporary handoff of eligible outfit records during plugin reload. May include model, item, variant, process and in-memory object identifiers. |

The addon uses Windows data protection for the handoff and checks that the game process and character still match. It tries to consume the file once on resume. A stale file can remain after a failed reload or shutdown. Treat the file as private. Keep the INI files if you want to retain preferences. Never use `reload.bin` as an outfit backup.

The addon reads the host binary to verify compatibility. It can consult Kerosene’s `settings.ini`, `body_layers.ini` and `outfits.ini` for language, body layer choices and a pending story outfit. Normal Kerosene actions may update Kerosene’s own data. Nude Plus does not directly edit game save files.

Status messages go through Kerosene’s logger to `ViceHook.log`. Extra diagnostics can include model and item identifiers. A complete host log can contain paths, plugin names and unrelated activity. Share only relevant lines after removing personal details. No save file, profile folder or reload file is needed for a routine report.

To clear the addon’s local files, restore outfits, close the game and remove only the folder above. Host logs and Kerosene’s own files are separate.

## 插件在本机保存什么

全裸优化 1.0 离线运行，没有遥测、账号登录、自动检查更新或上传功能。这里说明的是插件本身。Kerosene、ViceHook、游戏和其他工具各有自己的行为。

插件会读取角色模型、身体、当前穿着和可用骨骼数据，用于选配部件和核对结果。个人档案使用由角色外观生成的游戏标识，识别用的部件完全相同的 NPC 可能共用一份档案。

以下文件按需出现在 `mods/Kerosene/addons/previewplus.nudeplus/`。

| 文件 | 用途 |
| --- | --- |
| `nudeplus.ini` | 可选的匹配、通知和诊断偏好。没有这个文件时使用默认值。 |
| `nudeplus_profiles.ini` | 已保存的外观标识、配色或毛发偏好。 |
| `size_plus.ini` | 按剧情人物或外观标识保存的滑条数值。 |
| `reload.bin` | 重载插件时临时交接符合条件的穿回记录，可能含模型、物品、变体、进程和内存对象标识。 |

交接文件使用 Windows 数据保护功能。恢复时会核对游戏进程和角色是否仍然一致，并尝试一次性读取和清理。重载失败或退出后可能留下旧文件。请勿公开这个文件，也不要用它备份衣物。若要保留偏好，保留 INI 文件即可。

插件会读取宿主程序来核对兼容性，也可能读取 Kerosene 的 `settings.ini`、`body_layers.ini` 和 `outfits.ini`，用于识别语言、身体层设置和剧情人物是否还有待穿回的衣物。正常使用原版功能时，Kerosene 可能更新自己的数据。全裸优化不会直接编辑游戏存档。

插件通过 Kerosene 将状态写入 `ViceHook.log`。详细诊断可能包含模型和部件编号。完整日志还可能含有路径、其他插件名称和无关操作。反馈时请只摘录相关几行，并去掉私人信息。常规反馈无需提供存档、个人档案目录或重载文件。

想清除插件的本地文件，请先穿回衣物，退出游戏，再单独删除上面的插件目录。宿主日志和 Kerosene 自己的文件另行保存。
