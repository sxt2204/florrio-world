# Hel Plinko

The implementation uses the original `52618cae` Plinko panel, request writer and result animation. The native facts and function identities are recorded in [plinko-52618cae.json](plinko-52618cae.json), with executable observations in [plinko-runtime-52618cae.json](plinko-runtime-52618cae.json). Gameplay rules follow the current local English wiki [Plinko](../../reference/wiki/en/areas/Plinko.md), retrieved December 1, 2026.

One accepted request spends one unequipped Chip of the requested rarity. Common through Super are accepted; Eternal and Unique are rejected. The server draws a uniform 16-bit path once at transaction settlement. Its popcount selects one of the original seventeen buckets:

```text
500 20 5 3 2 0 1 1 1 1 1 0 2 3 5 20 500
```

The payout has the stake's rarity and includes the returned stake for a 1× result. Across all 65,536 paths, the multiplier counts match the wiki: `0:8736, 1:51766, 2:3640, 3:1120, 5:240, 20:32, 500:2`. Settlement is constant time and independent of the client animation. Native Auto submits ordinary repeated requests.

Client command `12` carries `roll varuint, descriptor`. Server command `61` carries `roll varuint, optional raw LE16 path, ten payout varuints`. The optional path uses bit zero of its preceding presence byte. A rejection omits the path and sends ten zero payouts so the native pending roll resolves.

The result precedes the authoritative profile. Original `f1221` withholds each received payout until its pending animation lands, so the ten fields must contain winnings. Sending inventory balances in those fields would hide the player's existing inventory. The runtime probe executes four concurrent native requests, feeds jackpot/Super/loss/rejection results and intervening C++ profiles into the unchanged original consumers, and checks the available Chip count after every update.

Authority requires the current logical document to belong to Hel with no pending map transfer. Hel's native home tabs are supported. Each SQLite transaction verifies the free stake, updates the balance and profile version, and caches its path/payout receipt under `connection_token:reliable_sequence`. Retransmission does not spend or redraw; a fresh document can reset its native roll ID and sequence without replaying an older bet. Invalid rarities, forged descriptors, equipped stakes and uint32 overflow are rejected atomically.

Validation covers exhaustive path distribution, parser boundaries, original-client sender/result/profile compatibility, replay and conflicting reuse, concurrent writers competing for one Chip, rollback, reliable Auto batches, map authority and document replacement. The separate probe extends only Wasm exports and does not run the browser canvas or full landing animation. The wiki's first-jackpot achievement awaits an achievement storage/projection implementation; no custom UI is added.
