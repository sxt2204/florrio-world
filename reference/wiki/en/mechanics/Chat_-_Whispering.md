---
title: "Chat/Whispering"
category: mechanics
source_wiki: en
source_url: "https://official-florrio.fandom.com/wiki/Chat/Whispering"
page_id: 5725
source_bytes: 2067
last_edited: "2026-11-24T22:24:30Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
---
<br> **Whispering** is a feature in florr.io that allows direct private messaging to a different player across different servers, provided they are online. Whispering was added on 26th January 2025. It is similar to the [squad](Squads) or [guild](Guilds) chat, as it is located in a different chat channel than normal chat. [Guests](Guests) cannot send or receive whispers. The player can use /r or /reply to reply to the latest received whisper.

| Name | Description | Functionality | Arguments |
| --- | --- | --- | --- |
| **/whisper**<br>**/w** | *Sends a message to a specific player.* | This command will send a message to a specific player that is online. | target, message |

| Event | File Path | Message |
| --- | --- | --- |
| Whisper target is invalid | Chat/CommandError/InvalidWhisperTarget | **Invalid target.** |
| Whisper target cannot be found | Chat/CommandError/WhisperTargetNotFound | **Target not found.** |
| Whisper target is offline or has Whispers disabled | Chat/CommandError/WhisperTargetNotConnected | **Target not connected or not accepting whispers.** |
| Whisper target is the player themselves | Chat/CommandError/WhisperSelf | **You can keep those thoughts in your head.** |
| Attempting to Whisper as a Guest | Chat/CommandError/GuestsCannotSendWhispers | **Guests cannot send whispers.** |
| Whisper target is a Guest | Chat/CommandError/GuestsCannotReceiveWhispers | **Guests cannot receive whispers.** |
| Attempting to Whisper with Whispers disabled | Chat/CommandError/WhispersDisabled | **You cannot send whispers if you have whispers disabled in the settings.** |

| [[V](Template:Game Info)] • [[E](Special:EditPage/Template:Game Info)][Game Info](Florr.io) |  |
| --- | --- |
| Objects | [Flower](Flower) ([Developer Statue](Developer Statue) • [Guests](Guests) • [M28](M28)) • [Map](Map) • [Mobs](Mobs) • [Petals](Petals) • [Portal](Portal) • [Super and Unique Mobs](Super and Unique Mobs) • [World Map](World Map) |
| Modifiers | [Attributes](Attributes) ([**Armor**](Armor) • [Luck](Luck (attribute)) • [**Mana**](Mana) • [**Poison**](Poison Damage) • [**Psionic Connection**](Psyonic Connection) • [**Undead**](Undead)) • [Level](Level) • [Status Effects](Status Effects) ([Underground](Underground) • [Unrevivable](Unrevivable)) • [XP](Experience) |
| Features | [Multihitting](Multihitting) • [Rarities](Rarity) • [Shortcuts](Shortcuts) • [Squad](Squads) • [Stars](Stars) • [Tutorial](Tutorial) • [Updates](Updates) ([October 23rd Update Sequence](October 23rd Update Sequence)) |
| [Interfaces](Florr.io UI) | [Achievements](Achievements) • [Assembler](Assembler) • [Changelog](Changelog) • [Chat](Chat) ([Tags](Chat/Tags) • **Whisper**) • [Crafting](Crafting) • [Crystal](Crystal) • [Death screen](Death screen) • [Guild](Guilds) • [Inventory](Inventory) • [Minimap](Minimap) • [Mob Gallery](Mob Gallery) • [Oracle](Oracle) • [Plinko](Plinko) • [Shop](Shop) • [Talents](Talents) • [Titan](Titan) • [Title screen](Title screen) • [Trader](Trader) |
| Community | [AFK Farming](AFK Farming) • [Builds](Builds) • [Fantasy Idea](Fantasy Idea) • [Hall of Fame](Talk:Florr.io’s Hall of Fame) • [Mob Diversity](Mob Diversity) • [Notable Guilds In Florr.io](Notable Guilds In Florr.io) • [Shop Log](Shop Log) • [Terminology](Terminology) • [The Coral movement](Community:The Coral Movement) • [Tools](Tools) |
| Technical | [Ban](Ban) • [Bugs and Glitches](Bugs and Glitches) • [Drop Constant](Drop Constant) • ![Folder](https://static.wikia.nocookie.net/official-florrio/images/a/a4/Folder.png/revision/latest/scale-to-width-down/16?cb=20261124125810)[Game files](Game files) • [Mob spawner](Mob spawner) • [Scripts and Hacks](Scripts and Hacks) • [Server Codes](Server Codes) • [Static Florr.io](Static Florr.io) |
