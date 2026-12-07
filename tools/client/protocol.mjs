// Semantic facade shared by probes, adapters and browser verification tools.
// Version facts live only in protocol/builds/*.json; data/client.json selects one.
import { currentSpec } from '../protocol/spec.mjs';

export const specification = currentSpec;
export const buildHash = currentSpec.buildHash;
export const client_command = currentSpec.clientCommands;
export const server_command = currentSpec.serverCommands;
export const entity_field = Object.freeze(Object.fromEntries(
  Object.entries(currentSpec.entityFields).map(([name, field]) => [name, field.id]),
));
export const entity_component = currentSpec.entityComponents;
export const entity_header = currentSpec.entityHeader;
export const tags = currentSpec.tags;
export const profile = currentSpec.profile;
export const transport = currentSpec.transport;
export const codec = currentSpec.codec;
export const fullGeometry = currentSpec.fullGeometry;
export const fixedInteger = currentSpec.fixedInteger;
export const encodeFixedU32 = value => ((value << fixedInteger.u32DecodeRotateRight) |
  (value >>> ((32 - fixedInteger.u32DecodeRotateRight) % 32))) >>> 0;
export const decodeFixedU32 = value => ((value >>> fixedInteger.u32DecodeRotateRight) |
  (value << ((32 - fixedInteger.u32DecodeRotateRight) % 32))) >>> 0;
export const reliablePayloadKey = Object.freeze(Array.from(Buffer.from(currentSpec.reliableKeyHex, 'hex')));
export const { client_reserved, server_reserved,
  client_reserved_permutation_order, server_reserved_permutation_order } = currentSpec.reserved;
