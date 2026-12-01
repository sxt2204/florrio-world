---
title: "Drop Constant"
category: mechanics
source_wiki: en
source_url: "https://official-florrio.fandom.com/wiki/Drop_Constant"
page_id: 8818
source_bytes: 9883
last_edited: "2026-11-24T22:24:30Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
---
**Drop Constant** (called baseChance on game files) is a mathematical loot table generation algorithm that is used to determine petal drop chances when a mob is defeated. It relies on a continuous probability distribution that's modulated by three variables, which are global drop rate modifier, static geometric thresholds and mob-specific density constants. This algorithm outputs a 9x7 stochastic matrix where each row represents a mob rarity, each column represents a drop rarity and the sum of probabilities for any given row, that equals exactly 100%.

## Description

Drop Constant (set as n) is a slider where it decides how common the mob should drop the petal. This value is different per mob drop. The variable "n" can be between 0 and 1. If n is equal to 1.0, it is the highest value where it has standard chances for drop and if n is less than 1.0, then it gets nerfed. Chances for obtaining rarer petals drops drastically. The less value, the harder it is to obtain good loots.

## Formula

NOTE: The formula below is slightly incorrect. `Module._Util_CalculateDropChance(0.5,6,5)` = 0.8919. This formula (and the attached Python script) both output 0.8947. Each mob rarity is assigned a power weight, where it is denoted as W M {\displaystyle W_{M}} ![{\displaystyle W_{M}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/6b140c12b37dc8c6058edb42b2e83d57fd37fd44). This algorithm computes an inverse-proportional exponent α α M {\displaystyle \alpha _{M}} ![{\displaystyle \alpha _{M}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/f3c8f7e89b5237593c7a80c1c1abcf123b2b00c6). This formula is α α M = 300000 W M {\displaystyle \alpha _{M}={\frac {300000}{W_{M}}}} ![{\displaystyle \alpha _{M}={\frac {300000}{W_{M}}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/f971be7c3d2a6df5c935ed34b8b35d88e844b1f5). As W M {\displaystyle W_{M}} ![{\displaystyle W_{M}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/6b140c12b37dc8c6058edb42b2e83d57fd37fd44) decreases (meaning higher rarities), α α M {\displaystyle \alpha _{M}} ![{\displaystyle \alpha _{M}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/f3c8f7e89b5237593c7a80c1c1abcf123b2b00c6) grows exponentially. This goes to the final probability bounds toward the upper ceiling of 1.0.

![An image explanation of the drop constant by EvilCrane62](https://static.wikia.nocookie.net/official-florrio/images/d/d5/Drop_Constant_EvilCrane.png/revision/latest/scale-to-width-down/180?cb=20260826070150) An image explanation of the drop constant by EvilCrane62

As for the drop constant formula, it is a linear modifier blending where the system samples a static lower boundary ( S D {\displaystyle S_D} ![{\displaystyle S_{D}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/a5c9933ecdf3f282069d50558053184e38fa57ee)) and an upper boundary ( E D {\displaystyle E_D} ![{\displaystyle E_{D}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/4e6e595025913ceba10db719b083f6120330a2ef)) from the cumulative distribution array. A global parameter n ∈ ∈ [ 0 , 1 ] {\displaystyle n\in [0,1]} ![{\displaystyle n\in [0,1]}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/74fce89ce16edb4e6f53639e3601917f0ad73f3e) acts as a linear interpolation slider between a compressed distribution (n=0) and the standard base distribution (n=1). This formula is B s t a r t = n ∗ ∗ S D + ( 1 − − n ) {\displaystyle B_{start}=n*S_{D}+(1-n)} ![{\displaystyle B_{start}=n*S_{D}+(1-n)}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/2eba7e1374cc1d29dbf97a5fc50af58ec8af2dc3) and B e n d = n ∗ ∗ E D + ( 1 − − n ) {\displaystyle B_{end}=n*E_{D}+(1-n)} ![{\displaystyle B_{end}=n*E_{D}+(1-n)}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/128be897300a55837a299c16b6dca05d90413e64) respectively. The variable "n" is the drop constant. The drop constant (n) acts as a right-side compression wall. It forces all drop windows to slide towards the maximum value (which is 1.0). The lower n creates a "dead zone" starting from 0.0. If n = 0.5, the first half of the entire reward bar becomes empty and all drop brackets are squeezed into the remaining half space on the far right, and if the n = 0, the empty zone fills the entire bar, so that every single boundary becomes exactly 1.0, completely erasing the gaps required to obtain higher rarity drops. Now the final probability for a specific slot is the delta between the upper and lower blended bounds raised to the power of the scaling exponent, which the formula is P ( M , D ) = ( B e n d ) α α M − − ( B s t a r t ) α α M {\displaystyle P(M,D)=(B_{end})^{\alpha _{M}}-(B_{start})^{\alpha _{M}}} ![{\displaystyle P(M,D)=(B_{end})^{\alpha _{M}}-(B_{start})^{\alpha _{M}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/514e8648aefcfd79b77f36bc384aa09d1926bce8). The exponent α dictates how heavily the boundaries flex based on the mob's rarity. The small α (weak power) means that the ending point drifts to the left (meaning less loot) while a big α (strong power) does the opposite. The drops array consists of 8 fixed float thrseholds bounding the 7 drop rarities. The values approach 1.0 at a highly accelerated rate. The threshold values are:

- Common: 0.0000000000000000
- Unusual: 0.8589559816476924
- Rare: 0.9963889387113232
- Epic: 0.9998247626379139
- Legendary: 0.9999965538342435
- Mythic: 0.9999999896581699
- Ultra: 0.9999999999656417
- Super: 1.0000000000000000

The Bstart and Bend values come from boundaries that are a cascading chain of thresholds built. Every rarity tier "sits" on top of the previous one. The end point of one rarity is the exact starting point of the next rarity up. This nested structure ensures there are no empty spaces or overlapping gaps between drops. Now for the mob population array, the mobs array defines the inverse density weight W M {\displaystyle W_{M}} ![{\displaystyle W_{M}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/6b140c12b37dc8c6058edb42b2e83d57fd37fd44) for each of the 9 mob rarities. Lower numbers mean higher rarity mobs, therefore inflating the exponent α α M {\displaystyle \alpha _{M}} ![{\displaystyle \alpha _{M}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/f3c8f7e89b5237593c7a80c1c1abcf123b2b00c6):

- Common: 60,000, resulting in 5.0 exponent
- Unusual: 15,000, resulting in 20 exponent
- Rare: 1,500, resulting in 200 exponent
- Epic: 100, resulting in 3,000 exponent
- Legendary: 5, resulting in 60,000 exponent
- Mythic: 1/10, resulting in 3,000,000 exponent
- Ultra: 1/1,500, resulting in 450,000,000 exponent
- Super: 1/400,000, resulting in 120,000,000,000 exponent
- The 1/1,000,000 weight amount results in 300,000,000,000 exponent. This is likely reserved for custom rarities, as Eternal or Unique uses the Super weight, although Unique rarities drop 10 times more.

So the architectural logic and constraints are: selecting mob tier & drop tier -> fetching thresholds & weights -> applying global slider "n" -> exponential scaling -> calculating delta (end - start). Using stochastic normalization, the algorithm samples continuous mathematical intervals across adjacent slices. Because of this, the upper boundary of drop D is the exact lower boundary of drop D+1. Summing a mob row results in: ∑ ∑ P ( M ) = ( B 1 α α − − B 0 α α ) + ( B 2 α α − − B 1 α α ) + . . . ( B e n d α α − − B l a s t α α ) = 1.0 {\displaystyle \sum P(M)=(B_{1}^{\alpha }-B_{0}^{\alpha })+(B_{2}^{\alpha }-B_{1}^{\alpha })+...(B_{end}^{\alpha }-B_{last}^{\alpha })=1.0} ![{\displaystyle \sum P(M)=(B_{1}^{\alpha }-B_{0}^{\alpha })+(B_{2}^{\alpha }-B_{1}^{\alpha })+...(B_{end}^{\alpha }-B_{last}^{\alpha })=1.0}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/7ad091792f14c1b424b484ba0cf9e4d0ea828fd1). These intermediate terms now cancel out perfectly, guaranteeing a clean 100% probability allocation across the row without any rounding gaps. No matter what value you choose for the drop constant and no matter how high the mob power (α) scales, the total sum of all drop chances for a mob will always equal exactly 1.0 (100%). This is because the algorithm tracks the drop rates as a series of conecting segments. Summing up the probability blocks across a row makes the intermediate equations form a telescoping series. The positive value index 1 cancels out the negative one, then the positive value index 2 cancels out the negative one, so on. This then levaes only the absolute boundaries of the system. Because the absolute baseline boundary for Common is always calculated as 0, and the absolute ceiling for Super is alays calculated as 1. This layout ensures that the game never makes mob drops multiple items simultaneously or bypass the 100% cap.

## Using

One can use this Python code listed below:

**Click "Expand" to view code**

```
import math

RARITY_COUNT = 9
def loot_table_gen(n):
    """
    Generate a drop probability table
    :param n: float，Value range [0, 1], used to adjust the overall drop rate
    :return: list of list，A 2-dimensional array with 9 rows and 7 columns, where the sum of the probabilities in each row is 1
    """
    # Parameter Validation
    if not isinstance(n, (int, float)) or n < 0 or n > 1:
        raise ValueError("The parameter n must be a number between [0,1].")

    drops = [
        0,
        0.8589559816476924,
        0.9963889387113232,
        0.9998247626379139,
        0.9999965538342435,
        0.9999999896581699,
        0.9999999999656417,
        1,
    ]

    mobs = [
        60000,
        15000,
        1500,
        100,
        5,
        0.1,
        0.0006666666666667,
        0.0000025,
        0.000001
    ]

    # Create a 9x7 table and initialize it to 0.0
    table = [[0.0] * 7 for _ in range(RARITY_COUNT)]

    for mob in range(RARITY_COUNT):
        cap = max(1, mob)
        for drop in range(cap + 1):
            if drop > 6:
                break
            start = drops[drop]
            end = 1 if drop == cap else drops[drop + 1]
            exponent = 300000.0 / mobs[mob]
            base1 = n * start + (1 - n)
            base2 = n * end + (1 - n)
            pow_term1 = base1 ** exponent
            pow_term2 = base2 ** exponent
            table[mob][drop] = pow_term2 - pow_term1

    return table

# Sample Test Call

if __name__ == '__main__':
    try:
        drop_constant = float(input("Type a number from 0 to 1 and press Enter: "))
        result = loot_table_gen(drop_constant)

        for i, row in enumerate(result):
            print(f"mob{i}: {[round(x, 6) for x in row]}")

        print("\n" + "="*40)
        input("Press any key to continue...")

    except ValueError as e:
        if "between" in str(e):
            print(f"ERROR: {e}")
        else:
            print("ERROR: Value selected is not a number!")

```

It'll generate an output of a matrix table where it contains the drop rates based on the drop constant. The rows are the mob rarities while the columns are the drop rarities. When executing the command, you'll be asked to choose what value (n) to choose. It must be between 0 and 1 and a number. **Disclaimer:** Since drop rates are rounded, this script generates drop rates that are pure (non-rounded). As of now, to round, change the `round(x, 6)` with `round(x, 3)`. There is also a template called LootTable, where it works just like the Python code, except that the module it uses is made in Lua and can be used to generate a drop table with the specified drop constant. There used to be a DevTools command in florr.io called "florrio.utils.calculateDropChance" where you pasted it and provided a number and it resulted in a raw chance number. This command no longer exists as of now but a similar command called "Module._Util_CalculateDropChance" does the same. The syntax is: Module._Util_CalculateDropChance(n, r1, r2) where "n" is baseChance (drop constant), "r1" is mob rarity index and "r2" is petal rarity index. Using the command `Module._Util_CalculateDropChance(0.5,6,5)` outputs in 0.891939221258315 (~89.2%).

| [[V](Template:Game Info)] • [[E](Special:EditPage/Template:Game Info)][Game Info](Florr.io) |  |
| --- | --- |
| Objects | [Flower](Flower) ([Developer Statue](Developer Statue) • [Guests](Guests) • [M28](M28)) • [Map](Map) • [Mobs](Mobs) • [Petals](Petals) • [Portal](Portal) • [Super and Unique Mobs](Super and Unique Mobs) • [World Map](World Map) |
| Modifiers | [Attributes](Attributes) ([**Armor**](Armor) • [Luck](Luck (attribute)) • [**Mana**](Mana) • [**Poison**](Poison Damage) • [**Psionic Connection**](Psyonic Connection) • [**Undead**](Undead)) • [Level](Level) • [Status Effects](Status Effects) ([Underground](Underground) • [Unrevivable](Unrevivable)) • [XP](Experience) |
| Features | [Multihitting](Multihitting) • [Rarities](Rarity) • [Shortcuts](Shortcuts) • [Squad](Squads) • [Stars](Stars) • [Tutorial](Tutorial) • [Updates](Updates) ([October 23rd Update Sequence](October 23rd Update Sequence)) |
| [Interfaces](Florr.io UI) | [Achievements](Achievements) • [Assembler](Assembler) • [Changelog](Changelog) • [Chat](Chat) ([Tags](Chat/Tags) • [Whisper](Chat/Whispering)) • [Crafting](Crafting) • [Crystal](Crystal) • [Death screen](Death screen) • [Guild](Guilds) • [Inventory](Inventory) • [Minimap](Minimap) • [Mob Gallery](Mob Gallery) • [Oracle](Oracle) • [Plinko](Plinko) • [Shop](Shop) • [Talents](Talents) • [Titan](Titan) • [Title screen](Title screen) • [Trader](Trader) |
| Community | [AFK Farming](AFK Farming) • [Builds](Builds) • [Fantasy Idea](Fantasy Idea) • [Hall of Fame](Talk:Florr.io’s Hall of Fame) • [Mob Diversity](Mob Diversity) • [Notable Guilds In Florr.io](Notable Guilds In Florr.io) • [Shop Log](Shop Log) • [Terminology](Terminology) • [The Coral movement](Community:The Coral Movement) • [Tools](Tools) |
| Technical | [Ban](Ban) • [Bugs and Glitches](Bugs and Glitches) • **Drop Constant** • ![Folder](https://static.wikia.nocookie.net/official-florrio/images/a/a4/Folder.png/revision/latest/scale-to-width-down/16?cb=20261124125810)[Game files](Game files) • [Mob spawner](Mob spawner) • [Scripts and Hacks](Scripts and Hacks) • [Server Codes](Server Codes) • [Static Florr.io](Static Florr.io) |
