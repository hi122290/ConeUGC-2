import { DurableObject } from "cloudflare:workers";

const MAX_PLAYERS = 16;
const MAX_THUMB = 200 * 1024;
const MAX_MAP = 1024 * 1024;
const MAX_PLACES = 500;

// Removes control characters (including tabs and newlines, which the protocol uses).
const clean = (s, n) => String(s ?? "").replace(/[\x00-\x1f\x7f]/g, " ").trim().slice(0, n);
const text = (body, status = 200) =>
  new Response(body, { status, headers: { "content-type": "text/plain; charset=utf-8" } });

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    const [root, id, what] = url.pathname.split("/").filter(Boolean);
    if (root !== "places") return text("ConeUGC 2 server");
    const registry = env.REGISTRY.get(env.REGISTRY.idFromName("main"));

    if (!id && request.method === "GET") return text(await registry.list());

    if (!id && request.method === "POST") {
      if (Number(request.headers.get("content-length") || 0) > MAX_THUMB + MAX_MAP + 4)
        return text("Upload too large", 413);
      let title = "";
      try { title = clean(decodeURIComponent(request.headers.get("x-title") || ""), 50); } catch {}
      // Body: 4-byte thumbnail length (little endian), JPEG, map text.
      const body = new Uint8Array(await request.arrayBuffer());
      if (!title || body.length < 8) return text("Missing title or data", 400);
      const n = new DataView(body.buffer).getUint32(0, true);
      if (n < 3 || n > MAX_THUMB || 4 + n >= body.length || body.length - 4 - n > MAX_MAP)
        return text("Bad size", 400);
      const thumb = body.slice(4, 4 + n);
      if (thumb[0] !== 0xff || thumb[1] !== 0xd8) return text("Thumbnail must be JPEG", 400);
      const map = new TextDecoder().decode(body.slice(4 + n));
      if (!map.startsWith("CONEMAP1\n")) return text("Bad map", 400);
      const newId = await registry.publish(title, thumb, map);
      return newId ? text(newId) : text("Server is full of places", 507);
    }

    if (!/^[0-9a-f-]{36}$/.test(id || "")) return text("Not found", 404);

    if (request.method === "DELETE") {
      if (!env.ADMIN_KEY || request.headers.get("x-admin-key") !== env.ADMIN_KEY)
        return text("Forbidden", 403);
      await registry.remove(id);
      return text("Deleted");
    }

    if (what === "thumb") {
      const thumb = await registry.thumb(id);
      return thumb
        ? new Response(thumb, { headers: { "content-type": "image/jpeg" } })
        : text("Not found", 404);
    }
    if (what === "map") {
      const map = await registry.map(id);
      return map ? text(map) : text("Not found", 404);
    }
    if (what === "play") {
      if (request.headers.get("Upgrade") !== "websocket") return text("Expected websocket", 426);
      if (!(await registry.exists(id))) return text("Not found", 404);
      return env.ROOM.get(env.ROOM.idFromName(id)).fetch(request);
    }
    return text("Not found", 404);
  },
};

export class Registry extends DurableObject {
  constructor(ctx, env) {
    super(ctx, env);
    this.sql = ctx.storage.sql;
    this.sql.exec(`CREATE TABLE IF NOT EXISTS places(
      id TEXT PRIMARY KEY, title TEXT, thumb BLOB, map TEXT,
      playing INTEGER DEFAULT 0, created INTEGER)`);
  }
  row(query, ...args) { return this.sql.exec(query, ...args).toArray()[0]; }
  list() {
    return this.sql
      .exec("SELECT id, title, playing FROM places ORDER BY playing DESC, created DESC")
      .toArray()
      .map((p) => `${p.id}\t${p.title}\t${p.playing}\t${MAX_PLAYERS}\n`)
      .join("");
  }
  publish(title, thumb, map) {
    if (this.row("SELECT COUNT(*) AS n FROM places").n >= MAX_PLACES) return null;
    const id = crypto.randomUUID();
    this.sql.exec("INSERT INTO places(id,title,thumb,map,created) VALUES(?,?,?,?,?)",
      id, title, thumb, map, Date.now());
    return id;
  }
  remove(id) { this.sql.exec("DELETE FROM places WHERE id=?", id); }
  exists(id) { return !!this.row("SELECT 1 AS x FROM places WHERE id=?", id); }
  thumb(id) { return this.row("SELECT thumb FROM places WHERE id=?", id)?.thumb ?? null; }
  map(id) { return this.row("SELECT map FROM places WHERE id=?", id)?.map ?? null; }
  setPlaying(id, n) { this.sql.exec("UPDATE places SET playing=? WHERE id=?", n, id); }
}

// One Room per place. Messages are tab-separated text.
export class Room extends DurableObject {
  players(except) {
    return this.ctx.getWebSockets().filter((ws) => ws !== except && ws.readyState === 1);
  }
  send(ws, msg) { try { ws.send(msg); } catch {} }
  broadcast(msg, except) { for (const ws of this.players(except)) this.send(ws, msg); }
  report(place, n) {
    const registry = this.env.REGISTRY.get(this.env.REGISTRY.idFromName("main"));
    return registry.setPlaying(place, n);
  }

  async fetch(request) {
    const url = new URL(request.url);
    const place = url.pathname.split("/")[2];
    const [client, server] = Object.values(new WebSocketPair());
    const others = this.players();

    if (others.length >= MAX_PLAYERS) {
      server.accept();
      server.send("full");
      server.close(1000, "full");
      return new Response(null, { status: 101, webSocket: client });
    }

    const used = others.map((ws) => ws.deserializeAttachment().id);
    let id = 1;
    while (used.includes(id)) id++;
    const me = {
      id, place,
      name: clean(url.searchParams.get("name"), 20) || `Player${id}`,
      colors: clean(url.searchParams.get("colors"), 200),
      pos: null, chats: [],
    };
    this.ctx.acceptWebSocket(server);
    server.serializeAttachment(me);

    this.send(server, `welcome\t${id}`);
    for (const ws of others) {
      const p = ws.deserializeAttachment();
      this.send(server, `join\t${p.id}\t${p.name}\t${p.colors}`);
      if (p.pos) this.send(server, `p\t${p.id}\t${p.pos}`);
    }
    this.broadcast(`join\t${id}\t${me.name}\t${me.colors}`, server);
    await this.report(place, others.length + 1);
    return new Response(null, { status: 101, webSocket: client });
  }

  webSocketMessage(ws, data) {
    if (typeof data !== "string" || data.length > 300) return;
    const me = ws.deserializeAttachment();
    const [type, ...rest] = data.split("\t");
    if (type === "p" && rest.length === 4 && rest.every((v) => Number.isFinite(Number(v)))) {
      me.pos = rest.map((v) => Number(v).toFixed(2)).join("\t");
      ws.serializeAttachment(me);
      this.broadcast(`p\t${me.id}\t${me.pos}`, ws);
    } else if (type === "c") {
      const msg = clean(rest.join(" "), 150);
      const now = Date.now();
      me.chats = me.chats.filter((t) => now - t < 5000);
      if (!msg || me.chats.length >= 5) return;
      me.chats.push(now);
      ws.serializeAttachment(me);
      this.broadcast(`c\t${me.id}\t${me.name}\t${msg}`);
    }
  }

  async leave(ws) {
    const me = ws.deserializeAttachment();
    if (!me || me.gone) return;
    me.gone = true;
    ws.serializeAttachment(me);
    this.broadcast(`leave\t${me.id}\t${me.name}`, ws);
    await this.report(me.place, this.players(ws).length);
  }
  async webSocketClose(ws) { try { ws.close(1000); } catch {} await this.leave(ws); }
  async webSocketError(ws) { await this.leave(ws); }
}
