# Settings / 设置

[English guide](../README.md) · [中文指南](../README.zh-CN.md) · [Local data / 本地数据](../docs/privacy.md)

Nude Plus works without any configuration files. For normal use, adjust the sliders in **Addons → Nude Plus** and choose **Save Profile**. For manual edits, restore outfits, close the game and back up your INI files first. Use UTF-8, one `key=value` per line, with comments on separate lines starting with `#`. Start the game again to load the changes.

全裸优化无需配置即可使用。日常调整在**扩展 → 全裸优化**中操作滑条，再点**记住这套**即可。手动编辑前，请先穿回、退出游戏并备份已有 INI。使用 UTF-8，每行写一个 `键=值`，注释另起一行，以 `#` 开头。再次启动游戏后读取新设置。

**Data folder / 数据目录**

```text
mods/Kerosene/addons/previewplus.nudeplus/
```

## Global preferences / 全局偏好

Copy [nudeplus.ini](nudeplus.ini) into that folder only if you want to change the defaults. If a file already exists, edit it in place. To return to defaults, move that file aside with the game closed.

需要修改默认值时才将 [nudeplus.ini](nudeplus.ini) 复制到上述目录。已有同名文件时请直接编辑。想恢复默认值，退出游戏后移走这个文件即可。

| Key / 键 | Default / 默认 | Meaning / 含义 |
| --- | --- | --- |
| `auto_skin` | `1` | Match missing parts automatically. Set to `0` to use the selected palette on generic models. / 自动匹配缺失件。设为 `0` 时，普通模型使用所选配色。 |
| `manual_tier` | `0` | Palette used in manual mode or when automatic matching has no result. / 手动模式使用的配色，也是自动匹配无结果时的备用配色。 |
| `verbose_log` | `0` | Set to `1` for extra diagnostics in `ViceHook.log`. Restore `0` after testing. / 设为 `1` 可在日志中查看额外诊断，测试后改回 `0`。 |
| `result_toast` | `1` | Set to `0` to hide routine operation results. Other notices and host messages can still appear. / 设为 `0` 可隐藏常规操作结果，其他通知和宿主消息仍可能显示。 |

Palette IDs are `0` light, `1` deep brown, `2` olive and `3` fair. These are game part groups. They do not recolor the character’s base skin. Dedicated character sets and explicit per-character choices take priority over global matching.

配色编号为 `0` 浅色、`1` 深棕、`2` 橄榄色、`3` 白皙。编号对应游戏部件组，不会改变人物基础肤色。专属人物套件和个人明确指定的配色优先于全局匹配。

**Enable or disable the addon in Kerosene’s Addon Settings.** Version 1.0 overrides the legacy `enabled` value on activation. **Stay Undressed** belongs to Kerosene and is shared by both menus.

**启用或停用请使用 Kerosene 的「扩展设置」。** 1.0 在启用时会覆盖旧的 `enabled` 值。**保持全脱**使用 Kerosene 的同一个开关。

## Character profiles / 个人档案

Use **Save Profile** first. Keep the key generated for your character. [nudeplus_profiles.example.ini](nudeplus_profiles.example.ini) shows the format of `nudeplus_profiles.ini` with a fictional identifier. A profile key is 16 lowercase hexadecimal digits derived from the model and appearance. It can be shared by visually identical NPCs.

请先点**记住这套**，保留游戏为当前人物生成的键名。[nudeplus_profiles.example.ini](nudeplus_profiles.example.ini) 用虚构编号展示 `nudeplus_profiles.ini` 的格式。档案键是根据模型和外观生成的 16 位小写十六进制编号。识别部件相同的 NPC 可能共用档案。

- `tier=-1` follows global matching. Values `0`–`3` select a palette for a generic model. / `tier=-1` 跟随全局匹配。`0`–`3` 为普通模型指定配色。
- `hair=0` selects a style automatically. Values `1`–`3` request one of three styles for a missing part. A shared or occupied slot can prevent that choice. / `hair=0` 自动选款。`1`–`3` 为缺失的毛发部件指定款式。共用槽位或已有部件可能限制选择。

## Size profiles / 尺寸档案

[size_plus.example.ini](size_plus.example.ini) illustrates `size_plus.ini`. The original story characters use `jason.` or `lucia.` where applicable. Other profiles use `person.` followed by the appearance key and a dot. Edit only values on an existing profile. Saving from the menu can rewrite the files and discard comments.

[size_plus.example.ini](size_plus.example.ini) 展示 `size_plus.ini` 的格式。适用的原版剧情人物使用 `jason.` 或 `lucia.` 前缀，其他档案使用 `person.` 加外观编号和一个点。建议只改已有档案中的数值。菜单保存时会重写文件，手写注释可能丢失。

| Key / 键 | Control / 调整项 | Range / 范围 | Step / 步长 |
| --- | --- | --- | --- |
| `length` | Length / 长度 | 70–150 | 1 |
| `girth` | Girth / 粗细 | 70–140 | 1 |
| `head` | Glans size / 龟头大小 | 80–140 | 1 |
| `scrotum` | Testicle size / 睾丸大小 | 80–140 | 1 |
| `breast` | Bust / 胸围 | 80–120 | 5 |
| `butt` | Hips / 臀围 | 80–120 | 5 |
| `height` | Breast height / 胸部高度 | 80–120 | 5 |
| `spacing` | Breast spacing / 胸部间距 | 80–120 | 5 |
| `round` | Breast fullness / 胸部圆润度 | 80–120 | 5 |

Enter percentages as numbers without the percent sign. Values are rounded to the step and kept in range. **100** restores the original proportions for that part. The menu shows only controls supported by the character. To return to automatic choices for one character, back up the files and remove that character’s entries from both profile INIs with the game closed.

请直接填百分数，不写百分号。数值按步长取整并限制在范围内。**100** 代表该部位原来的比例。菜单只显示当前人物支持的项目。想让某个人物重新使用自动设置，请在退出游戏并备份后，删除两个档案 INI 中对应这个人物的条目。
