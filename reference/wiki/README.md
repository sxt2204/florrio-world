# Florr.io 维基参考库

从两个 Fandom 社区维基抓取、清洗并分类整理的游戏本体资料，供服务端重建、数值核对与规则还原时参考。

| 来源 | 语言 | 条目数 |
| --- | --- | ---: |
| <https://florrio.fandom.com/zh/wiki/> | 中文 | 650 |
| <https://official-florrio.fandom.com/wiki/Florr.io_Community_Wiki> | English | 385 |
| **合计** | | **1035** |

- 抓取日期：2026-12-01（Asia/Shanghai）
- 方式：MediaWiki `api.php` → `action=parse` 渲染 HTML → 转 Markdown；`list=allpages` 枚举条目
- 页面文本版权归 Fandom 社区，CC BY-SA；本目录仅为离线检索副本。

## 使用优先级

按项目约定，遇到不确定的玩法或机理时请依次查找：

1. `reference/2026-11-30/` 中 **client.wasm** 的提取物（最权威，等同线上实际行为）
2. 本目录 **`en/`** 英文官方维基
3. 本目录 **`zh/`** 中文维基

> ⚠️ 不要引用任何标有「过时」或「非 florr.io 本体」的内容。本目录已剔除全部二次创作与衍生作品；`history/` 与 front matter 带 `outdated: true` 的页面仅供考古参考，**不得**作为当前规则依据。

## 分类统计

| 分类 | 目录 | 中文 | English | 内容 |
| --- | --- | ---: | ---: | --- |
| 花瓣<br>Petal | `petals/` | 114 | 131 | 花瓣的属性、各稀有度数值、获取方式、策略与历史。 |
| 生物<br>Mob | `mobs/` | 103 | 83 | 怪物/NPC 的血量伤害表、掉落、生成区域与行为。 |
| 地区与地图<br>Area / Map | `areas/` | 32 | 59 | 地图区域、场景、楼层连接、地图编码（mapcode）。 |
| 游戏机制<br>Game mechanic | `mechanics/` | 58 | 22 | 合成、品质、伤害、经验、掉落、状态效果等系统规则。 |
| 天赋<br>Talent | `talents/` | 14 | 21 | 天赋树各节点效果与花费。 |
| 物品与货币<br>Item / Currency | `items/` | 1 | 2 | 商店、货币与可直接使用的物品。 |
| 攻略与构筑<br>Strategy / Build | `strategy/` | 95 | 16 | 玩家攻略、构筑（build）、刷取与速通技巧。 |
| 实体与世界信息<br>Entity / World | `world/` | 11 | 19 | 可交互实体、地图元素与脚本/代码表。 |
| 社区<br>Community | `community/` | 116 | 5 | 公会、玩家、交易、世界纪录与社区事务。 |
| 历史与过时内容<br>History / Outdated | `history/` | 85 | 6 | 旧版本、已移除内容与更新日志。**不可作为当前规则依据。** |
| 维基与元信息<br>Wiki meta | `meta/` | 21 | 21 | 维基自身、UI、术语与开发相关页面。 |

## 核心入口页面

重建服务端时优先读这些页面：

| 主题 | 中文维基 | English wiki |
| --- | --- | --- |
| 合成 / Crafting | [`zh/mechanics/合成.md`](zh/mechanics/合成.md) | [`en/mechanics/Crafting.md`](en/mechanics/Crafting.md) |
| 品质与稀有度 / Rarity | [`zh/mechanics/品质.md`](zh/mechanics/品质.md) | [`en/mechanics/Rarity.md`](en/mechanics/Rarity.md) |
| 天赋 / Talents | [`zh/talents/天赋.md`](zh/talents/天赋.md) | [`en/talents/Talents.md`](en/talents/Talents.md) |
| 伤害 / Damage | [`zh/mechanics/伤害.md`](zh/mechanics/伤害.md) | [`en/mechanics/Triangle.md`](en/mechanics/Triangle.md) |
| 吸收与升级 / Absorbing & Level | [`zh/mechanics/吸收.md`](zh/mechanics/吸收.md) | [`en/mechanics/Level.md`](en/mechanics/Level.md) |
| 经验 / Experience | [`zh/mechanics/等级.md`](zh/mechanics/等级.md) | [`en/mechanics/Experience.md`](en/mechanics/Experience.md) |
| 掉落 / Drops | [`zh/mechanics/掉落机制.md`](zh/mechanics/掉落机制.md) | [`en/mechanics/Drop_Constant.md`](en/mechanics/Drop_Constant.md) |
| 状态效果 / Status effects | [`zh/mechanics/状态效果.md`](zh/mechanics/状态效果.md) | [`en/mechanics/Status_Effects.md`](en/mechanics/Status_Effects.md) |
| 世界地图 / World Map | [`zh/areas/世界地图.md`](zh/areas/世界地图.md) | [`en/areas/World_Map.md`](en/areas/World_Map.md) |
| 花瓣总览 / Petals | [`zh/petals/花瓣.md`](zh/petals/花瓣.md) | [`en/petals/Petals.md`](en/petals/Petals.md) |
| 生物总览 / Mobs | [`zh/mobs/生物.md`](zh/mobs/生物.md) | [`en/mobs/Mobs.md`](en/mobs/Mobs.md) |
| 实体 / Entity | [`zh/world/实体.md`](zh/world/实体.md) | [`en/mechanics/Inventory.md`](en/mechanics/Inventory.md) |
| 商店 / Shop | [`zh/items/商店.md`](zh/items/商店.md) | [`en/items/Shop.md`](en/items/Shop.md) |
| 用户界面 / UI | [`zh/mechanics/用户界面.md`](zh/mechanics/用户界面.md) | [`en/meta/Florr.io_UI.md`](en/meta/Florr.io_UI.md) |
| 术语 / Terminology | — | [`en/meta/Terminology.md`](en/meta/Terminology.md) |
| 护甲 / Armor | [`zh/mechanics/护甲.md`](zh/mechanics/护甲.md) | [`en/mechanics/Armor.md`](en/mechanics/Armor.md) |
| 剧毒 / Poison | [`zh/mechanics/中毒.md`](zh/mechanics/中毒.md) | [`en/mechanics/Poison.md`](en/mechanics/Poison.md) |
| 属性 / Attributes | — | [`en/mechanics/Attributes.md`](en/mechanics/Attributes.md) |

## 目录结构

```
reference/wiki/
├── index.json     # 机器可读索引：标题 / 相对路径 / 分类 / 原站 URL / 编辑时间 / 是否过时
├── README.md      # 本文件
├── zh/            # 中文维基
│   └── <分类>/<页面>.md
└── en/            # 英文维基
    └── <分类>/<页面>.md
```

文件名规则：原页面标题中的 `/` 替换为 ` - `，空格替换为 `_`，其余非法字符转 `_`。
中文与英文同名页面各自独立存放于 `zh/` 与 `en/` 下，互不覆盖。

## 文件格式

每个 `.md` 以 YAML front matter 开头，正文为转换后的 Markdown：

```yaml
---
title: "刺"
category: petals
source_wiki: zh
source_url: "https://florrio.fandom.com/zh/wiki/刺"
page_id: 749
source_bytes: 2051        # 原 wikitext 字节数，可用作篇幅参考
last_edited: "2026-08-02T07:34:41Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
outdated: true            # 仅 history/ 下的页面会有
---
```

正文保留：信息框（转成属性表）、各稀有度数值表、掉落概率表、正文段落、列表、内部链接、图片外链。

## 收录与排除规则

**只收 florr.io 本体内容。**

- 收录：主命名空间（`ns=0`）中描述官方游戏本体（花瓣、生物、地区、机制、天赋、物品、攻略、社区、历史）的条目。
- 排除 **二次创作 / 同人**：中文维基 `二/` 子页面与 `二次创作` 系列分类，英文维基 `Fantasy Idea:` / `Fantasy:` 命名空间。
- 排除 **非本体衍生作品**：Hornex.pro、flowr.fun / Flowr、Corol.io、MineFlorr、ExtraFlorr、Floof.io、Zorr.pro、Rrolf、Florr.cn、Florrooms、S.C.P. Florr、M29、EAM、HOI4 等（这些条目本身也在二创分类下，已一并排除）。
- 排除：重定向、消歧义页、其他命名空间（User / Talk / Module / File / Category）、正文短于 250 字节的残页。
- 分类优先级：`petals → mobs → areas → talents → mechanics → items → strategy → history → community → world → meta`。
- 地区名页面（花园 / 沙漠 / 丛林 / 海洋等）优先按地区归档，避免被其生物分类抢走。

## 已知局限

1. **社区维基 ≠ 官方数据。** 数值来自玩家实测与编辑者整理，可能落后于线上版本；`history/` 与带 `outdated: true` 的页面尤其如此。
2. 保存的是**渲染后快照**，不保留原始 wikitext：模板展开后的表格完整保留，但模板调用参数不可见。
3. 图片是外链（`static.wikia.nocookie.net`），未下载到本地，离线时无法显示。
4. 内部链接保留为页面标题形式（如 `[蜜蜂](蜜蜂)`），未改写成相对路径；如需跳转请用 `index.json` 按标题查路径。
5. 中文维基的花瓣信息框按稀有度分 10 个标签页渲染，转换后为连续段落——数据完整但行文重复。
6. 少数条目在原站即为残页（如公会子页、世界纪录表），内容本身就短。

## 相关文档

- `../wiki-sources.json` — 早期人工整理的 wiki 线索清单（含证据等级与核验状态）
- `../2026-11-30/` — 客户端构建产物与逆向分析记录（优先级高于本目录）
