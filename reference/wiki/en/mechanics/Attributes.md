---
title: "Attributes"
category: mechanics
source_wiki: en
source_url: "https://official-florrio.fandom.com/wiki/Attributes"
page_id: 5921
source_bytes: 24421
last_edited: "2026-11-24T22:24:30Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
---
| ![FlorrSoil](https://static.wikia.nocookie.net/official-florrio/images/e/ec/FlorrSoil.webp/revision/latest/scale-to-width-down/30?cb=20240404003538) | Long Page<br>This article has lots of content and is very long. It is not advised to read the entirety of this article in one sitting. |
| --- | --- |

Attributes are different status effects or properties a [flower](Flower), [mob](Mob), or [petal](Petal) can posess. They can range from widely used statistics such as **Health** and **Body Damage**, to specific characteristics used only by one specific entity such as **Allows finding magic petals**.

## Common Attributes

| Attribute Name | Description |
| --- | --- |
| **Health** | The Health attribute typically refers to the maximum health that an entity may possess. When that entity takes damage, its health is reduced, and when its health reaches zero it dies. |
| **Damage** | The Damage attribute typically refers to the damage that an entity can deal to other entities. This is usually in the form of collision damage, also known as Physical Damage. |
| **Armor** | The Armor attribute reduces incoming Physical Damage by a flat amount. |
| **Duration** | The Duration attributes typically refer to a time duration that a status effect lasts for. |
| **Heal** | The Heal attributes typically refer to the amount of healing that an entity can apply for itself. Healing typically restores the entity's lost health, if any. |
| **Poison** | The Poison attributes refer to Poison damage, where damage is applied steadily over time. Poison damage is not Physical Damage, and thus bypasses Armor and Evasion. |
| **Lightning** | The Lightning attributes refer to Lightning damage. Lightning damage is not Physical Damage, and thus bypasses Armor and Evasion. The most well-known forms of Lightning damage, such as the [Lightning](Lightning) petal, typically involve a form of chain-lightning mechanic. |
| Evasion | The Evasion attribute gives the entity a percentage chance to dodge incoming Physical Damage. Damaged dodged via the Evasion attribute deals zero damage to the entity. |

<br> Below is a comprehensive list of Flower, Mob, and Petal attributes.

## List of Flower Attributes

| Name | Description | Increased by | Output Path | Color |
| --- | --- | --- | --- | --- |
| **Health** | The maximum health that a flower can possess. Taking damage will reduce a flower's health, and once it reaches zero, the flower dies. | Increased by: [Health](Health) Talent, [Cactus](Cactus), [Soil](Soil), [Relic](Relic)<br>Decreased by: [Sponge](Sponge) | Flower/Attribute/Health<br>Flower/Attribute/HealthNoColon | **#66ff66** |
| **Body Damage** | The physical damage a flower's body deals upon collision with other entities. | [Sharp Edges](Sharp Edges) Talent, [Cutter](Cutter) | Flower/Attribute/BodyDamage<br>Flower/Attribute/BodyDamageNoColon | **#ff6666** |
| **Body Poison** | The Poison damage a flower's body inflicts upon some other entities. | [Body Toxicity](Body Toxicity) Talent | Flower/Attribute/BodyPoison | **#ce76db** |
| Luck | Increases the chances of a flower landing a critical hit when using [Dice](Dice) and the mob difficulty within a certain radius. | [Luck](Luck) Talent, [Clover](Clover) | Flower/Attribute/LuckNoColon | #d2eb34 |
| Petal Rotation | Determines the rotation speed of a flower's petals. | Increased by [Petal Rotation](Petal Rotation) Talent, [Faster](Faster).<br>Decreased by [Heavy](Heavy), `/rot-speed`. | Flower/Attribute/RotationSpeedNoColon | #d2eb34 |
| Attack Range | Determines how much petals are extended when in the offensive position. | [Reach](Reach) Talent, [Third Eye](Third Eye) | Flower/Attribute/AttackRangeNoColon | #d2eb34 |
| **Healing** | Determines how much the healing of the flower's petals is multiplied by. | [Medic](Medic) Talent, [Basil](Basil) | Flower/Attribute/HealingNoColon | **#ff94c9** |
| **Petal Health** | Determines how much the petal health of the flower's petals is multiplied by. | Petal Health Talent, [Dead Leaf](Dead Leaf) | Flower/Attribute/PetalHealthNoColon | **#66ff66** |
| **Armor** | Reduces incoming Physical Damage by a flat amount. Not officially a flower attribute. | Increased by [Root](Root).<br>Decreased by [Mantis](Mantis) projectiles. | Petal/Attribute/Armor | **#666666** |

## List of Mob Attributes

| Name | Function | Affects | Output Path | Color |
| --- | --- | --- | --- | --- |
| **Health** | The maximum health that a mob can possess. Taking damage will reduce a mob's health, and once it reaches zero, the mob dies. | Many Mobs | Mob/Attribute/Health<br>Mob/Attribute/HealthNoColon | **#66ff66** |
| **Health Range** | The minimum and maximum range of health that a mob can spawn with. | [Rock (Mob)](Rock (Mob)), [Bush](Bush), and [Cactus (Mob)](Cactus (Mob)). | Mob/Attribute/HealthRange | **#66ff66** |
| **Damage** | The physical damage a mob's body deals upon collision with other entities. | Many Mobs | Mob/Attribute/Damage<br>Mob/Attribute/DamagePerSecond | **#ff6666** |
| **Damage (Lightning)** | The Lightning damage a mob's body deals upon collision with other entities. Does not refer to chain-lightning damage. | [Jellyfish](Jellyfish), [Mecha Spider](Mecha Spider). | Mob/Attribute/Damage/Lightning<br>Mob/Attribute/DamagePerSecond/Lightning | **#36ffe7** |
| **Armor** | Reduces incoming Physical Damage by a flat amount. | Many Mobs. However, [Bubble (Mob)](Bubble (Mob)), [Golden Leafbug](Golden Leafbug), [Leafbug](Leafbug), [Mecha Crab](Mecha Crab), [Mecha Flower](Mecha Flower), [Mecha Spider](Mecha Spider), and [Mecha Wasp](Mecha Wasp) have an increased [Armor](Armor) stat. | Mob/Attribute/Armor | **#666666** |
| **Poison** | The Poison damage a mob deals to other entities. | [Spider](Spider), [Hel Spider](Hel Spider), [Barrel](Barrel), and Super+ [Worm](Worm). | Mob/Attribute/Poison<br>Mob/Attribute/PoisonPerSecond | **#ce76db** |
| **Psionic Connection** | A property that allows all entities with Psyonic Connection to divide damage amongst each other. | [Baby Termite](Baby Termite), [Worker Termite](Worker Termite), [Soldier Termite](Soldier Termite), and [Termite Overmind](Termite Overmind). | Mob/Attribute/PsionicConnection | **#c7a138** |
| **Pollen Health** | The health value of pollen dropped by [Bumble Bees](Bumble Bee), which are spawned periodically and can deal damage to flowers and allied mobs. | [Bumble Bee](Bumble Bee) | Mob/Attribute/PollenHealth | **#66ff66** |
| **Pollen Damage** | The damage value of pollen dropped by [Bumble Bees](Bumble Bee), which are spawned periodically and can deal damage to flowers and allied mobs. | [Bumble Bee](Bumble Bee) | Mob/Attribute/PollenDamage | **#ff6666** |
| **Missile Health** | The health value of missiles fired by various mobs. | [Dandelion (Mob)](Dandelion (Mob)), [Hel Wasp](Hel Wasp), [Hornet](Hornet), [Mantis](Mantis), [Mecha Wasp](Mecha Wasp), [Scorpion](Scorpion), and [Wasp](Wasp). | Mob/Attribute/MissileHealth<br>Mob/Attribute/DandelionHealth<br>Mob/Attribute/MantisPeaHealth | **#66ff66** |
| **Missile Damage** | The damage value of missiles fired by various mobs. | [Dandelion (Mob)](Dandelion (Mob)), [Hel Wasp](Hel Wasp), [Hornet](Hornet), [Mantis](Mantis), [Mecha Wasp](Mecha Wasp), [Scorpion](Scorpion), and [Wasp](Wasp). | Mob/Attribute/MissileDamage<br>Mob/Attribute/DandelionDamage<br>Mob/Attribute/MantisPeaDamage | **#ff6666** |
| **Missile Poison** | The poison value of missiles fired by [Scorpions](Scorpion). | [Scorpion](Scorpion) | Mob/Attribute/MissilePoison | **#ce76db** |
| **Pearl Health** | The health value of pearls summoned by [Shells](Shell) from time to time. | [Shell (Mob)](Shell (Mob)) | Mob/Attribute/PearlHealth | **#66ff66** |
| **Pearl Damage** | The damage value of pearls summoned by [Shells](Shell) from time to time. | [Shell (Mob)](Shell (Mob)) | Mob/Attribute/PearlDamage | **#ff6666** |
| **Duration** | The duration of a status effect applied by a mob. | [Dandelion (Mob)](Dandelion (Mob)), [Mantis](Mantis) | Mob/Attribute/Duration | **#6666ff** |
| Swallows | Super+ [Worms](Worm) are capable of swallowing flowers, sending them [inside the worm](Worm (Area)) where they take immense **Poison** damage and can damage [Worm guts](Worm guts) to deal damage to the Worm. | Super+ [Worm](Worm) | Mob/Attribute/Swallows | #d2eb34 |
| **Armor Debuff** | The reduction in armor applied by a [Mantis](Mantis). | [Mantis](Mantis) | Mob/Attribute/ArmorDebuff | **#666666** |
| **Lifesteal** | The amount of health that a [Leech](Leech) heals from dealing damage. | [Leech](Leech) | Mob/Attribute/Lifesteal | **#ff94c9** |
| **Lightning** | The chain-lightning damage a mob deals through various sources. | [Firefly](Firefly), [Jellyfish](Jellyfish), and [Magic Firefly](Magic Firefly). | Mob/Attribute/Damage/Lightning<br>Mob/Attribute/DamagePerSecond/Lightning | **#36ffe7** |
| Bounces | The maximum amount of chains that a mob's chain-lightning damage has. | [Firefly](Firefly), [Jellyfish](Jellyfish), and [Magic Firefly](Magic Firefly). | Mob/Attribute/Bounces | #d2eb34 |
| Evasion | The chance that a mob dodges Physical Damage dealt to it. | [Fly](Fly) | Mob/Attribute/Evasion | #d2eb34 |
| **Undead Duration** | The duration of the Undead status effect a mob applies to itself when it reaches low health. | [Mummy Beetle](Mummy Beetle), [Pharaoh Beetle](Pharaoh Beetle) | Mob/Attribute/UndeadDuration | **#83b05d** |
| Charges | The amount of charges that a [Nazar Beetle](Nazar Beetle)'s damage resistance effect has. | [Nazar Beetle](Nazar Beetle) | Mob/Attribute/Charges | #d2eb34 |
| Interval | The amount of time before the [Nazar Beetle](Nazar Beetle)'s damage resistance effect reloads. | [Nazar Beetle](Nazar Beetle) | Mob/Attribute/Interval | #d2eb34 |

## List of Petal Attributes

| Name | Function | Affects | Output Path | Color |
| --- | --- | --- | --- | --- |
| Reload | The amount of time before a petal respawns when destroyed. This is an official attribute, but is unused by the game's tooltips. | Many Petals | Petal/Attribute/Reload (unused) | #d2eb34 |
| Number of Copies | The amount of copies a petal consists of. This is an official attribute, but is unused by the game's tooltips. | Many Petals (with Super [Duplicator](Duplicator)) | Petal/Attribute/NumCopies (unused) | #d2eb34 |
| **Health** | The maximum health that a petal can possess. When a petal collides with an entity that deals damage to it, it will lose health depending on how much damage the entity deals. Once it reaches zero, the petal breaks and reloads. | Many Petals | Petal/Attribute/Health<br>Petal/Attribute/Health4 | **#66ff66** |
| **Damage** | The damage that a petal deals upon colliding with other entities. | Many Petals | Petal/Attribute/Damage<br>Petal/Attribute/DamagePerSecond<br>Petal/Attribute/Damage2<br>Petal/Attribute/Damage4 | **#ff6666** |
| **Damage (Lightning)** | The Lightning damage a petal's body deals upon collision with other entities. Does not refer to chain-lightning damage. | [Blueberries](Blueberries), [Mjölnir](Mjölnir), [Laser](Laser) | Petal/Attribute/Damage/Lightning<br>Petal/Attribute/DamagePerSecond/Lightning | **#36ffe7** |
| **Damage Range** | The range of damages that a petal can have. | [Clay](Clay), [Tomato](Tomato), [Domino](Domino) | Petal/Attribute/DamageRange | **#ff6666** |
| **Triangle Bonus Damage** | The amount of damage that all Triangles of the same Rarity increase by, per Triangle. | [Triangle](Triangle) | Petal/Attribute/DamagePlusPerPetal | **#ff6666** |
| **Armor** | Reduces incoming Physical Damage by a flat amount. | [Bone](Bone) | Petal/Attribute/Armor | **#666666** |
| Rotation Speed | The amount of Rotation Speed that a Faster gives. | [Faster](Faster) | Petal/Attribute/Rotation Speed. | #d2eb34 |
| **Heal** | How much of a flower's health a petal heals. | [Dahlia](Dahlia), [Rose](Rose), [Leaf](Leaf), [Starfish](Starfish), [Yucca](Yucca), [Monstera](Monstera), [Totem](Totem), and [Yggdrasil](Yggdrasil). | Petal/Attribute/Heal<br>Petal/Attribute/HealPerSecond<br>Petal/Attribute/HealPerc | **#ff94c9** |
| **Poison** | The poison damage that a petal deals through various means, spread over time per second. | [Iris](Iris), [Pincer](Pincer), [Grapes](Grapes), and [Uranium](Uranium). | Petal/Attribute/Poison<br>Petal/Attribute/PoisonPerSecond | **#ce76db** |
| **Poison Resistance** | Reduces ongoing Poison Damage by a flat amount. | [Lotus](Lotus) | Petal/Attribute/PoisonResistance | **#ce76db** |
| **Flower Health** | The amount of health that the petal adds (or reduces) to the flower. | [Cactus](Cactus), [Soil](Soil), [Cactus](Cactus), and [Sponge](Sponge). | Petal/Attribute/FlowerHealth | **#66ff66** |
| **Duration** | The duration of a petal's status effect applied to other entities. Can also refer to the duration of a petal's general effect. | [Dandelion](Dandelion), [Bur](Bur), [Pincer](Pincer), [Web](Web), [Electric Web](Electric Web), [Stick](Stick), [Magic Stick](Magic Stick), and [Totem](Totem). | Petal/Attribute/Duration<br>Petal/Attribute/Duration2 | **#6666ff** |
| Contents | Determine the type and amount of mobs summoned from a summoning petal. | [Ant Egg](Ant Egg), [Beetle Egg](Beetle Egg). | Petal/Attribute/Contents<br>Petal/Attribute/ContentsNoRarity | #d2eb34 |
| Vision | Dictates how much a flower's Field of View (FoV) is increased or decreased by. | [Antennae](Antennae), [Mecha Antennae](Mecha Antennae) and [Goggles](Goggles). | Petal/Attribute/ExtraVision<br>Petal/Attribute/VisionReduction | #d2eb34 |
| Radius | The size of a [Web](Web) or [Wax](Wax) when dropped on the ground. | Affects [Web](Web) and [Wax](Wax). | Petal/Attribute/Radius | #d2eb34 |
| Max Mob Rarity | The maximum mob rarity that a [Powder](Powder) can encounter before it breaks. | [Mysterious Powder](Mysterious Powder) | Petal/Attribute/MaxMobRarity | #d2eb34 |
| **Damage Reflection** | The damage reflection that a [Salt](Salt) applies against attackers. | [Salt](Salt) | Petal/Attribute/DamageReflection | **#999999** |
| Pickup Range | How far the flower can collect loot from. | [Magnet](Magnet) | Petal/Attribute/PickUpRange | #d2eb34 |
| **Lightning** | The chain-lightning damage a petal deals through various sources. | [Lightning](Lightning), [Battery](Battery), [Magic Eye](Magic Eye) | Petal/Attribute/Lightning<br>Petal/Attribute/LightningPerMana | **#36ffe7** |
| Bounces | The maximum amount of chains that a petal's chain-lightning damage has. | [Lightning](Lightning), [Battery](Battery), [Magic Eye](Magic Eye) | Petal/Attribute/Bounces | #d2eb34 |
| Knockback | The amount of distance an entity is knocked back when hit by [Jelly](Jelly). | [Jelly](Jelly) | Petal/Attribute/Knockback | #d2eb34 |
| **Extra Damage** | The amount of extra damage a petal deals when it meets certain conditions. | [Claw](Claw) | Petal/Attribute/ExtraDamage | **#ff6666** |
| Shield | The amount of shield a flower receives upon consuming a [Shell](Shell). This shield will slowly decay and, upon taking damage, is lost instead of one's health. | [Shell](Shell) | Petal/Attribute/Shield | #d2eb34 |
| **Body Damage** | The amount of body damage the [Cutter](Cutter) gives to the flower. | [Cutter](Cutter) | Petal/Attribute/BodyDamage | **#ff6666** |
| Period | The time, in seconds, of which [Sponge](Sponge) spreads all damage taken over. | [Sponge](Sponge) | Petal/Attribute/Period | #d2eb34 |
| Flower Radius | The amount of size the petal adds to the flower. | [Air](Air), [Soil](Soil) | Petal/Attribute/FlowerRadius | #d2eb34 |
| **Damage Healed** | The amount of petal damage that is converted into healing. | [Fang](Fang) | Petal/Attribute/DamageHealed | **#ff94c9** |
| Attack Range | How much a flower's reach is increased by, increasing the distance a flower's petals extend from in the offensive position. | [Third Eye](Third Eye) | Petal/Attribute/AttackRange | #d2eb34 |
| Spawn | Identical to the Contents attribute, but used by the Mysterious Stick and the Magic Stick. | [Mysterious Stick](Mysterious Stick), [Magic Stick](Magic Stick). | Petal/Attribute/SpawnRarity<br>Petal/Attribute/SpawnNoRarity | #d2eb34 |
| Luck | How much the flower's luck is increased by, which increases [Dice](Dice)'s critical hit chance and the mob difficulty within a certain radius. | [Clover](Clover) | Petal/Attribute/Luck | #d2eb34 |
| Movement Speed | How much the flower's movement speed is increased by, displayed as a percentage. | [Powder](Powder) | Petal/Attribute/MovementSpeed | #d2eb34 |
| **Heal Bonus** | How much the flower's healing bonus to all healing petals is increased by, displayed as a percentage. | [Basil](Basil) | Petal/Attribute/HealBonus | **#ff94c9** |
| Mob Aggro Range Reduction | How much the aggression range of nearby mobs is reduced by, displayed as a percentage. | [Poo](Poo) | Petal/Attribute/MobAggroRange | #d2eb34 |
| Flower Knockback | How much the flower's knockback is increased by. | [Rubber](Rubber) | Petal/Attribute/FlowerKnockback | #d2eb34 |
| **Self Damage** | Damage dealt by the petal to the flower. | [Blood Stinger](Blood Stinger) | Petal/Attribute/SelfDamage | **#ff6666** |
| **Armor Debuff** | The reduction in armor applied by a [Bur](Bur). | [Bur](Bur) | Petal/Attribute/ArmorDebuff | **#666666** |
| **Flower Armor** | The amount of armor given by the petal to the flower. | [Root](Root) | Petal/Attribute/FlowerArmor | **#666666** |
| Flower Evasion | How much the flower's evasion is increased by. | [Talisman of Evasion](Talisman of Evasion) | Petal/Attribute/FlowerEvasion | #d2eb34 |
| Charges | How many times the petal can be used. After all the charges are used up, the petal destroys itself and respawns. | [Battery](Battery) and [Nazar Amulet](Nazar Amulet). | Petal/Attribute/Charges | #d2eb34 |
| Overheal Conversion | The amount of healing that is converted to a shield when the flower is at full health, expressed as a percentage. | [Amulet](Amulet). | Petal/Attribute/OverhealConversion | #d2eb34 |
| Affected By Magnets | Signifies that the petal is affected by [Magnets](Magnet). | Ultra [Compass](Compass) | Petal/Attribute/AffectedByMagnets | #d2eb34 |
| Can Find Squares | Signifies that the petal can locate [Squares](Square (Mob)). | Unique [Compass](Compass) | Petal/Attribute/CanFindSquares | #d2eb34 |
| Collision Damage Resistance | How much incoming collision damage to the flower is reduced by, expressed as a percentage. | [Disc](Disc) | Petal/Attribute/CollisionDamageResistance | #d2eb34 |
| Evasion | The chance for the petal to evade incoming Physical damage, expressed as a percentage. | [Poker Chip](Poker Chip) | Petal/Attribute/Evasion | #d2eb34 |
| **Extra Poison** | The duration of the victim's active Poison damage per second to instantly deal as flat Poison damage. | [Privet Berry](Privet Berry) | Petal/Attribute/ExtraPoison | **#ce76db** |
| Interval | The time in between which a petal can perform a specific action. | [Root](Root), [Glass](Glass) | Petal/Attribute/Interval | #d2eb34 |
| Corrupts flowers around you | Indicates that the petal corrupts flowers around the player. | Unique [Corruption](Corruption) | Petal/Attribute/CorruptsFlowersAround | #d2eb34 |
| Cannot be unequipped while alive | Indicates that the petal cannot be unequipped. | [Corruption](Corruption) | Petal/Attribute/CannotBeUnequipped | #d2eb34 |
| **Mana** | The amount of Mana that the flower gains from the petal. | [Mana Orb](Mana Orb), [Magic Leaf](Magic Leaf) | Petal/Attribute/Mana<br>Petal/Attribute/ManaPerSecond | **#42e3f5** |
| **Max Mana** | The maximum amount of mana the player can hold. | [Mana Orb](Mana Orb), [Magic Leaf](Magic Leaf), and [Magic Cactus](Magic Cactus). | Petal/Attribute/MaxMana<br>Petal/Attribute/BaseMaxMana | **#42e3f5** |
| **Allows finding magic petals** | Indicates that the petal allows finding other magic petals. | [Mana Orb](Mana Orb) | Petal/Attribute/AllowsFindingMagicPetals | **#42e3f5** |
| Damage Absorption | How much damage is reduced, depending on how much mana a flower has. | [Magic Cotton](Magic Cotton) | Petal/Attribute/DamageAbsorptionPerMana | #d2eb34 |
| **Spawn Mana Cost** | Dictates how much mana a flower must use to summon an allied mob. When the flower runs out of mana, the allied mobs despawn. | [Magic Stick](Magic Stick) | Petal/Attribute/SpawnManaCost | **#42e3f5** |
| Extra Drop Chance | The chance to drop an extra petal from a mob, expressed as a percentage. | Legendary [Clover](Clover) | Petal/Attribute/ExtraDropChance | #d2eb34 |
| Reload Modifier | The amount that the flower's petals' reload values are changed by, expressed as a percentage. | [Golden Leaf](Golden Leaf), [Dead Leaf](Dead Leaf) | Petal/Attribute/ReloadPerc<br>Petal/Attribute/ReloadPercInc | #d2eb34 |
| **Locked in Hel Duration** | The duration that the victims of this petal will be trapped in Hel for. | [Dark Mark](Dark Mark) | Petal/Attribute/LockInHel | **#ff3333** |
| Controls | Indicates that this petal is able to control other petals. | [Mecha Antennae](Mecha Antennae) | Petal/Attribute/Controls | #d2eb34 |
| **Broken** | Indicates that the petal cannot be used. | Common–Mythic [Compass](Compass) | Petal/Attribute/Broken | **#ff3333** |
| **Undead** | The amount of time the player can be undead after they reach 0 HP. | [Bandage](Bandage) | Petal/Attribute/UndeadDuration | **#83b05d** |
| **Unrevivable** | The amount of time a player cannot be revived for after a specific event. | [Yggdrasil](Yggdrasil), [Bandage](Bandage) | Petal/Attribute/UnrevivableDuration | **#ff3333** |
| **Body Damage Reduction** | The amount that a flower's Body Damage is reduced by when they are Undead. | [Bandage](Bandage) | Petal/Attribute/BodyDamageReduction | **#ff6666** |
| **Petal consumed upon use** | Indicates that the petal is consumed upon use. | Ultra [Corruption](Corruption), [Blood Sacrifice](Blood Sacrifice) | Petal/Attribute/PetalConsumedWhenUsed | **#ff3333** |
| **Summoned Mob Health** | The health of mobs summoned by summoning petals. | [Beetle Egg](Beetle Egg), [Ant Egg](Ant Egg), [Mysterious Stick](Mysterious Stick), and [Magic Stick](Magic Stick). | Petal/Attribute/MobHealth | **#66ff66** |
| **Summoned Mob Damage** | The damage of mobs summoned by summoning petals. | [Beetle Egg](Beetle Egg), [Ant Egg](Ant Egg), [Mysterious Stick](Mysterious Stick), and [Magic Stick](Magic Stick). | Petal/Attribute/MobDamage | **#ff6666** |
| Limit | The maximum amount of players the [Champion's Crown](Champion's Crown) can give Super Basics to. | [Champion's Crown](Champion's Crown) | Petal/Attribute/Limit | #d2eb34 |
| Missiles | The amount of missiles the petal will shoot. | [Broccoli](Broccoli) | Petal/Attribute/Missiles | #d2eb34 |
| **Missile Health** | The health of the petal's missiles. | [Broccoli](Broccoli) | Petal/Attribute/MissileHealth | **#66ff66** |
| **Missile Damage** | The damage of the petal's missiles. | [Broccoli](Broccoli) | Petal/Attribute/MissileDamage | **#ff6666** |
| Petal Attraction Range | How much a flower's petal attraction is increased by, which allows the flower's petals to attract to mobs further away. | [Lentil](Lentil) | Petal/Attribute/PetalAttractionRange | #d2eb34 |
| **Petal Health Bonus** | Increases the petal health of all petals on the flower. | [Dead Leaf](Dead Leaf) | Petal/Attribute/PetalHealthBonus | **#66ff66** |
| Relic Aura | Makes all nearby flowers affected by Relic. In-game description: Affects flowers around you. | Unique [Mysterious Relic](Mysterious Relic) | Petal/Attribute/RelicAura | #d2eb34 |

## Trivia

- Despite the Petal/Attribute/Reload and Petal/Attribute/NumCopies attributes existing in-game, the output paths for those are not used in any tooltips.
- The Magic Stick used to use the Maintainence Mana Cost attribute, but that has since been removed.
- The [Card](Card) and the [Bean](Bean) declare their own Attributes just for their specific in-game tooltip formatting, those being [damage1] / [damage2]. These attributes are not used by any other entities.
- Many attributes have two output paths for positive and negative values, such as Petal/Attribute/ReloadPerc and Petal/Attribute/ReloadPercInc. Those attributes are used by the [Golden Leaf](Golden Leaf) and [Dead Leaf](Dead Leaf) respectively, and no other entities use them.

| [[V](Template:Game Info)] • [[E](Special:EditPage/Template:Game Info)][Game Info](Florr.io) |  |
| --- | --- |
| Objects | [Flower](Flower) ([Developer Statue](Developer Statue) • [Guests](Guests) • [M28](M28)) • [Map](Map) • [Mobs](Mobs) • [Petals](Petals) • [Portal](Portal) • [Super and Unique Mobs](Super and Unique Mobs) • [World Map](World Map) |
| Modifiers | **Attributes** ([**Armor**](Armor) • [Luck](Luck (attribute)) • [**Mana**](Mana) • [**Poison**](Poison Damage) • [**Psionic Connection**](Psyonic Connection) • [**Undead**](Undead)) • [Level](Level) • [Status Effects](Status Effects) ([Underground](Underground) • [Unrevivable](Unrevivable)) • [XP](Experience) |
| Features | [Multihitting](Multihitting) • [Rarities](Rarity) • [Shortcuts](Shortcuts) • [Squad](Squads) • [Stars](Stars) • [Tutorial](Tutorial) • [Updates](Updates) ([October 23rd Update Sequence](October 23rd Update Sequence)) |
| [Interfaces](Florr.io UI) | [Achievements](Achievements) • [Assembler](Assembler) • [Changelog](Changelog) • [Chat](Chat) ([Tags](Chat/Tags) • [Whisper](Chat/Whispering)) • [Crafting](Crafting) • [Crystal](Crystal) • [Death screen](Death screen) • [Guild](Guilds) • [Inventory](Inventory) • [Minimap](Minimap) • [Mob Gallery](Mob Gallery) • [Oracle](Oracle) • [Plinko](Plinko) • [Shop](Shop) • [Talents](Talents) • [Titan](Titan) • [Title screen](Title screen) • [Trader](Trader) |
| Community | [AFK Farming](AFK Farming) • [Builds](Builds) • [Fantasy Idea](Fantasy Idea) • [Hall of Fame](Talk:Florr.io’s Hall of Fame) • [Mob Diversity](Mob Diversity) • [Notable Guilds In Florr.io](Notable Guilds In Florr.io) • [Shop Log](Shop Log) • [Terminology](Terminology) • [The Coral movement](Community:The Coral Movement) • [Tools](Tools) |
| Technical | [Ban](Ban) • [Bugs and Glitches](Bugs and Glitches) • [Drop Constant](Drop Constant) • ![Folder](https://static.wikia.nocookie.net/official-florrio/images/a/a4/Folder.png/revision/latest/scale-to-width-down/16?cb=20261124125810)[Game files](Game files) • [Mob spawner](Mob spawner) • [Scripts and Hacks](Scripts and Hacks) • [Server Codes](Server Codes) • [Static Florr.io](Static Florr.io) |
