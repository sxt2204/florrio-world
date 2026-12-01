---
title: "Mob spawner"
category: mobs
source_wiki: en
source_url: "https://official-florrio.fandom.com/wiki/Mob_spawner"
page_id: 9754
source_bytes: 49350
last_edited: "2026-11-24T22:24:30Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
---
**Mob spawners** are map objects found in the [World Map](World Map) in [florr.io](Florr.io). The player cannot directly interact with mob spawners as they are not entities, but the player can influence the behavior of mob spawners through other methods, such as through the [Luck](Luck) attribute. As their name implies, mob spawners ambiently spawn [Mobs](Mobs) over time. Each mob spawner has set values that control what types of Mobs are spawned, as well as how many mobs can be spawned at once.

## Behavior

When a mob spawner attempts to spawn a Mob, it will undergo a spawning check for a randomized location within the spawner. If the spawn location would cause the spawned Mob to overlap another entity's hitbox, the mob will not spawn there, and the spawner will try again with a new randomized location until it finds a valid spawning location. This means that Mobs cannot spawn directly on top of [Flowers](Flower), [Petals](Petals), or other [Mobs](Mobs). However, if the mob spawner is constrained, it might spawn the mob directly next to one of those entities, which gives the appearance that the mob spawned directly on top of it. Mob spawners will spawn replacement mobs such as [Ghosts](Ghost) and [Squares](Square (Mob)) that can replace any spawned mob, even if that mob is not specified in the mob spawner's `mobs` property. Additionally, some specific replacement mobs such as the [Magic Firefly](Magic Firefly) and the [Shiny Ladybug](Shiny Ladybug) can replace specific mobs in the spawning process.

- Replacement mobs will never spawn when a Super [Blood Sacrifice](Blood Sacrifice) is used within a mob spawner.

## Properties

Mob spawners have several distinct properties. Some properties, such as `difficulty` and `density`, are required for a mob spawner to function. In contrast, some other properties are optional, and introduce extra behavior into the mob spawner.

### Difficulty

See also: [Luck (Attribute)](Luck (Attribute))

The `difficulty` property of a mob spawner controls the [Rarity](Rarity) of spawned [Mobs](Mobs). A high difficulty value leads to higher rarity mobs such as Mythics and Ultras, while a difficulty value near zero or negative leads to lower rarity mobs such as Commons.

- If a mob spawner has no difficulty property, it defaults to a difficulty of zero.
- Low difficulty values, despite weighting the majority of their spawns toward low Rarity Mobs, have an extremely small chance to spawn higher Rarity Mobs. This is why rare sightings such as an Ultra [Cactus](Cactus (Mob)) in the (Unusual) [Cactus Zone](Cactus (Mob)) sometimes happen.
- In contrast, the higher difficulty values have zero weight for spawning lower Rarity Mobs. For example, a difficulty 55 (Mythic) mob spawner is completely unable to spawn Common, Unusual, or Rare mobs.

The combined [Luck](Luck (Attribute)) [Attributes](Attributes) of all players within a certain radius of a mob spawner add on to the difficulty property of the mob spawner through a logarithmic relationship:

D f i n a l = D i n i t i a l + log 1.3 ⁡ ⁡ ( 1 + ∑ ∑ l u c k ) {\displaystyle D_{final}=D_{initial}+\operatorname {log} _{1.3}\left(1+\sum luck\right)} ![{\displaystyle D_{final}=D_{initial}+\operatorname {log} _{1.3}\left(1+\sum luck\right)}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/86a2120db2ec69de0aaba86dd13964c8c9ebbc14)

Below is a table with different luck values required to increase the difficulty by a specific amount.

- Note that the difficulty is increased by 2.5 with as low as 0.93 luck, which can easily be added by a single player.

| sum of Luck from nearby players | `difficulty` increase |
| --- | --- |
| 0.92690 | +2.5 |
| 2.71293 | +5.0 |
| 6.15443 | +7.5 |
| 12.7859 | +10.0 |
| 25.5639 | +12.5 |
| 50.1858 | +15.0 |
| 97.6299 | +17.5 |
| 189.045 | +20.0 |

In the in-game minimap, the player can press [ALT] to see the rarity colors of the mob spawners. White areas in the map do not have an associated mob spawner in that area.

- The rarity color shown in the minimap is decided by the highest [Rarity](Rarity) that has a >5% chance of spawning in that given mob spawner.
- The values used for the in-game display are the base difficulty values, and do not visually update with the dynamic Luck difficulty scaling.

<br> Below is a table with different in-game rarity colors of mob spawners in the minimap and difficulty values that are shown with that color.

| `difficulty` value | In-game [Rarity](Rarity) color |
| --- | --- |
| -5 | Common |
| -2.5 | Common |
| 0 | Unusual |
| 5 | Unusual |
| 10 | Rare |
| 15 | Rare |
| 17.5 | Rare |
| 20 | Epic |
| 25 | Epic |
| 30 | Legendary |
| 35 | Legendary |
| 40 | Legendary |
| 42.5 | Legendary |
| 45 | Mythic |
| 50 | Mythic |
| 55 | Mythic |
| 60 | Mythic |
| 62.5 | Mythic |
| 65 | Ultra |
| 70 | Ultra |
| 75 | Ultra |

### Density

The `density` property of a mob spawner controls how many [Mobs](Mobs) can spawn within a certain amount of space. A higher density value increases the amount of mobs that spawn, while a lower density value lowers this.

- The effect of the density property on *mob spawn rates per time unit* is currently not known. However, the density property instead changes the maximum amount of mobs that can be within a certain amount of space at once.
- The density property of a mob spawner has an unknown correlation to the difficulty property, but it is assumed to operate independently.

With a density value of zero, only one mob from that specific mob spawner can be alive at once. If that mob is killed, a new mob will spawn from that mob spawner.

### Mobs

The `mobs` property of a mob spawner controls which mobs are spawned by the mob spawner.

Syntax

value: `string`

`<mobName | biomeName>`

`<mobName | biomeName>":"<float> ";" "\n"? <mobName | biomeName>":"<float> ";" "\n"? ... (repeating terms)`

Examples

`"garden"`

`"ant_hole:0.05;\nrock:0.5;\ngarden:0.5;"`

If the mobs property uses the first form of syntax with only a mob name, the associated mob spawner will only spawn that mob.<br> Similarly, if it uses the first form of syntax but with a biome or [area](World Map) name, the associated mob spawner will spawn mobs with the standard spawning distributions from that biome or area. The second form of syntax for the mobs property specifies specific weights that the mob spawner will use. These weights determine the exact spawn rates of mobs.

- For example, a mob spawner with the mobs property `"ocean:3;jellyfish:1"` has two weights: three for the standard [Ocean](Ocean) mob distribution, and one for [Jellyfish](Jellyfish) specifically.
- The sum of the weights are 3.0 + 1.0 = 4.0 {\displaystyle 3.0+1.0=4.0} ![{\displaystyle 3.0+1.0=4.0}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/453bc2e232c2a1b1d8d86aa87ed548394333b78d).
- Therefore, the spawning rates from that mob spawner are 25% Jellyfish and 75% standard Ocean mobs distribution, because 1.0 4.0 = 0.25 {\displaystyle {\frac {1.0}{4.0}}=0.25} ![{\displaystyle {\frac {1.0}{4.0}}=0.25}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/7d86c32b0b54233c502938352aba399ad06bfb68) and 3.0 4.0 = 0.75 {\displaystyle {\frac {3.0}{4.0}}=0.75} ![{\displaystyle {\frac {3.0}{4.0}}=0.75}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/a956c1af90922e15b925c4c36c8a384b19f25d3b).

### Extra Spawn Delay

The `extra_spawn_delay` property of a mob spawner adds an extra spawning delay (in seconds) before the mob spawner can spawn a new mob. This is the only mob spawner property that is known to directly affect *mob spawn rates over time*.

### Force Rarity

The `force_rarity` property of a mob spawner overrides the preexisting difficulty property, if it exists, and forces all mobs spawned from the mob spawner to be that [Rarity](Rarity). For example, the mob spawner for the [Titan](Titan) uses a force_rarity property to force the Titan to spawn at the Unique rarity.

### Max Rarity

The `max_rarity` property of a mob spawner forcibly limits the maximum [Rarity](Rarity) of mobs spawned from the mob spawner.

## List of mob spawners

| ![Assembler](https://static.wikia.nocookie.net/official-florrio/images/a/ae/Assembler.png/revision/latest/scale-to-width-down/40?cb=20250225154106) | This section may be too technical for most readers to understand.<br>Please [help improve it](Special:EditPage/Mob spawner) to make it understandable to non-experts, without removing the technical details. (September 2026) |
| --- | --- |

Below is a comprehensive list of nearly all mob spawners in florr.io. *Note: Click on a tab to view the mob spawners in that region.*

## History

| Legacy Florr.io |  |
| --- | --- |
| January 19th 2020 | Added a mob spawning system. |
| Florr.io |  |
| July 11th 2022 | Mob spawning system significantly reworked into a waves system. |
| July 25th 2022 | Adjusted mobs in each wave. |
| September 5th 2022 | Special single-mob waves are no longer on specific waves, but can occur randomly on any wave. |
| Changed wave difficulty significantly. |  |
| November 6th 2022 | Tweaked number of mobs in each wave. |
| November 29th 2022 | Added the Luck skill. |
| December 1st 2022 | Clover now has the Luck attribute in its tooltip. |
| December 26th 2022 | Removed the Luck skill. |
| January 1st 2023 | An area can temporarily run out of mobs if they are farmed too quickly. |
| January 19th 2023 | Mob spawning system significantly reworked for the World Map. |
| February 14th 2023 | Ultra mobs now have a 1% chance of spawning as Super mobs. |
| May 3rd 2023 | Ultra mobs now spawn about 10x more frequently. |
| December 8th 2023 | Re-enabled the Luck talent. |
| December 25th 2023 | Ultra mobs now respawn twice as fast. Super mob spawn chance halved. |
| January 1st 2024 | Reverted the previous changes to Ultra mob spawns. |
| January 4th 2024 | Mythic mobs now respawn slightly more frequently. |
| January 5th 2024 | Ultra mobs can now spawn anywhere other mobs can. |
| Super mobs are no longer more likely to spawn longer an Ultra mob has gone unkilled. |  |
| June 1st 2024 | Clover no longer affects mob spawners. |
| December 11th 2024 | Mob spawners now increase their density if they are being overfarmed. |
| December 18th 2024 | Partially reverted the previous density changes. |
| May 20th 2025 | Nerfed many special zones to include a higher distribution of standard mob spawns from that area. |
| October 14th 2025 | Luck now affects mob spawners again. |

## Gallery

An image of the Pyramid mob spawners early in development.

Various mob spawners in Garden.

## Trivia

- The mob spawner system dates back to the Waves era, where the entire Waves map was controlled by a single dynamic mob spawner. Now, each map may have multiple different mob spawners within them, each able to spawn its own mobs.
- The density system was significantly modified in multiple updates over a long span of time. In multiple scattered updates throughout 2023 and 2024, density values of individual mob spawners were changed. On December 11th 2024, mob spawners dynamically increased their density if they were being overfarmed, up to ten times their base density. This density change was balanced on December 18th 2024, but still had much of its original effect.
- Luck had an effect on mob spawners dating back to the initial release of the [Clover](Clover). On an unknown update, the effect of Luck on mob spawners was removed. On October 14th 2025, the effect of Luck on mob spawners was added back with a similar functionality.
- The [Termite Mound](Termite Mound) and Super+ [Worm (Area)](Worm (Area)) zones have no mob spawners despite having mobs, because the mobs are pre-spawned when the area is first loaded. This is proven by the fact that mobs do not respawn in those areas.
- The mob spawners for normal [Hel](Hel) mobs and [Gamblers](Gambler) are separate. By using [Light Bulb](Light Bulb) to make every normal Hel mob in the Ultra Zone aggressive, and [Ankh](Ankh) to teleport away, the player can lure all of the Mythic and Ultra [Hel Beetles](Hel Beetle), [Hel Wasps](Hel Wasp), [Hel Spiders](Hel Spider), and [Hel Centipedes](Hel Centipede) to a far away area, typically the bottom of the map. This will leave the area empty and allow easy looting of Mythic and Ultra Gamblers. The player should only do this if there are no other players to lure the mobs back.
- The mob spawners in the [Rift](Rift) dynamically increase their difficulty as the match progresses, starting at Common and presumably scaling to Legendary and Mythic as the match is about to end.
- Mob spawners in Pyramid used to occupy only the centers of the Pyramid's grid space, leading to visible white gaps in the minimap. The rarity color display for mob spawners used to display a Super color for the [Pharaoh Beetle](Pharaoh Beetle) mob spawner in Pyramid, but this has since been fixed.
- [Blood Sacrifice](Blood Sacrifice) can only be used within mob spawners with a difficulty property higher than 20.

## See also

- [Luck (Attribute)](Luck (Attribute))

## References

1. ↑ [garden.tmj](https://florr.io/static/maps/garden.tmj). Florr.io. Retrieved on October 7, 2026.
2. ↑ ["Okay let me correct that. They don’t spawn on top of players. They can spawn very close to them, though"](https://discord.com/channels/668937237010055189/668939882416308274/1231397702923845634) in *#general* of florr.io – @M28 on Discord, April 21st 2024.
3. ↑ ["there should be a log and there should be a 1.3, so it's probably that lol"](https://discord.com/channels/668937237010055189/668939882416308274/1054163964709326970) in *#general* of florr.io – @M28 on Discord, December 18th 2022.
4. ↑ ["the color is decided by the highest rarity that has a >5% chance of spawning"](https://discord.com/channels/668937237010055189/668939882416308274/1449512779273863318) in *#general* of florr.io – @M28 on Discord, December 13th 2025.

<br>
