// Runs the library on this computer (wrangler dev, throwaway database) and checks every route.
import { spawn } from "node:child_process";
import { mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import assert from "node:assert/strict";
import { crc32 } from "../src/look.js";

const PW = "a-long-test-password", PORT = 8799, U = `http://127.0.0.1:${PORT}`;
export function makeLook(num, name, body = 3000) {
  const pic = Buffer.from("89504e470d0a1a0a00", "hex"), data = Buffer.alloc(body, num);
  const b = Buffer.alloc(64 + pic.length + data.length);
  b.write("E61L"); b[4] = 1; b.writeUInt16LE(num, 6); b.write(name, 8);
  b.writeUInt32LE(b.length, 32);
  b.writeUInt32LE(64, 40); b.writeUInt32LE(pic.length, 44);
  b.writeUInt32LE(64 + pic.length, 48); b.writeUInt32LE(data.length, 52);
  pic.copy(b, 64); data.copy(b, 64 + pic.length);
  b.writeUInt32LE(crc32(b.subarray(64)), 36);
  return b;
}

const dir = mkdtempSync(join(tmpdir(), "looks-"));
const dev = spawn("npx", ["wrangler", "dev", "--port", PORT, "--persist-to", dir, "--var", `ADMIN_PASSWORD:${PW}`, "--show-interactive-dev-session=false"],
  { stdio: ["ignore", "pipe", "pipe"], detached: true, env: { ...process.env, WRANGLER_SEND_METRICS: "false" } });
let log = "";
dev.stdout.on("data", (d) => (log += d)); dev.stderr.on("data", (d) => (log += d));
const go = (m, p, { key, body } = {}) => fetch(U + p, { method: m, body, redirect: "manual", headers: key ? { Authorization: "Bearer " + key } : {} });
try {
  for (let i = 0; ; i++) {
    if (i > 60) throw new Error("did not start\n" + log);
    try { await fetch(U + "/admin"); break; } catch { await new Promise((r) => setTimeout(r, 500)); }
  }
  let r;
  const page = await (await go("GET", "/admin")).text();
  new Function(/<script>([\s\S]*)<\/script>/.exec(page)[1]);              // the page's script parses
  assert.equal((await go("GET", "/")).status, 302);
  assert.equal((await go("GET", "/elsewhere")).status, 404);
  assert.equal((await go("GET", "/admin/looks")).status, 401);
  assert.equal((await go("GET", "/admin/codes", { key: "wrong" })).status, 401);
  assert.equal((await go("POST", "/admin/looks", { body: makeLook(1, "Halo") })).status, 401);

  const a = { key: PW };
  for (const [n, name] of [[23, "Headshot badge"], [1, "Halo"]]) assert.equal((await go("POST", "/admin/looks", { ...a, body: makeLook(n, name) })).status, 200);
  const hurt = makeLook(5, "Broken"); hurt[500] ^= 1;
  assert.match((await (await go("POST", "/admin/looks", { ...a, body: hurt })).json()).error, /damaged/);
  assert.match((await (await go("POST", "/admin/looks", { ...a, body: makeLook(5, "Cut").subarray(0, 900) })).json()).error, /cut short/);
  assert.equal((await go("POST", "/admin/looks", { ...a, body: "hello" })).status, 400);

  const { code } = await (await go("POST", "/admin/codes", { ...a, body: JSON.stringify({ label: "Test <b>" }) })).json();
  assert.match(code, /^[A-HJKMNP-Z2-9]{4}-[A-HJKMNP-Z2-9]{4}-[A-HJKMNP-Z2-9]{4}$/);
  assert.equal((await go("GET", "/api/looks")).status, 401);
  assert.equal((await go("GET", "/api/looks", { key: "AAAA-AAAA-AAAA" })).status, 401);
  assert.equal((await go("GET", "/api/looks", { key: PW })).status, 401);
  assert.equal((await go("OPTIONS", "/api/looks")).status, 204);
  r = await go("GET", "/api/looks", { key: code.toLowerCase().replaceAll("-", " ") });   // typed loosely
  assert.equal(r.headers.get("access-control-allow-origin"), "*");
  assert.deepEqual((await r.json()).looks.map((l) => l.num), [1, 23]);
  assert.deepEqual(Buffer.from(await (await go("GET", "/api/looks/23", { key: code })).arrayBuffer()), makeLook(23, "Headshot badge"));
  assert.equal((await go("GET", "/api/looks/23/pic", { key: code })).headers.get("content-type"), "image/png");
  assert.equal((await go("GET", "/api/looks/23")).status, 401);
  assert.equal((await go("GET", "/api/looks/99", { key: code })).status, 404);
  assert.ok((await (await go("GET", "/admin/codes", a)).json())[0].used);

  await go("PATCH", "/admin/looks/1", { ...a, body: '{"live":false}' });
  assert.deepEqual((await (await go("GET", "/api/looks", { key: code })).json()).looks.map((l) => l.num), [23]);
  assert.equal((await go("GET", "/api/looks/1", { key: code })).status, 404);
  await go("POST", "/admin/looks", { ...a, body: makeLook(1, "Halo 2") });                // replacing keeps it hidden
  assert.deepEqual((await (await go("GET", "/admin/looks", a)).json()).map((l) => [l.num, l.name, l.live]), [[1, "Halo 2", 0], [23, "Headshot badge", 1]]);
  await go("PATCH", "/admin/codes/" + code, { ...a, body: '{"active":false}' });
  assert.equal((await go("GET", "/api/looks/23", { key: code })).status, 403);
  await go("DELETE", "/admin/looks/23", a);
  await go("DELETE", "/admin/codes/" + code, a);
  assert.equal((await go("GET", "/api/looks", { key: code })).status, 401);
  assert.equal((await (await go("GET", "/admin/looks", a)).json()).length, 1);
  assert.equal((await go("POST", "/admin/looks", { ...a, body: makeLook(77, "Big", 1_800_000) })).status, 200);
  console.log("library: all checks passed");
} finally {
  try { process.kill(-dev.pid); } catch {}
  rmSync(dir, { recursive: true, force: true });
}
