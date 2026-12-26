// Makes a look file: node make-look.mjs <number> "<name>" <picture.png|jpg> <drawing.bin> <out.e61look>
// Look files hold artwork that is only for customers, so never commit them: this repository is public.
import { readFileSync, writeFileSync } from "node:fs";
import { crc32, readLook } from "./src/look.js";

const [num, name, picture, drawing, out] = process.argv.slice(2);
if (!out) { console.error('node make-look.mjs <number> "<name>" <picture> <drawing.bin> <out.e61look>'); process.exit(1); }
const pic = readFileSync(picture), data = readFileSync(drawing);
if (data.toString("latin1", 0, 4) !== "LKS1") { console.error("The drawing file isn't a converted look."); process.exit(1); }
const dataAt = 64 + Math.ceil(pic.length / 4) * 4, b = Buffer.alloc(dataAt + data.length);
b.write("E61L", 0, "latin1");
b[4] = 1;
b.writeUInt16LE(+num, 6);
b.write(name.slice(0, 23), 8, "latin1");
b.writeUInt32LE(b.length, 32);
[64, pic.length, dataAt, data.length].forEach((v, i) => b.writeUInt32LE(v, 40 + 4 * i));
pic.copy(b, 64);
data.copy(b, dataAt);
b.writeUInt32LE(crc32(b.subarray(64)), 36);
const { error } = readLook(b);
if (error) { console.error(error); process.exit(1); }
writeFileSync(out, b);
console.log(`${out}: ${num} ${name}, ${Math.ceil(b.length / 1024)} KB`);
