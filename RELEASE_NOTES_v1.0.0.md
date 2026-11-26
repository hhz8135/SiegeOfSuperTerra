# 泰拉围城：全敌降临 / Siege of Super Terra v1.0.0

首个独立 HellForge 发行版，沿用 v0.7.1 玩法。默认包含三族混战、18 种敌人和 12 个编队条目。原生运输船、跃迁舰和虫洞按增援阵营切换，支持纯单族投送、可选波次交替和禁止内斗。独立 Mod ID 为 `hhz8135.siege-of-super-terra`，包含 10 项简体中文菜单选项。

First standalone HellForge release of the v0.7.1 gameplay. Adds three-faction battles with 18 enemy types and 12 squad entries, native Dropships, Warp Ships, and Bug Breaches, single-faction carriers, and optional wave alternation and faction unification. The release uses mod ID `hhz8135.siege-of-super-terra` and provides ten Simplified Chinese menu options.

> [!WARNING]
> **性能警告**：三族共享战斗特效与载具资源包默认常驻，高权重会明显影响帧率和内存、显存占用。中低配设备建议调低巡逻和增援权重，或关闭「生成重甲单位」。
>
> **Performance warning** — Shared combat effects and carrier assets for all three factions stay loaded by default. Higher weights can lower FPS and increase RAM and VRAM use. On lower- and mid-spec PCs, lower the patrol and reinforcement weights or disable heavy units.

## 安装 / Installation

需要 Windows x64、Helldivers 2 构建 `25480438`、HellForge `0.5.0-beta` 和 SDK `20`。在 HellForge 的 Mods 页面导入并启用下方 ZIP，再重启游戏。使用菜单时可安装 Bingus Shared Loader 和 CowboyBingus Mod Options Menu。联机加入者应与房主使用同一发布包和启动名册设置。

Requires Windows x64, Helldivers 2 build `25480438`, and HellForge `0.5.0-beta` with SDK `20`. Import and enable the ZIP in HellForge's Mods page, then restart the game. For the menu, optionally install Bingus Shared Loader and CowboyBingus Mod Options Menu. Co-op joiners should match the host's release ZIP and startup roster settings.

## 成品与校验 / Release asset and verification

| 文件或哈希 / File or checksum | 值 / Value |
| --- | --- |
| Release asset | `Siege-of-Super-Terra-1.0.0-HellForge.zip` |
| ZIP SHA-256 | `eee51c41487ad9b9f7c32bbb71f1b71540466bf580461cf7564618e6ba0fa134` |
| `siege_of_super_terra.dll` SHA-256 | `c1f66528c6a51cfd9bec53b7f41aca1e0ad5fac28d68a905b6196e3b94650348` |
| HellForge `mod-hash` | `57d8f49f33bcbd76b15059cf6811e80e9164a382263bc34d7e38061e8556b76b` |

离线通过 Zig C11 零警告编译、打包前及最终 ZIP 解包后的全量 C／LuaJIT 回归、7-Zip CRC、x64 PE32+ 导出检查及隔离 `mods-stage`。v1.0.0 实际进图、载具投送与联机表现待实机验证。

Offline checks passed for the warning-free Zig C11 build, the full C and LuaJIT regression suite before packaging and after extraction, 7-Zip CRC, x64 PE32+ exports, and isolated `mods-stage`. In-game mission entry, carrier dispatch, and co-op behavior for v1.0.0 await testing.
