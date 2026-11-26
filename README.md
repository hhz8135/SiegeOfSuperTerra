# 泰拉围城：全敌降临 / Siege of Super Terra

> [!WARNING]
> **性能警告**：本模组默认同时常驻加载终结族、机器人、光能族的共享战斗特效与载具资源包。高权重会显著增加同屏单位与特效数量，**对帧率（FPS）与内存、显存占用产生明显影响**。中低配设备建议调低巡逻和增援权重，或关闭「生成重甲单位」。
>
> **Performance warning** — By default, the mod keeps shared combat effects and carrier assets for the Terminids, Automatons, and Illuminate loaded. Higher spawn weights can greatly increase the number of units and effects on screen, **reducing FPS and increasing RAM and VRAM usage**. On lower- and mid-spec PCs, lower the patrol and reinforcement weights or turn off heavy units.

《泰拉围城：全敌降临》让另外两个敌方阵营的巡逻队、据点守军和增援编队加入当前战场的原生敌军名册。v1.0.0 是基于 v0.7.1 玩法的独立 HellForge 发行版。

Siege of Super Terra adds patrols, outpost garrisons, and reinforcement squads from the other two enemy factions to the battlefield's native roster. v1.0.0 is the standalone HellForge release of the v0.7.1 gameplay.

## 玩法 / Features

- **三族混战 / Three-faction battles** — 默认注册 18 种单位和 12 个编队条目（6 支巡逻队、3 个据点守军池、3 支增援小队）。The default roster adds 18 enemy types and 12 squad entries (6 patrols, 3 outpost garrison pools, and 3 reinforcement squads).
- **原生载具投送 / Native reinforcement carriers** — 机器人用运输船，光能族用跃迁舰，终结族用虫洞。默认整波同族。开启「增援波次交替刷出」后，同一场增援可分批出现多个阵营，每艘载具仍只装载同族编队。客串载具资源未就绪时沿用战场原生载具。Automatons use Dropships, Illuminate use Warp Ships, and Terminids use Bug Breaches. By default, each call uses a single faction. Enable wave alternation to send multiple factions in sequence, with a single faction per carrier. Dispatch falls back to the native carrier when guest assets are unavailable.
- **统一敌方阵营 / Disable infighting** — 单人或房主可让新生成的三族敌人在 `PerceptionManager` 中将彼此视为友军，同时保留原阵营归属。In solo play or as host, enable this setting to make newly spawned enemies treat the other two factions as allies in `PerceptionManager` while retaining their original faction identities.

## 模组选项 / Mod Options Menu

打开 `Esc → Options → Mods → 泰拉围城：全敌降临`。菜单包含两个 0–30 整数滑杆和八个开关，选项 ID 使用 `siege_of_super_terra.` 前缀。

Open `Esc → Options → Mods → 泰拉围城：全敌降临`. The menu is in Simplified Chinese and contains two integer sliders (0–30) and eight toggles. Option IDs use the `siege_of_super_terra.` prefix.

| 选项 / Option | INI key | 默认 / Default | 用途 / Effect |
| --- | --- | --- | --- |
| 巡逻队权重 / Patrol weight | `patrol_weight` | 8 | 客军巡逻抽取权重，重型护卫取一半。0 关闭客军巡逻。 / Guest patrol weight. Heavy escorts use half. Set to 0 to disable guest patrols. |
| 增援权重 / Reinforcement weight | `encounter_weight` | 3 | 客军增援抽取权重。0 关闭客军增援。 / Guest reinforcement weight. Set to 0 to disable guest reinforcements. |
| 据点客串守军 / Guest outpost garrisons | `outpost_enabled` | 开 / On | 向敌方据点加入客军守军。 / Add guest garrisons to enemy outposts. |
| 生成终结族（虫族） / Spawn Terminids | `enable_bugs` | 开 / On | 在其他阵营的战场加入终结族客军。 / Add Terminid guests to other factions' battlefields. |
| 生成机器人（生化人） / Spawn Automatons | `enable_bots` | 开 / On | 在其他阵营的战场加入机器人客军。 / Add Automaton guests to other factions' battlefields. |
| 生成光能族 / Spawn Illuminate | `enable_squids` | 开 / On | 在其他阵营的战场加入光能族客军。 / Add Illuminate guests to other factions' battlefields. |
| 生成重甲单位 / Spawn heavy units | `enable_heavy` | 开 / On | 启用冲锋虫、浩克破坏者、收割者、血肉怪和重型护卫巡逻。 / Enable Chargers, Hulk Bruisers, Harvesters, Fleshmobs, and heavy escort patrols. |
| 跨阵营增援载具切换 / Switch reinforcement carriers | `carrier_switch` | 开 / On | 按增援编队所属阵营选择载具。 / Select carriers by the reinforcing faction. |
| 增援波次交替刷出 / Alternate reinforcement waves | `mixed_reinforce_waves` | 关 / Off | 依次派出不同阵营，单艘载具保持纯单族。需要开启载具切换。 / Dispatch factions in sequence, one faction per carrier. Requires carrier switching. |
| 统一敌方阵营（禁止内斗） / Disable faction infighting | `unify_faction` | 关 / Off | 让单人或房主任务中新生成的三族敌人互为友军。 / Make newly spawned enemies allied in solo or host missions. |

名册、权重和生成开关在重启游戏后生效。菜单保存载具切换或波次模式后，从下一次增援起生效。统一阵营开关针对新生成的单位。无菜单时可编辑 `%LOCALAPPDATA%\CowboyBingus\Helldivers2\SiegeOfSuperTerra.ini`，布尔值用 `1` 和 `0`。INI 也支持 `enabled=0` 停用玩法以及 `observe_reinforce=0` 关闭生成观测日志，两项均默认为 `1`。

Restart the game to apply roster, weight, and spawn settings. Carrier and wave changes saved through the menu take effect with the next reinforcement call. Faction unification applies to newly spawned units. To configure without the menu, edit `%LOCALAPPDATA%\CowboyBingus\Helldivers2\SiegeOfSuperTerra.ini` using `1` and `0` for toggles. The INI also accepts `enabled=0` to disable gameplay and `observe_reinforce=0` to turn off spawn observation logs. Both default to `1`.

## 运行要求与安装 / Requirements and installation

- Windows x64，Helldivers 2 构建 `25480438`，HellForge `0.5.0-beta`、原生 SDK `20`。 / Windows x64, Helldivers 2 build `25480438`, and HellForge `0.5.0-beta` with native SDK `20`.
- 可选安装 Bingus Shared Loader 和 CowboyBingus Mod Options Menu。包内 Lua 插件负责菜单注册。 / Bingus Shared Loader and CowboyBingus Mod Options Menu are optional. The bundled Lua addon registers the menu.
- 在 HellForge 的 Mods 页面导入 `Siege-of-Super-Terra-1.0.0-HellForge.zip` 并启用，再完整重启游戏。从 v0.7.1 迁移时，先停用测试版，再按需将旧 INI 的设置复制到新的 `SiegeOfSuperTerra.ini`。 / Import and enable the ZIP in HellForge's Mods page, then fully restart the game. When migrating from v0.7.1, disable the test mod and copy any settings you want to keep to the new `SiegeOfSuperTerra.ini`.
- 联机编队由房主名册决定。加入者应与房主使用同一发布 ZIP、同一版本和一致的启动名册设置（阵营、重甲、据点和权重）。组队前重启以应用设置。v1.0.0 的实际进图、载具投送和联机表现待实机验证。 / The host roster determines co-op squads. Joiners should match the host's release ZIP, version, and startup roster settings (factions, heavy units, garrisons, and weights). Restart before grouping up to apply the settings. In-game mission entry, carrier dispatch, and co-op behavior for v1.0.0 await testing.

## 源码构建 / Building from source

在 PowerShell 运行 `.\build.ps1`，使用本地 HellForge SDK、CLI、游戏 LuaJIT、Zig 和 7-Zip。可指定 `-HellForgePath`、`-ZigPath` 和 `-SevenZipPath`。成品输出到 `build\`，`-VerifyOnly` 可直接复验现有 ZIP。

Run `.\build.ps1` in PowerShell with a local HellForge SDK, CLI, game LuaJIT, Zig, and 7-Zip. Override paths with `-HellForgePath`, `-ZigPath`, and `-SevenZipPath`. The archive is written to `build\`. Use `-VerifyOnly` to recheck the existing ZIP.

## 致谢与许可 / Credits and license

- 作者 / Author — **hhz8135**
- HellForge 提供原生 SDK、加载器与打包工具。 / HellForge provides the native SDK, loader, and packaging tools.
- CowboyBingus 提供 Bingus Shared Loader 与 Mod Options Menu。 / CowboyBingus provides Bingus Shared Loader and Mod Options Menu.
- MIT，Copyright (c) 2026 hhz8135。[LICENSE](LICENSE)
