// Online library of screen looks for the E61 shot timer.
//
//   customers   GET  /api/looks            list            Authorization: Bearer <customer code>
//               GET  /api/looks/<n>        the look file
//               GET  /api/looks/<n>/pic    its picture
//   you         everything under /admin    Authorization: Bearer <ADMIN_PASSWORD>
//
// The timer's own web page calls this from the customer's browser, so the
// timer never needs to make a secure connection itself.
import ADMIN_PAGE from "./admin.js";
import { readLook } from "./look.js";

const TABLES = [
  `CREATE TABLE IF NOT EXISTS looks (num INTEGER PRIMARY KEY, name TEXT NOT NULL, size INTEGER NOT NULL,
     crc INTEGER NOT NULL, live INTEGER NOT NULL DEFAULT 1, updated TEXT NOT NULL, pic BLOB, data BLOB NOT NULL)`,
  `CREATE TABLE IF NOT EXISTS codes (code TEXT PRIMARY KEY, label TEXT NOT NULL, active INTEGER NOT NULL DEFAULT 1,
     created TEXT NOT NULL, used TEXT)`,
];
let ready = false;
async function tables(db) {
  if (ready) return;
  await db.batch(TABLES.map((t) => db.prepare(t)));
  ready = true;
}

// any page may ask, because every timer has its own address; the code is what lets it in
const CORS = {
  "Access-Control-Allow-Origin": "*",
  "Access-Control-Allow-Headers": "Authorization",
  "Access-Control-Allow-Methods": "GET, OPTIONS",
  "Access-Control-Max-Age": "86400",
};
const json = (o, status = 200, extra = {}) =>
  new Response(JSON.stringify(o), { status, headers: { "Content-Type": "application/json", "Cache-Control": "no-store", ...extra } });
const fail = (status, error, extra) => json({ error }, status, extra);
const bytes = (b, type, extra) =>
  new Response(new Uint8Array(b), { headers: { "Content-Type": type, "Cache-Control": "private, no-store", "X-Content-Type-Options": "nosniff", ...extra } });

const bearer = (req) => (/^Bearer (.+)$/.exec(req.headers.get("Authorization") || "") || [])[1] || "";
async function same(a, b) {
  const h = (s) => crypto.subtle.digest("SHA-256", new TextEncoder().encode(s));
  const [x, y] = (await Promise.all([h(a), h(b)])).map((v) => new Uint8Array(v));
  let d = 0;
  for (let i = 0; i < x.length; i++) d |= x[i] ^ y[i];
  return d === 0;
}

// no 0/O, 1/I/L: people read these off a card
const LETTERS = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";
function newCode() {
  let s = "";
  while (s.length < 12) {
    const [v] = crypto.getRandomValues(new Uint8Array(1));
    if (v < 256 - (256 % LETTERS.length)) s += LETTERS[v % LETTERS.length];
  }
  return s.replace(/(....)(?=.)/g, "$1-");
}
const tidyCode = (s) => s.toUpperCase().replace(/[^A-Z0-9]/g, "").replace(/(....)(?=.)/g, "$1-");
const picType = (p) => (p[0] === 0x89 ? "image/png" : "image/jpeg");

async function customer(req, db, path) {
  if (req.method === "OPTIONS") return new Response(null, { status: 204, headers: CORS });
  if (req.method !== "GET") return fail(405, "Not allowed", CORS);
  const code = tidyCode(bearer(req).slice(0, 40));
  const row = code && (await db.prepare("SELECT active, used FROM codes WHERE code = ?").bind(code).first());
  if (!row) return fail(401, "That library code isn't known. Check it for typing mistakes.", CORS);
  if (!row.active) return fail(403, "This library code has been switched off.", CORS);

  if (path === "/api/looks") {
    const today = new Date().toISOString().slice(0, 10);
    if (row.used !== today) await db.prepare("UPDATE codes SET used = ? WHERE code = ?").bind(today, code).run();
    const { results } = await db.prepare("SELECT num, name, size, crc FROM looks WHERE live = 1 ORDER BY num").all();
    return json({ looks: results }, 200, CORS);
  }
  const m = /^\/api\/looks\/(\d{1,5})(\/pic)?$/.exec(path);
  if (!m) return fail(404, "Not found", CORS);
  const look = await db.prepare(`SELECT ${m[2] ? "pic" : "data"} AS b FROM looks WHERE num = ? AND live = 1`).bind(+m[1]).first();
  if (!look || !look.b) return fail(404, "That look isn't in the library any more.", CORS);
  return bytes(look.b, m[2] ? picType(new Uint8Array(look.b)) : "application/octet-stream", CORS);
}

async function admin(req, env, db, path) {
  if (path === "/admin" && req.method === "GET")
    return new Response(ADMIN_PAGE, {
      headers: {
        "Content-Type": "text/html; charset=utf-8", "Cache-Control": "no-store", "X-Frame-Options": "DENY", "Referrer-Policy": "no-referrer",
        "Content-Security-Policy": "default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; img-src blob:; base-uri 'none'; form-action 'none'",
      },
    });
  if (!env.ADMIN_PASSWORD || env.ADMIN_PASSWORD.length < 8) return fail(503, "Set ADMIN_PASSWORD (8 characters or more) in Cloudflare first.");
  if (!(await same(bearer(req), env.ADMIN_PASSWORD))) return fail(401, "Wrong password");

  const m = /^\/admin\/(looks|codes)(?:\/([A-Z0-9-]+))?(\/pic)?$/.exec(path);
  if (!m) return fail(404, "Not found");
  const [, kind, id, pic] = m;

  if (kind === "looks") {
    if (req.method === "GET" && !id)
      return json((await db.prepare("SELECT num, name, size, live, updated FROM looks ORDER BY num").all()).results);
    if (req.method === "GET" && pic) {
      const r = await db.prepare("SELECT pic FROM looks WHERE num = ?").bind(+id).first();
      return r && r.pic ? bytes(r.pic, picType(new Uint8Array(r.pic))) : fail(404, "No picture");
    }
    if (req.method === "POST" && !id) {
      const body = new Uint8Array(await req.arrayBuffer());
      const look = readLook(body);
      if (look.error) return fail(400, look.error);
      // sending a look again replaces it and keeps it shown or hidden as it was
      await db.prepare(`INSERT INTO looks (num, name, size, crc, updated, pic, data) VALUES (?, ?, ?, ?, ?, ?, ?)
        ON CONFLICT(num) DO UPDATE SET name = excluded.name, size = excluded.size, crc = excluded.crc,
        updated = excluded.updated, pic = excluded.pic, data = excluded.data`)
        .bind(look.num, look.name, body.length, look.crc, new Date().toISOString(), look.pic, body).run();
      return json({ num: look.num, name: look.name });
    }
    if (req.method === "PATCH" && id) {
      const { live } = await req.json();
      const r = await db.prepare("UPDATE looks SET live = ? WHERE num = ?").bind(live ? 1 : 0, +id).run();
      return r.meta.changes ? json({ ok: true }) : fail(404, "No such look");
    }
    if (req.method === "DELETE" && id) {
      await db.prepare("DELETE FROM looks WHERE num = ?").bind(+id).run();
      return json({ ok: true });
    }
  } else {
    if (req.method === "GET" && !id)
      return json((await db.prepare("SELECT code, label, active, created, used FROM codes ORDER BY created DESC").all()).results);
    if (req.method === "POST" && !id) {
      const { label } = await req.json();
      const code = newCode();
      await db.prepare("INSERT INTO codes (code, label, created) VALUES (?, ?, ?)")
        .bind(code, String(label || "").trim().slice(0, 60) || "No name", new Date().toISOString()).run();
      return json({ code });
    }
    if (req.method === "PATCH" && id) {
      const { active } = await req.json();
      const r = await db.prepare("UPDATE codes SET active = ? WHERE code = ?").bind(active ? 1 : 0, id).run();
      return r.meta.changes ? json({ ok: true }) : fail(404, "No such code");
    }
    if (req.method === "DELETE" && id) {
      await db.prepare("DELETE FROM codes WHERE code = ?").bind(id).run();
      return json({ ok: true });
    }
  }
  return fail(405, "Not allowed");
}

export default {
  async fetch(req, env) {
    const path = new URL(req.url).pathname;
    const isApi = path === "/api/looks" || path.startsWith("/api/looks/");
    const isAdmin = path === "/admin" || path.startsWith("/admin/");
    if (path === "/") return Response.redirect(new URL("/admin", req.url).toString(), 302);
    if (!isApi && !isAdmin) return new Response("Not found", { status: 404 });
    try {
      await tables(env.DB);
      return isApi ? await customer(req, env.DB, path) : await admin(req, env, env.DB, path);
    } catch (e) {
      console.error(e);
      return fail(500, "The library had a problem. Try again in a minute.", isApi ? CORS : {});
    }
  },
};
