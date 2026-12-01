---
title: "Chat/Tags"
category: meta
source_wiki: en
source_url: "https://official-florrio.fandom.com/wiki/Chat/Tags"
page_id: 8332
source_bytes: 8145
last_edited: "2026-11-24T22:24:30Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
---
**Tags** are a chat feature in [florr.io](https://florr.io). The player can use them to mention [Mobs](Mobs), [Petals](Petals), [Rarities](Rarity), [Talents](Talents), and [Achievements](Achievements) in the Chat that adapt to the viewer's selected language.

## Syntax

In this page, **angle brackets** < > are used to denote sections of syntax that the user needs to replace.

- The user should **not** include the angle brackets themselves when typing out the tag.

## [Rarity](Rarity) Tag Syntax

The syntax for a Rarity Tag is as follows:

[[r:<rarity>]]

The <rarity> term determines the rarity of the Tag.

- This term can be the name of a rarity itself, or a rarity number. Rarity numbers are zero-indexed, so "0" would be Common, "1" would be Unusual, and so on. Users opting to type the name of a rarity should always use the English name of the rarity. Additionally, the text must be lowercase.

### Example

| [[r:common]] or [[r:0]]<br>Common |
| --- |

## [Petal](Petals) Tag Syntax

The syntax for a Petal Tag is as follows:

[[p:<petal>:<rarity>]]

The <petal> term determines which petal the Tag will display.

- This term can be the name of a petal itself, or a petal ID. Petal IDs are one-indexed, so "1" would be [Basic](Basic), "2" would be [Light](Light), and so on. The user can obtain the petal ID of a petal by searching in [https://florr.io/static/i18n/en_US/petals.txt](https://florr.io/static/i18n/en_US/petals.txt). The position of the petal in that list is the petal ID. Users opting to type the name of a petal should always use the English name of the petal. Additionally, the text must be lowercase, and petal names with spaces must replace the spaces with underscores.

Similar to the syntax for the Rarity Tag, the <rarity> term determines the rarity of the Tag.

- This term can be the name of a rarity itself, or a rarity number. Rarity numbers are zero-indexed, so "0" would be Common, "1" would be Unusual, and so on. Users opting to type the name of a rarity should always use the English name of the rarity. Additionally, the text must be lowercase.

### Examples

| [[p:basic:common]] or [[p:1:0]]<br>Basic |
| --- |

| [[p:third_eye:mythic]] or [[p:43:5]]<br>Third Eye |
| --- |

## [Mob](Mobs) Tag Syntax

The syntax for a Mob Tag is as follows:

[[m:<mob>:<rarity>]]

The <mob> term determines which mob the Tag will display.

- This term can be the name of a mob itself, or a mob ID. Mob IDs are one-indexed, so "1" would be [Rock](Rock), "2" would be [Cactus](Cactus), and so on. The user can obtain the mob ID of a mob by searching in [https://florr.io/static/i18n/en_US/mobs.txt](https://florr.io/static/i18n/en_US/mobs.txt). The position of the mob in that list is the mob ID. Users opting to type the name of a mob should always use the English name of the mob. Additionally, the text must be lowercase, and mob names with spaces must replace the spaces with underscores.

Similar to the syntax for the Rarity and Petal Tags, the <rarity> term determines the rarity of the Tag.

- This term can be the name of a rarity itself, or a rarity number. Rarity numbers are zero-indexed, so "0" would be Common, "1" would be Unusual, and so on. Users opting to type the name of a rarity should always use the English name of the rarity. Additionally, the text must be lowercase.

### Examples

| [[m:rock:common]] or [[m:1:0]]<br>Rock |
| --- |

| [[m:fire_ant_soldier:super]] or [[m:23:7]]<br>Soldier Fire Ant |
| --- |

## [Achievement](Achievement) Tag Syntax

The syntax for an Achievement Tag is as follows:

[[a:<achievement>]]

The <achievement> term determines which Achievement the tag will display.

- This term must be an achievement ID. Achievement IDs are zero-indexed, so "0" would be Tutorial, and so on. The user can obtain the achievement ID of an achievement by searching in [https://florr.io/static/i18n/en_US/achievements.txt](https://florr.io/static/i18n/en_US/achievements.txt).

### Example

| [[a:69]]<br>Skill Issue |
| --- |

## [Talent](Talents) Tag Syntax

The syntax for a Talent Tag is as follows:

[[t:<talent>]]

The <talent> term determines which Talent the tag will display.

- This term must be a talent ID. Talent IDs have a strange indexing due to some talent IDs being removed, so "7" would be Loadout, "8" would be Loadout, and so on. Some talent IDs have been removed. An example of this is the talent ID of "1", which was originally one of the old Crafting talents that has since been removed. The user can obtain the talent ID of a talent by searching in [https://florr.io/static/i18n/en_US/talents.txt](https://florr.io/static/i18n/en_US/talents.txt). The position of the talent in that list is the talent ID.

### Example

| [[t:90]]<br>Duplicator |
| --- |

## Gallery

## Trivia

- Some players like to spam Skill Issue using the Achievement Tag [[a:69]]. A few other noteworthy tags are
- Invalid tags are returned directly to the chat as-is. An example of an invalid tag is [[r:1000]].
- Players can craft elaborate messages using Chat Tags that may fool unwitting observers. An example of such a message is "A [[r:7]] [[m:3:7]] has spawned!", which appears in-game as "**A Super Ladybug has spawned!**" Another example of such a message would be "A <insert old thing> [[a:119]] me while i was [[a:21-27]]", which appears as "**A <insert old thing Touched me while i was Growing Up**"

| [[V](Template:Game Info)] • [[E](Special:EditPage/Template:Game Info)][Game Info](Florr.io) |  |
| --- | --- |
| Objects | [Flower](Flower) ([Developer Statue](Developer Statue) • [Guests](Guests) • [M28](M28)) • [Map](Map) • [Mobs](Mobs) • [Petals](Petals) • [Portal](Portal) • [Super and Unique Mobs](Super and Unique Mobs) • [World Map](World Map) |
| Modifiers | [Attributes](Attributes) ([**Armor**](Armor) • [Luck](Luck (attribute)) • [**Mana**](Mana) • [**Poison**](Poison Damage) • [**Psionic Connection**](Psyonic Connection) • [**Undead**](Undead)) • [Level](Level) • [Status Effects](Status Effects) ([Underground](Underground) • [Unrevivable](Unrevivable)) • [XP](Experience) |
| Features | [Multihitting](Multihitting) • [Rarities](Rarity) • [Shortcuts](Shortcuts) • [Squad](Squads) • [Stars](Stars) • [Tutorial](Tutorial) • [Updates](Updates) ([October 23rd Update Sequence](October 23rd Update Sequence)) |
| [Interfaces](Florr.io UI) | [Achievements](Achievements) • [Assembler](Assembler) • [Changelog](Changelog) • [Chat](Chat) (**Tags** • [Whisper](Chat/Whispering)) • [Crafting](Crafting) • [Crystal](Crystal) • [Death screen](Death screen) • [Guild](Guilds) • [Inventory](Inventory) • [Minimap](Minimap) • [Mob Gallery](Mob Gallery) • [Oracle](Oracle) • [Plinko](Plinko) • [Shop](Shop) • [Talents](Talents) • [Titan](Titan) • [Title screen](Title screen) • [Trader](Trader) |
| Community | [AFK Farming](AFK Farming) • [Builds](Builds) • [Fantasy Idea](Fantasy Idea) • [Hall of Fame](Talk:Florr.io’s Hall of Fame) • [Mob Diversity](Mob Diversity) • [Notable Guilds In Florr.io](Notable Guilds In Florr.io) • [Shop Log](Shop Log) • [Terminology](Terminology) • [The Coral movement](Community:The Coral Movement) • [Tools](Tools) |
| Technical | [Ban](Ban) • [Bugs and Glitches](Bugs and Glitches) • [Drop Constant](Drop Constant) • ![Folder](https://static.wikia.nocookie.net/official-florrio/images/a/a4/Folder.png/revision/latest/scale-to-width-down/16?cb=20261124125810)[Game files](Game files) • [Mob spawner](Mob spawner) • [Scripts and Hacks](Scripts and Hacks) • [Server Codes](Server Codes) • [Static Florr.io](Static Florr.io) |
