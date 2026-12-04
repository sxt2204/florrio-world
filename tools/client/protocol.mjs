// Version-bound protocol constants. Keep in sync with server/wire/protocol.hpp.
// Evidence: reference/2026-12-04/evidence/client-update/agent-wire-report.md
// Final field meanings: reference/2026-12-04/evidence/client-update/semantic-field-corrections.json
export const buildHash = '367f7f58cf1d58cdab9c5375804f83d84adb471f';
export const client_command = Object.freeze({
  "renderer_state": 9,
  "swap_equipment": 42,
  "craft": 44,
  "select_loadout": 53,
  "equip_from_inventory": 32,
  "assign_secondary": 27,
  "leave_run": 43,
  "unequip_to_inventory": 88,
  "ready": 45,
  "initialize": 17,
  "initialize_reply": 70,
  "buy_talent": 8,
  "client_environment": 28,
  "renderer_scale": 37,
  "select_map": 25,
  "refund_talent": 39,
  "settings": 22,
  "input": 2,
  "nickname": 6,
  "exit_status": 41,
  "fingerprint": 100,
  "continue_after_death": 57,
  "chat": 74,
  "reset_talents": 13,
  "passkey_challenge": 3,
  "passkey_create": 89,
  "passkey_get": 51,
  "world_loaded": 72
});
export const server_command = Object.freeze({
  "identity": 92,
  "profile": 24,
  "notice": 46,
  "pickup_notice": 79,
  "settings": 22,
  "initialize": 70,
  "craft_result": 95,
  "warp_start": 96,
  "warp_end": 14,
  "lightning_arc": 75,
  "hit_flash": 58,
  "combat_number": 99,
  "passkey_challenge": 11,
  "passkey_unknown": 34,
  "passkey_failed": 84
});
export const entity_field = Object.freeze({
  "flower_flags": 15,
  "gaze": 14,
  "talents": 25,
  "equipment": 22,
  "radius": 8,
  "slot_counter": 1,
  "slot_flags": 2,
  "slot_health": 4,
  "slot_recharge": 3,
  "slot_index": 5,
  "position_y": 31,
  "position_x": 29,
  "angle": 32,
  "petal_descriptor": 9,
  "petal_flags": 10,
  "health": 11,
  "shield": 12,
  "health_flags": 13,
  "render_flags": 28,
  "render_layer": 27,
  "projectile_flags": 33,
  "projectile_type": 34,
  "name": 80,
  "name_metadata": 81,
  "monotonic_milliseconds": 85,
  "unix_seconds": 83,
  "mob_descriptor": 57,
  "mob_flags": 58,
  "loot_descriptor": 100,
  "loot_flags": 101,
  "loot_count": 102,
  "portal_color": 99,
  "map_resource": 70,
  "attached_source": 44,
  "petal_owner": 43,
  "mob_state": 35,
  "segment_leader": 87,
  "death_source": 65,
  "view_flags": 63,
  "view_zoom": 61,
  "view_follow": 67,
  "camera_y": 68,
  "camera_x": 62,
  "effect_flags": 50,
  "web_flags": 59
});
export const entity_component = Object.freeze({
  "radius": 2,
  "transform": 7
});
export const entity_header = Object.freeze({
  "xor_mask": 68,
  "full": 1,
  "arriving": 2,
  "skip_component_list": 8,
  "component_bitmask": 64
});
export const tags = Object.freeze({
  "xor_mask": 1,
  "end": 1
});
export const profile = Object.freeze({
  "version": 12,
  "talents": 1,
  "gallery": 2,
  "visited_maps": 6,
  "tag_xor": 1,
  "tag_end": 1
});
export const transport = Object.freeze({
  "world_snapshot": 1,
  "server_reliable": 5,
  "client_reliable": 1,
  "guest_hello": 48,
  "resume_hello": 49,
  "connection_token": 3,
  "disconnect": 0,
  "client_world_receipt": 2,
  "client_reliable_receipt": 4
});
export const codec = Object.freeze({
  "multiplier": 128380,
  "increment": 1365,
  "modulus": 2147483456,
  "client_tx_initial": 3075803586,
  "client_rx_initial": 2753352897,
  "client_permutation_seed": 2108451519,
  "server_permutation_seed": 2430902208,
  "client_rounds_modulus": 11,
  "server_rounds_modulus": 1,
  "body_key_bytes": 5
});
export const client_reserved = Object.freeze([3, 48, 64, 65, 66, 67]);
export const server_reserved = Object.freeze([0, 4, 64]);
export const client_reserved_permutation_order = Object.freeze([3, 66, 64, 65, 67, 48]);
export const server_reserved_permutation_order = Object.freeze([0, 64, 4]);
