---
title: "Armor"
category: mechanics
source_wiki: en
source_url: "https://official-florrio.fandom.com/wiki/Armor"
page_id: 2989
source_bytes: 5631
last_edited: "2026-11-24T22:24:30Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
---
**Armor** is an [attribute](Attributes) in [florr.io](Florr.io). It reduces incoming physical **Damage** taken by a flat amount.

## Overview

The **Armor** attribute is a global attribute, and can apply to [Petals](Petals), [Mobs](Mobs), and [Flowers](Flower). **Armor** is an attribute of nearly all mobs in florr.io, excluding the [Fire Ant Burrow](Fire Ant Burrow). While Armor does not work on **Poison** damage or **Lightning** damage, it reduces incoming physical **Damage** taken by a flat amount. If an incoming instance of physical **Damage** is less than the receiving entity's **Armor** value, the physical damage instance will be cancelled entirely. Otherwise, the receiving entity will take ( Damage − − Armor ) {\displaystyle \left({\text{Damage}}-{\text{Armor}}\right)} ![{\displaystyle \left({\text{Damage}}-{\text{Armor}}\right)}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/5663f8f035388a4e80fdf13894d3ed5c5b8f77ad) **Damage** from that damage instance.

- Each individual [Multihitting](Multihitting) instance from a [Petal](Petals) counts as its own **Damage** instance, despite up to 10 multihits being able to be dealt to an entity in a single tick. This means that **Armor** will act on each of the instances individually.
- Even if a physical **Damage** instance is cancelled entirely by the target's **Armor**, status effects associated with that damage instance can still apply to the target.

### Negative Armor

See also: [Bur](Bur) and [Mantis](Mantis)

If the **Armor** value of the victim is negative through **Armor Debuffs** inflicted by the [Bur](Bur) or the [Mantis](Mantis), the target will take increased damage compared to if they had no **Damage** at all. Negative Armor can turn otherwise harmless **Damage** instances into lethal damage. For example, if an entity has -1000 **Armor** and takes an instance of 1.0 **Damage**, the target will take 1 − − ( − − 1000 ) = 1001 {\displaystyle 1-\left(-1000\right)=1001} ![{\displaystyle 1-\left(-1000\right)=1001}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/aba93a1d666578bd652a9a29d091b536c9e742d4)**Damage** from that damage instance.

## Mobs

### Default Mob Armor

While nearly all mobs have **Armor**, the vast majority have the default **Armor** stat. Mobs with the default **Armor** stat do not continue their **Armor** scaling into the Super+ rarities.

- Note that the **Armor** values for most Mobs start at 0.8 **Armor** for Common, and are rounded to the nearest integer.

| [Rarity](Rarity) | **Armor** Stat for most mobs | Compared to Common mob | Compared to previous rarity |
| --- | --- | --- | --- |
| Common | 1 | 1x | 3x |
| Unusual | 2 | 3x |  |
| Rare | 7 | 9x |  |
| Epic | 22 | 27x |  |
| Legendary | 65 | 81x |  |
| Mythic | 194 | 243x |  |
| Ultra | 583 | 729x |  |
| Super | 1x |  |  |
| Eternal and Unique |  |  |  |

### Extra Mob Armor

Mobs such as [Leafbug](Leafbug) and the Mecha mobs ([Mecha Flower](Mecha Flower), [Mecha Crab](Mecha Crab), [Mecha Spider](Mecha Spider), and [Mecha Wasp](Mecha Wasp)) have extra **Armor** stats which do not cap at a specific rarity, unlike base **Armor**. For example, the extra **Armor** of an Ultra Mecha Flower is 4,228 (total) - 583 (base) = 3,645, whereas that of a Super Mecha Flower is 11,518 (total) - 583 (base) = 10,935, triple the previous rarity. The extra **Armor** scales exactly like petal damage, petal health (with some exceptions), or mob body damage. Below is a list of mobs that have Extra Mob **Armor**.

| Mob Name | Base Armor (Common) | Extra Armor (Common) |
| --- | --- | --- |
| [Bubble (Mob)](Bubble (Mob)) | 0.8 | 5 |
| [Leafbug](Leafbug) | 0.8 | 10 |
| [Golden Leafbug](Golden Leafbug) | 0.8 | 10 |
| [Mecha Flower](Mecha Flower) | 0.8 | 5 |
| [Mecha Wasp](Mecha Wasp) | 0.8 | 2 |
| [Mecha Spider](Mecha Spider) | 0.8 | 2 |
| [Mecha Crab](Mecha Crab) | 0.8 | 2 |

## Petals

As of September 2026, there are three [Petals](Petals) in [florr.io](Florr.io) that interact with the **Armor** system in some way: The [Bone](Bone), the [Root](Root), and the [Bur](Bur). The Bone and the Root are especially significant because they do not grant persistent **Armor** unlike the direct **Armor** attributes of most [Mobs](Mobs), and instead grant **Armor** that can be reduced over time.

### Bone

See also: [Bone](Bone)

The Bone petal directly inherits the **Armor** attribute, meaning that incoming **Damage** dealt to the Bone is reduced by a flat amount. However, the **Armor** of the Bone is halved every time it collides with an entity.

### Root

See also: [Root](Root)

The Root petal grants **Armor** to the [Flower](Flower) through an Interval and stack system, where every two seconds the flower gains a stack of **Armor**, up to ten stacks. When the flower takes damage, a stack of **Armor** is lost.

## Trivia

- The [Shell](Shell) mob used to have the same **Armor** attribute as the [Leafbug](Leafbug). This has since been changed, and the Shell now has a Shield attribute.
- The [Bone](Bone) received changes to its armor system after the [Multihitting](Multihitting) changes: On October 23rd 2025, the Bone's **Armor** was reworked from 3 (Common) -> 5, however the Bone loses half of its **Armor** each hit. Before this change, the Bone had persistent **Armor**, and could stay alive permanently when fighting certain lower [Rarity](Rarity) mobs. On October 24th 2025, the Bone's **Armor** was buffed from 5 (Common) -> 10.
- On November 3rd 2025, the [Root](Root) was significantly reworked. Instead of granting flat **Armor** in the defensive position, the Root was changed to use an Interval and stack system.
- On December 23rd 2025, the [Root](Root)'s Interval was doubled, likely because it was too effective in the [Rift](Rift). Even still, as of September 2026 the Root remains an incredibly powerful petal in the Rift.

| [[V](Template:Game Info)] • [[E](Special:EditPage/Template:Game Info)][Game Info](Florr.io) |  |
| --- | --- |
| Objects | [Flower](Flower) ([Developer Statue](Developer Statue) • [Guests](Guests) • [M28](M28)) • [Map](Map) • [Mobs](Mobs) • [Petals](Petals) • [Portal](Portal) • [Super and Unique Mobs](Super and Unique Mobs) • [World Map](World Map) |
| Modifiers | [Attributes](Attributes) (Armor • [Luck](Luck (attribute)) • [**Mana**](Mana) • [**Poison**](Poison Damage) • [**Psionic Connection**](Psyonic Connection) • [**Undead**](Undead)) • [Level](Level) • [Status Effects](Status Effects) ([Underground](Underground) • [Unrevivable](Unrevivable)) • [XP](Experience) |
| Features | [Multihitting](Multihitting) • [Rarities](Rarity) • [Shortcuts](Shortcuts) • [Squad](Squads) • [Stars](Stars) • [Tutorial](Tutorial) • [Updates](Updates) ([October 23rd Update Sequence](October 23rd Update Sequence)) |
| [Interfaces](Florr.io UI) | [Achievements](Achievements) • [Assembler](Assembler) • [Changelog](Changelog) • [Chat](Chat) ([Tags](Chat/Tags) • [Whisper](Chat/Whispering)) • [Crafting](Crafting) • [Crystal](Crystal) • [Death screen](Death screen) • [Guild](Guilds) • [Inventory](Inventory) • [Minimap](Minimap) • [Mob Gallery](Mob Gallery) • [Oracle](Oracle) • [Plinko](Plinko) • [Shop](Shop) • [Talents](Talents) • [Titan](Titan) • [Title screen](Title screen) • [Trader](Trader) |
| Community | [AFK Farming](AFK Farming) • [Builds](Builds) • [Fantasy Idea](Fantasy Idea) • [Hall of Fame](Talk:Florr.io’s Hall of Fame) • [Mob Diversity](Mob Diversity) • [Notable Guilds In Florr.io](Notable Guilds In Florr.io) • [Shop Log](Shop Log) • [Terminology](Terminology) • [The Coral movement](Community:The Coral Movement) • [Tools](Tools) |
| Technical | [Ban](Ban) • [Bugs and Glitches](Bugs and Glitches) • [Drop Constant](Drop Constant) • ![Folder](https://static.wikia.nocookie.net/official-florrio/images/a/a4/Folder.png/revision/latest/scale-to-width-down/16?cb=20261124125810)[Game files](Game files) • [Mob spawner](Mob spawner) • [Scripts and Hacks](Scripts and Hacks) • [Server Codes](Server Codes) • [Static Florr.io](Static Florr.io) |
