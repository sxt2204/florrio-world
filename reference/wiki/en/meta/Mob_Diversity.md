---
title: "Mob Diversity"
category: meta
source_wiki: en
source_url: "https://official-florrio.fandom.com/wiki/Mob_Diversity"
page_id: 7948
source_bytes: 3598
last_edited: "2026-11-24T22:24:30Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
---
| ![FlorrCleanup](https://static.wikia.nocookie.net/official-florrio/images/f/f8/FlorrCleanup.png/revision/latest?cb=20260917205920) | This article may **require [cleanup](Florr.io Community Wiki:Manual of Style)** to meet the standards of the Florr.io Wiki.<br>Please consider helping to [improve this article](Special:EditPage/Mob Diversity) if you can.<br>The specific problem is: **Tone and point of view needs to be changed away from "narrative second person", and toward "encyclopedia". Additionally, still needs a bit of help with spelling/grammar, and use of first person terms like "we" should be completely removed (September 2026)** |
| --- | --- |

Mob Diversity is a statistic that shows how many kinds of [Mobs](Mobs) can spawn in the same area.

## Calculating

To calculate mob diversity, variables for mobs (like a, b, c and so on) are used. Then, they get converted into percentages and they are sorted from highest to lowest. The formula for mob diversity follows as: 1 + b % % a % % + c % % a % % + . . . {\displaystyle 1+{\frac {b\%}{a\%}}+{\frac {c\%}{a\%}}+...} ![{\displaystyle 1+{\frac {b\%}{a\%}}+{\frac {c\%}{a\%}}+...}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/8fbb529f470136b96716c230ff11b8ebf674b1e6). Since the variable "a" has the highest value, next variables get divided by it, like b% divided by a%, c% divided by a%. Using algebraic manipulations, the formula converts into this simpliest point: 100 a {\displaystyle {\frac {100}{a}}} ![{\displaystyle {\frac {100}{a}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/ead40f8cb37409d01f9d6a4768a9e9d05e1792ef).

### Examples

For example, the mobs and their spawnrates in Fire Ant Hell are approximately:

- Soldier Fire Ant - 90% - denoted as "a"
- Worker Fire Ant - 5% - denoted as "b"
- Baby Fire Ant - 3% - denoted as "c"
- Queen Fire Ant - 0% - denoted as "d"
- Worm 2% - denoted as "e".

Its Mob Diversity is calculated as 1+5/90+3/90+0/90+2/90=1.111 (100/90). For example, the mobs and their spawnrates in Sewers box are approximately:

- Spider - 35% - denoted as "a"
- Fly - 35% - denoted as "b"
- Moth - 15% - denoted as "c"
- Roach - 15% - denoted as "d"

Its Mob Diversity is calculated as 1+35/35+15/35+15/35=2.857. (100/35)

## Issues and potential solutions

The problem with measuring like this is that it results in a large focus on the a value which means that if a class is equal to a or is very close then the diversity will still measure quite high. 100/40 measures as 2.5 even though it could look like 40%, 40% and 20% which is quite a low variance One way is to use a compound index like for example measure the value obtained from this and then also measure the total amount of classes. This could work however it becomes harder to understand. Another method is to use the complex mathematical formula where you take all the percentages of each class, convert it to decimals and then put them into the formula − − p ∗ ∗ l n ( p ) {\displaystyle -p*ln(p)} ![{\displaystyle -p*ln(p)}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/b8f677df88f2c095b6ba082e65a9c7ebab0de2e4) and then you sum them all together. You then take this and put it in this formula: v a l u e l n ( n ( C ) ) {\displaystyle {\frac {value}{ln(n(C))}}} ![{\displaystyle {\frac {value}{ln(n(C))}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/425a004b2e49a7dfc6ebc122cdc067c691669919) where v is the value derived from the previous steps and C is the set of all classes (N(a) means the number of elements in set a). The full formula using everything is ∑ ∑ x ∈ ∈ C ( − − p ∗ ∗ l n ( p ) ) l n ( n ( C ) ) {\displaystyle {\frac {\sum _{x\in C}(-p*ln(p))}{ln(n(C))}}} ![{\displaystyle {\frac {\sum _{x\in C}(-p*ln(p))}{ln(n(C))}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/7b55d6a9f427b275d5cf931094401c61fdbcf8be). This is called the Shannon diversity index. The main downside is that it is hard to explain how to use and is harder to explain how it makes sense. For example most players and most people do not understand why logarithms create a good measure of when something is surprising which is what this is based on.

## Applications

Often measuring mob density is usefull as it shows that a biome has more of one mob only which makes that zone more heavily dependent on the drop's of that specific mob. For example all 3 zones in [Ant Hell](Ant Hell) are heavily connected to the singular Soldier Ant, meaning that the drops of that one mob heavily outweight the drops of all the other mobs. In other zones this is not as much the case. Using factors such as Mob Diversity and the amount of petals dropped by mobs can allow you to evaluate the resultant approx. rates for a zone. This is also usefull for categorising the special zones of a biome from the map viewer and so a special zone's spawner can be identified.

| [[V](Template:Game Info)] • [[E](Special:EditPage/Template:Game Info)][Game Info](Florr.io) |  |
| --- | --- |
| Objects | [Flower](Flower) ([Developer Statue](Developer Statue) • [Guests](Guests) • [M28](M28)) • [Map](Map) • [Mobs](Mobs) • [Petals](Petals) • [Portal](Portal) • [Super and Unique Mobs](Super and Unique Mobs) • [World Map](World Map) |
| Modifiers | [Attributes](Attributes) ([**Armor**](Armor) • [Luck](Luck (attribute)) • [**Mana**](Mana) • [**Poison**](Poison Damage) • [**Psionic Connection**](Psyonic Connection) • [**Undead**](Undead)) • [Level](Level) • [Status Effects](Status Effects) ([Underground](Underground) • [Unrevivable](Unrevivable)) • [XP](Experience) |
| Features | [Multihitting](Multihitting) • [Rarities](Rarity) • [Shortcuts](Shortcuts) • [Squad](Squads) • [Stars](Stars) • [Tutorial](Tutorial) • [Updates](Updates) ([October 23rd Update Sequence](October 23rd Update Sequence)) |
| [Interfaces](Florr.io UI) | [Achievements](Achievements) • [Assembler](Assembler) • [Changelog](Changelog) • [Chat](Chat) ([Tags](Chat/Tags) • [Whisper](Chat/Whispering)) • [Crafting](Crafting) • [Crystal](Crystal) • [Death screen](Death screen) • [Guild](Guilds) • [Inventory](Inventory) • [Minimap](Minimap) • [Mob Gallery](Mob Gallery) • [Oracle](Oracle) • [Plinko](Plinko) • [Shop](Shop) • [Talents](Talents) • [Titan](Titan) • [Title screen](Title screen) • [Trader](Trader) |
| Community | [AFK Farming](AFK Farming) • [Builds](Builds) • [Fantasy Idea](Fantasy Idea) • [Hall of Fame](Talk:Florr.io’s Hall of Fame) • **Mob Diversity** • [Notable Guilds In Florr.io](Notable Guilds In Florr.io) • [Shop Log](Shop Log) • [Terminology](Terminology) • [The Coral movement](Community:The Coral Movement) • [Tools](Tools) |
| Technical | [Ban](Ban) • [Bugs and Glitches](Bugs and Glitches) • [Drop Constant](Drop Constant) • ![Folder](https://static.wikia.nocookie.net/official-florrio/images/a/a4/Folder.png/revision/latest/scale-to-width-down/16?cb=20261124125810)[Game files](Game files) • [Mob spawner](Mob spawner) • [Scripts and Hacks](Scripts and Hacks) • [Server Codes](Server Codes) • [Static Florr.io](Static Florr.io) |
