// The 64-byte start of a look file (.e61look), little-endian. The same layout is in cyd/src/looks.h.
//   0 "E61L"   4 version   5 flags   6 number u16   8 name[24]   32 file size u32
//   36 CRC-32 of everything after byte 64   40 picture offset, length   48 data offset, length
const MAX = 1_900_000; // a database row holds 2 MB
const TABLE = new Uint32Array(256).map((_, i) => {
  for (let k = 0; k < 8; k++) i = i & 1 ? (i >>> 1) ^ 0xedb88320 : i >>> 1;
  return i;
});
export function crc32(b) {
  let c = ~0;
  for (let i = 0; i < b.length; i++) c = TABLE[(c ^ b[i]) & 255] ^ (c >>> 8);
  return ~c >>> 0;
}

export function readLook(b) {
  const bad = (error) => ({ error });
  if (b.length < 65 || String.fromCharCode(...b.subarray(0, 4)) !== "E61L") return bad("This isn't a look file (.e61look).");
  if (b.length > MAX) return bad("This look file is too big.");
  const v = new DataView(b.buffer, b.byteOffset, b.length);
  if (b[4] !== 1) return bad("This look file is a newer kind than the library knows.");
  const num = v.getUint16(6, true), end = b.subarray(8, 32).indexOf(0);
  const name = new TextDecoder().decode(b.subarray(8, end < 0 ? 32 : 8 + end)).trim();
  const [po, pl, dO, dl] = [40, 44, 48, 52].map((o) => v.getUint32(o, true));
  if (!num || !name) return bad("This look file has no number or name.");
  if (v.getUint32(32, true) !== b.length || po < 64 || po + pl > b.length || dO < 64 || dO + dl > b.length || !dl)
    return bad("This look file is cut short. Copy it again.");
  const crc = crc32(b.subarray(64));
  if (crc !== v.getUint32(36, true)) return bad("This look file is damaged. Copy it again.");
  return { num, name, crc, pic: pl ? b.slice(po, po + pl) : null };
}
