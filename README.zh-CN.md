# 全裸优化 · 为所有 NPC 补齐身体细节

[English](README.md) · [兼容性](docs/compatibility.md) · [设置](settings/README.md) · [常见问题](docs/troubleshooting.md)

杰森和露西亚已有裸体模型。[Kerosene 0.14 原版](https://github.com/ACDevkit/Kerosene/releases/tag/v0.14.0-alpha)也能给任意 NPC 脱衣。有些 NPC 在衣物遮挡处没有完整的身体部件，脱衣后才会看出缺失。

全裸优化沿用原版的 **脱下全部** 和 **保持未着装**。插件直接给选中的 NPC 补齐缺件，无需换模或修改 Kerosene。

## 部件匹配

[插件](src/addon.cpp)按原版传入的 `Ped` 读取人物的体型、肤色、上下身材质、已穿物品和变体。乳头、乳晕、下体和阴毛等细节保留原件，缺少的从游戏已有部件中选配。无法确认体型时跳过。

头面配件、首饰、手表和美甲保留，原有晒痕不变。身体层齐全时，衣服、枪套、执勤腰带、防弹衣和背包等一并脱下。

## 安装

GTA VI 离线故事模式，Xbox Series 1.0.2.1。测试环境为 Windows x64、原版 Kerosene 0.14.0-alpha（LARP）、ViceHook 0.20.0 和 VODKA 0.8.1。 插件会核对 [Kerosene 文件](docs/compatibility.md)。

1. 备份存档，退出游戏。
2. 在 **Releases → v1.0 → Assets** 下载 `Nude-Plus-1.0.zip`。把包里的 `mods/KeroseneNudePlus.asi` 解压到当前配置的 `mods` 目录，和 `Kerosene.asi` 放在一起。
3. 进入自由活动，在 **NPC 检查器** 选中人物，打开 **服装 → 脱下全部**。

## 衣柜操作

| 人物 | Kerosene 入口 |
| --- | --- |
| 场景中选中的 NPC | **NPC 检查器 → 服装** |
| 最后生成的 NPC | **角色 → 生成 → 服装** |
| 当前控制的人物 | **衣柜** |

每个 NPC 可单独开启 **保持未着装**。点 **穿回衣物** 会关闭保持，在一次换装中恢复原装及变体，同时移除插件补件。只有原版保存了记录时，由原版穿回。

### 当前人物

**扩展 → 全裸优化** 显示当前人物的细节来源。页首的全脱、保持全脱、穿回与当前人物的衣柜同步。菜单支持九种语言，随原版设置切换。

[![全裸优化中英文菜单](screenshots/menu.png)](screenshots/menu.png)

[离线菜单预览](screenshots/README.md)使用杰森的示例数据。可调项目取决于骨骼，**100%** 为原始大小。详见[尺寸与个人设置](settings/README.md)。

## 验证范围

**数据核对**　原版目录共 2,540 条记录，含动物。模型键、名称、体型编码逐条比对一致。2,180 条带标准男女体型标记，是否适用还要在游戏中判断。

| 匹配数据 | 记录数 |
| --- | ---: |
| 用于男性配色校准的原生肤色项 | 126 |
| 上下身材质映射 | 325 |
| 头部、肤色与上下身的原生款式组合 | 461 |
| 用于估算肤色的女性头部物品 | 613 |

**实机抽测**　用 9 种模型生成临时隐藏角色，共穿回 42 次。每次只提交一次，脚本首次读到变化时均为完整原装。[逐模型记录](docs/validation.md)列出了次数和采样范围。

## 更新与卸载

换模、重载或退出前，请逐个点 **穿回衣物**，等原装恢复后再离开。重启后可能丢失临时穿回记录。关掉游戏后，替换 ASI 即可更新，移走即可卸载。个人设置保存在 `mods/Kerosene/addons/previewplus.nudeplus/`。

可在 **设置 → 高级 → 扩展设置** 停用插件。插件不检查更新。详见[本地数据](docs/privacy.md)和[穿回故障处理](docs/troubleshooting.md)。

## 编译

使用 PowerShell 7、LLVM、MSVC x64 库和 Windows 10 SDK，按实际路径运行以下命令。

```powershell
.\build.ps1 -Sdk 'D:\toolchain\winsysroot' -Bin 'D:\toolchain\llvm\bin'
```

[构建脚本](build.ps1) · [离线测试](tests/README.md)

## 许可与署名

维护者　[@Hemmer-Zsy](https://github.com/Hemmer-Zsy)  
Copyright (c) 2026 Hemmer-Zsy and Nude Plus contributors  
License: GPL-3.0-or-later

[GPL 全文](LICENSE) · [贡献者](CREDITS.txt) · [第三方声明](LICENSES.txt)

本项目与 Rockstar Games、Take-Two Interactive 无关联。发行包不含游戏文件。
