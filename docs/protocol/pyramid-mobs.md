# Pyramid Mob Calibration

The implementation uses the original client catalogue for health, damage, armor,
Nazar charges and Undead duration; the checked Pyramid recording for movement
and lifecycle measurements; then the current English Wiki and Chinese Wiki.
The recording is `data/local/recording/Pyramid/events.ndjson`, SHA-256
`3642c8b962843a59c0c141497da28d40f66fbe1087de08687011a408ec9a3a51`,
recorded client build `f7110071a60f81ca27e12ce7fd823fc74b22eb96`.

`tools/recording/audit/pyramid_mobs.py` reproduces the committed
`evidence/pyramid-mob-audit.json`. It uses the selected physical connection
`page:40411.66`, explicit position fields and monotonic server timestamps.
The checked candidate decoder accepts 11,154 world frames and 48,304 selected
records; 656 parse stops remain explicit incomplete coverage. Visibility
reintroductions are not treated as births, deletion is not automatically death,
and the handle census is not a count of independent natural spawns.

```sh
python3 tools/recording/audit/pyramid_mobs.py \
  --cache /tmp/pyramid-mobs-cache.pkl \
  --output docs/protocol/evidence/pyramid-mob-audit.json
```

## Measurements and Runtime Choices

| Behavior | Evidence | Runtime |
| --- | --- | --- |
| Chase | Repeated stable Mummy, Nazar and Super Pharaoh motion converges to 350 world units/s. High-tier Mummies are often slowed or pushed. | 350 units/s for all three beetles; ordinary status and contact forces remain effective. |
| Turning | Angular plateaus are 1.4 rad/s in idle and chase, including near-zero passive translation. | 1.4 rad/s cap; inertia response 8/s and cosine turn-speed envelope are local fits, not recovered formulas. |
| Passive movement | Healthy uninterrupted pulses peak around 119-121 units/s; repeated Mummy/Nazar periods cluster around 3.13 s. | 125-unit drive, squared cosine power2, one per-entity period uniformly sampled from3.1-3.3 s and independent uniform headings. Waveform, response, distribution and phase are explicit reconstruction fits. |
| Natural alert | Healthy 0-to-1 crossings are usually 800-947 units for Common Mummy radius40, 970-1138 for Unusual radius48; illumination, flower aggro talents and omitted players censor these observations. | Local radius fit `500 + 10*bodyRadius`, subject to the Pyramid illumination gate. It is not an official or uniquely recovered constant. |
| Nazar | Original catalogue gives3 charges through Ultra,15 at Super+, interval1 s. English Wiki states98% mitigation, neutral below Ultra, sight aggression at Ultra+ and retaining a target until death. | Existing mitigation and serial recharge remain; this pass supplies recorded movement and illumination-gated new acquisition. The recording cannot establish the recharge algorithm or unobserved Ultra+ sight threshold. |
| Mummy Undead | Original catalogue gives1..10 s. Continuous transitions to HP0 give Common38 samples median0.953 s, Unusual28/1.916 s, Rare16/3.039 s, Epic12/4.060 s, Legendary54/5.026 s, Mythic78/5.992 s, Ultra2/6.901 and7.174 s. | Fatal damage once per life locks HP at1 for the catalogue duration. Slows, knockback and poison payloads still apply. Resisted damage counts toward rewards without generating Fang/lifesteal healing. The timer is never restarted by another hit. |
| Pharaoh Undead | The original client catalogue exports `undead_duration` for Pharaoh too; English Mummy trivia confirms the characteristic. No fatal Pharaoh transition occurs in the selected recording. | Same fatal-damage mechanism and catalogue duration,8 s for Super. |
| Pharaoh summons |56 first underground Mythic observations have HP1 and effect28;29 observed deaths occur5.877-6.204 s later, median6.049 s.54 surface observations have median0.463 s delay, with visibility gaps in the high tail. Adjacent observed births alternate roughly0.9/1.1 s; Chinese Wiki states1 s. | One Mummy every1 s, two tiers lower, already Undead at1HP, underground for0.5 s, then free to chase. No invented independent cap; lifespan naturally bounds the population. |
| Summon placement |52 temporally matched births lie151-1774 units from the radius520 Super Pharaoh. | Uniform-area disk radius1800 with at most4 terrain attempts. Outer bound and RNG law remain local fits. Underground births may overlap bodies, then normal separation applies after surfacing. |
| Tomb | Stationary tracks; the first health0 record sets `render_flags=5` while `mob_flags` remains0. The native Tomb renderer uses render flag bit0 to open the lid; bit2 delays its fade by3 s. The largest uncensored death-to-delete intervals cluster4.05-4.09 s. | Settle rewards once, immediately project the open-lid/delayed-fade flags, retain HP0 collisionless shell for4 s, then erase. Shell cannot absorb projectiles or be healed. |
| Tomb release | Same-frame center births pair Unusual1804438->Mummy1606706, Common3279710->2951278, Mythic3998256->6326108 and Ultra5046636->3312469, always the same rarity. | One25% Mummy roll per opening. Same rarity is measured and agrees with current English Wiki;25% is an explicit local probability because visibility censoring prevents a reliable population estimate. No Pharaoh release is established by the higher-priority English Wiki or the recording. |
| Darkness | English Pyramid page states mobs only aggro while illuminated and unilluminated drops vanish. | New sight and provocation acquisition require illumination. Existing locks retain each mob's normal memory rules; Nazar retains its target until death. XP, gallery credit and loot share the same illumination requirement; none are granted in darkness. |

The native effect byte uses Undead bit16 together with its rendering bit4,
yielding20, or28 while underground. Bit4 alone also occurs on ordinary slowed
mobs and must not be classified as Undead. HP1 quantizes to byte3 for Common
Mummy's70 maximum HP and byte1 at higher rarities. The server reuses the original
Undead, underground, health and angle fields; it adds no client drawing.

### Tomb Opening Witness

In connection `page:40411.66`, epoch1, Mythic Tomb handle4195032 is still closed
at tick200656, sequence268940, logical offset579 (`health=21`,
`render_flags=0`). At tick200661, sequence268973, offset501, it has
`health=0`, `render_flags=5`, `mob_flags=0`, `mob_state=0`; the server clock
advances from9908.401367 to9908.641349 s. Ultra Tomb handle5046636 independently
transitions from HP9/flags0 at tick203021, sequence282352, offset406 to
HP0/flags5 at tick203026, sequence282365, offset470. Reproduce these records
with `tools/recording/audit/pyramid_mobs.py` and the checked recording
specification; the events identity is given above.

In `reference/52618cae/client.wasm` (SHA-256
`049ab99c570f9209b7b4ebfdd3f772c05751bebf1ab0fb78618e40c376262f42`),
the ID79 renderer `f7657` reads style offset13 and chooses the open-lid path
when bit0 is set. Its common style animator `f2549` subtracts3000 ms from
the disappearance clock when bit2 is set, then applies the normal150 ms fade.
HP0 alone does not choose the open-lid path.

## Source Boundaries

Current source pages:

- `reference/wiki/en/mobs/Beetle_-_Mummy.md`
- `reference/wiki/en/mobs/Beetle_-_Nazar.md`
- `reference/wiki/en/mobs/Beetle_-_Pharaoh.md`
- `reference/wiki/en/petals/Tomb.md` (the scrape category is misleading; ID79 is a mob)
- `reference/wiki/en/areas/Pyramid.md`
- `reference/wiki/zh/mobs/甲虫（法老）.md`
- `reference/wiki/zh/mobs/甲虫（木乃伊）.md`
- `reference/wiki/zh/mobs/棺材.md`

The historical constant7-second Mummy duration is excluded. The Chinese Tomb
two-tier-lower changelog conflicts with current English and with same-rarity
births in this recording, so it is excluded. The English description that
Pharaoh offspring start Undead only on first damage conflicts with observed
HP1/effect28 underground births and their fixed six-second observed lives;
the reconstruction follows the direct recording for wild Pharaoh offspring.
Friendly Pharaoh's Crown summons retain their independently implemented rules.

The tests cover lethal immunity and expiry across every catalogue Mummy rarity,
Pharaoh summon cadence/placement/emergence/lifespan, native effect fields,
Tomb reward idempotence/shell/projectile exclusion and immediate/native-baseline
lid flags, Nazar neutrality/retention,
and dark-versus-illuminated acquisition. These validate the reconstruction,
not the unresolved official RNG and alert-radius formulas.
