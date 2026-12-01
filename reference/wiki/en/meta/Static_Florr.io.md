---
title: "Static Florr.io"
category: meta
source_wiki: en
source_url: "https://official-florrio.fandom.com/wiki/Static_Florr.io"
page_id: 1794
source_bytes: 5492
last_edited: "2026-11-24T22:24:30Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
---
|  | Work In Progress<br>This article is a work in progress and not completed. Some parts may be incomplete. |
| --- | --- |

**Static Florr.io** is a directory that can be used to access plaintext .TXT (Text File Document) files regarding florr.io's content, like [Mobs](Mobs), [Petals](Petals), [Talents](Talents), and [Achievements](Achievements), across all different languages. It can also be used to access a singleplayer, offline version of legacy Florr.io, which can be accessed by entering [https://static.florr.io/old/](https://static.florr.io/old/). It can also be used to access certain game assets, including map tiles and vector images (SVG). **NOTE: [https://florr.io/static/](https://florr.io/static/) is used to store files, while [https://static.florr.io/](https://static.florr.io/) is used to host Legacy Florr.io. It can be assumed that both are connected or the same.** Game files are stored in a folder labelled "*i18n*", containing separate files for each language: language folders are labelled corresponding to the name of the language (e.g. *en_US* for English, *zh_CN* for Simplified Chinese, *pt_BR* for Portuguese, etc): these individual folders have the following txt files, translated into their local language.

- [achievements.txt](Achievements)
- [attributes.txt](Attributes)
- [changelog.txt](Changelog)
- [chat.txt](Chat)
- [drops.txt](Map)
- commands.txt
- format.txt
- [maps.txt](World Map)
- [mobs.txt](Mobs)
- [petals.txt](Petals)
- [rarities.txt](Rarity)
- [talents.txt](Talents)
- [tutorial.txt](Tutorial)
- ui.txt

*format.txt* dictates how variables, like time and digit groupings, are displayed: they may differ between languages (e.g. European languages group every thousand, while East Asian languages group every myriad).<br>*ui.txt* dictates how UI elements are displayed.<br>*commands.txt* lists all available commands that can be used. These files can be accessed at [https://florr.io/static/i18n/](https://florr.io/static/i18n/) (clicking this link will result in a 403 Forbidden error). To access individual files, add the language name and text file name (e.g. [https://florr.io/static/i18n/en_US/mobs.txt](https://florr.io/static/i18n/en_US/mobs.txt), [https://florr.io/static/i18n/zh_CN/petals.txt](https://florr.io/static/i18n/zh_CN/petals.txt)).

## Image grabbing

Petal and Mob SVG files can be accessed on their own without a background through [https://florr.io/petals/1.svg](https://florr.io/petals/1.svg) or [https://florr.io/mobs/1.svg](https://florr.io/mobs/1.svg) (The 1 can be replaced with the desired mob/petal ID). Initially, images can be generated through Chromium Javascript with the following:

```
var img = new Image();img.src = florrio.utils.generatePetalImage(1, 2, 3, 4);document.body.innerHTML='';document.body.appendChild(img);

```

- 1 shows the petal, rarity box, and name.
- 2 only shows the transparent petal.
- 3 only shows the petal and rarity box.
- 4 only shows the petal and name.

Though, this method no longer works, since the command itself is now output as invalid.

## Legacy Florr

Using the link [https://static.florr.io/old/](https://static.florr.io/old/), one can access a singleplayer version of Florr.io that existed between 2020 and 2022, colloquially known as Legacy Florr. This version differs heavily from current versions: it was a FFA game with a very limited map, 38 petals, and 20 mobs. Legacy Florr uses the PvP system and contains a leaderboard, which was later used in [Hel](Hel) and the now-removed [PvP](PvP). The main menu had a settings, petal gallery, mob gallery, and changelog menu. There were only two settings: keyboard movement and the movement helper; the petal gallery showed the petals you collected instead of currently owned; mobs had specific rarities instead of being discoverable at every rarity, and the changelog stopped at Nov 2nd, 2020 before its rerelease on July 11th, 2022.

The old main menu.

Legacy Florr.io. The leaderboard is a staple of M28 games, like agar.io and diep.io, and would later be implemented in PvP and Hel.

## Legacy Petals and Mobs

The old game also had its own special petals. There were a total of 38 petals. There was not a single petal that had a rarity from common to unique. Unlike the current game, there were only six rarities: Common, Unusual, Rare, Epic, Legendary, and Unique.some petals have differences from the current version, for example: the cactus on the epic version was purple and poisonous, and the legendary version had three cacti; the stinger on the legendary form was triple instead of single; the Peas on the epic form were the current grapes, and the legendary form had grapes with large circles. Similarly to petals, mobs have 6 rarities. Also, mobs do not have every rarity, which is why some mobs, such as ladybug and beetle, have a Massive version (differences in size and drop chances). In this version, mobs do not have mechanics such as the hornet turning around when shot, the beetle's slowed rotation, the cactus's broken spines, and so on.

Legacy Florr.io petal gallery

[A full mobs gallery.png](Special:Upload?wpDestFile=A+full+mobs+gallery.png)

Legacy Florr.io mobs gallery

## Trivia

- Looking up [https://static.florr.io/](https://static.florr.io/) will result in a blank black screen with the words "ok" written in the top left.
- The tutorial is hosted on the *achievements.txt* file because it uses the achievements system. The UI elements of the tutorial (e.g. *You must be in-game for this part of the tutorial, just click the big green Ready button.*) are separate.
- ~~[https://florr-io-map-viewer.glitch.me/](https://florr-io-map-viewer.glitch.me/)~~ grabbed files from Static Florr.io.
- The *commands.txt* file does not translate administrator commands, since the developer speaks English.
