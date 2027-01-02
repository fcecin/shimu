// src/host/shimu_host_js.mjs — Browser & Node ES Module SYS 8: HOST_OP Bridge for shimu.svm
// Plugs directly into shivm/carriers/shivm_browser.js (runSvmInMemory & runWasmInMemory).
// Zero env vars in shivm/; gives Web Studio full VFS stat/dir/mut, env, clock, CSPRNG,
// Canvas gfx/present, and host/call ports on top of the single canonical shimu.svm image!

const enc = new TextEncoder();
const dec = new TextDecoder();

function putU16(m, o, v) { m[o] = v & 255; m[o + 1] = (v >>> 8) & 255; }
function putU32(m, o, v) {
  m[o] = v & 255; m[o + 1] = (v >>> 8) & 255;
  m[o + 2] = (v >>> 16) & 255; m[o + 3] = (v >>> 24) & 255;
}
function putU64(m, o, v) {
  const bv = BigInt(v);
  putU32(m, o, Number(bv & 0xffffffffn));
  putU32(m, o + 4, Number((bv >> 32n) & 0xffffffffn));
}
function getU16(m, o) { return m[o] | (m[o + 1] << 8); }
function getU32(m, o) { return (m[o] | (m[o + 1] << 8) | (m[o + 2] << 16) | (m[o + 3] << 24)) >>> 0; }
function putStr(m, p, end, s) {
  const b = enc.encode(String(s ?? ''));
  if (b.length > 65535 || p + 2 + b.length > end) return -1;
  putU16(m, p, b.length);
  m.set(b, p + 2);
  return p + 2 + b.length;
}

export function createShimuHostOp({
  vfs = Object.create(null),
  dirs = new Set(['/', '/tmp']),
  env = Object.create(null),
  onPresent = null,
  onHostCall = null,
} = {}) {
  let cwd = '/';
  const norm = (p) => {
    if (!p) return '';
    let s = p.startsWith('/') ? p : (cwd === '/' ? '/' + p : cwd + '/' + p);
    const parts = [];
    for (const seg of s.split('/')) {
      if (!seg || seg === '.') continue;
      if (seg === '..') parts.pop();
      else parts.push(seg);
    }
    return '/' + parts.join('/');
  };

  return function shimuHostOp(op, mem, reqP, reqN, respP, respMax, liveVfs) {
    const fstore = liveVfs || vfs;
    const respEnd = respP + respMax;
    const req = mem.subarray(reqP, reqP + reqN);

    if (op === 1) { // SYS_INFO
      if (respMax < 24) return -1;
      putU32(mem, respP + 0, 1);
      putU32(mem, respP + 4, (typeof navigator !== 'undefined' && navigator.hardwareConcurrency) || 1);
      putU32(mem, respP + 8, 8); // caps: fs only (browser sandbox)
      let p = respP + 12;
      p = putStr(mem, p, respEnd, 'web'); if (p < 0) return -1;
      p = putStr(mem, p, respEnd, 'shivm0'); if (p < 0) return -1;
      p = putStr(mem, p, respEnd, 'browser'); if (p < 0) return -1;
      return p - respP;
    }

    if (op === 2) { // ENV_GET
      const k = dec.decode(req);
      if (!(k in env)) return -1;
      const b = enc.encode(String(env[k]));
      if (b.length > respMax) return -1;
      mem.set(b, respP);
      return b.length;
    }

    if (op === 3) { // ENV_MUT
      if (reqN < 1) return -1;
      const sub = req[0];
      if (sub === 0 && reqN >= 5) {
        const kl = getU16(req, 1), vl = getU16(req, 3 + kl);
        env[dec.decode(req.subarray(3, 3 + kl))] = dec.decode(req.subarray(5 + kl, 5 + kl + vl));
        return 0;
      }
      if (sub === 1 && reqN >= 3) {
        const kl = getU16(req, 1);
        delete env[dec.decode(req.subarray(3, 3 + kl))];
        return 0;
      }
      if (sub === 2) {
        let p = respP;
        for (const [k, v] of Object.entries(env)) {
          const kb = enc.encode(k), vb = enc.encode(String(v));
          if (p + 4 + kb.length + vb.length > respEnd) break;
          putU16(mem, p, kb.length); p += 2; mem.set(kb, p); p += kb.length;
          putU16(mem, p, vb.length); p += 2; mem.set(vb, p); p += vb.length;
        }
        return p - respP;
      }
      return -1;
    }

    if (op === 4) { // CLOCK
      if (respMax < 16) return -1;
      const ms = Date.now();
      putU64(mem, respP + 0, Math.floor(ms / 1000));
      putU64(mem, respP + 8, (ms % 1000) * 1000000);
      return 16;
    }

    if (op === 6) { // RANDOM
      if (reqN < 4) return -1;
      const n = getU32(req, 0);
      if (n > 256 || n > respMax) return -1;
      const out = mem.subarray(respP, respP + n);
      if (globalThis.crypto && typeof globalThis.crypto.getRandomValues === 'function') {
        globalThis.crypto.getRandomValues(out);
        return n;
      }
      return -1;
    }

    if (op === 7) { // FS_STAT
      if (reqN < 2 || respMax < 48) return -1;
      const raw = dec.decode(req.subarray(1));
      const np = norm(raw);
      const isDir = dirs.has(np);
      const data = (raw in fstore) ? fstore[raw] : ((np in fstore) ? fstore[np] : null);
      if (!isDir && !data) { putU32(mem, respP, 2); return 48; }
      putU32(mem, respP + 0, 0);
      putU32(mem, respP + 4, isDir ? (0o040755) : (0o100644));
      putU64(mem, respP + 8, data ? data.length : 0);
      putU64(mem, respP + 16, Math.floor(Date.now() / 1000));
      putU64(mem, respP + 24, 0);
      putU64(mem, respP + 32, 1);
      putU32(mem, respP + 40, 0);
      putU32(mem, respP + 44, 0);
      return 48;
    }

    if (op === 8) { // FS_DIR
      const np = norm(dec.decode(req));
      if (!dirs.has(np)) return -1;
      const prefix = np === '/' ? '/' : np + '/';
      const seen = new Map();
      for (const d of dirs) {
        if (d.startsWith(prefix) && d.length > prefix.length) {
          const rest = d.slice(prefix.length).split('/')[0];
          if (rest) seen.set(rest, 4);
        }
      }
      for (const k of Object.keys(fstore)) {
        const nk = norm(k);
        if (nk.startsWith(prefix) && nk.length > prefix.length) {
          const parts = nk.slice(prefix.length).split('/');
          if (parts.length === 1 && parts[0]) seen.set(parts[0], 8);
          else if (parts[0] && !seen.has(parts[0])) seen.set(parts[0], 4);
        }
      }
      let p = respP;
      for (const [name, dt] of seen.entries()) {
        const nb = enc.encode(name);
        if (p + 3 + nb.length > respEnd) break;
        mem[p] = dt; putU16(mem, p + 1, nb.length);
        mem.set(nb, p + 3); p += 3 + nb.length;
      }
      return p - respP;
    }

    if (op === 9) { // FS_MUT
      if (reqN < 1) return -1;
      const sub = req[0];
      if (sub === 8) {
        const cb = enc.encode(cwd);
        if (cb.length > respMax) return -1;
        mem.set(cb, respP); return cb.length;
      }
      if (sub === 3 && reqN >= 5 && respMax >= 4) {
        const al = getU16(req, 1), bl = getU16(req, 3 + al);
        const a = norm(dec.decode(req.subarray(3, 3 + al)));
        const b = norm(dec.decode(req.subarray(5 + al, 5 + al + bl)));
        if (a in fstore) { fstore[b] = fstore[a]; delete fstore[a]; putU32(mem, respP, 0); return 4; }
        putU32(mem, respP, 2); return 4;
      }
      if (reqN >= 6 && respMax >= 4) {
        const raw = dec.decode(req.subarray(5));
        const np = norm(raw);
        if (sub === 0) { dirs.add(np); putU32(mem, respP, 0); return 4; }
        if (sub === 1) { dirs.delete(np); putU32(mem, respP, 0); return 4; }
        if (sub === 2) { delete fstore[raw]; delete fstore[np]; putU32(mem, respP, 0); return 4; }
        if (sub === 9) { if (dirs.has(np)) { cwd = np; putU32(mem, respP, 0); } else putU32(mem, respP, 2); return 4; }
        if (sub === 10) { putU32(mem, respP, (dirs.has(np) || (raw in fstore) || (np in fstore)) ? 0 : 2); return 4; }
        putU32(mem, respP, 0); return 4;
      }
      return -1;
    }

    if (op === 13 && typeof onPresent === 'function' && reqN >= 13 && req[0] === 0) {
      const winId = getU32(req, 1), w = getU32(req, 5), h = getU32(req, 9);
      const rgba = new Uint8Array(req.subarray(13, 13 + w * h * 4));
      onPresent(winId, rgba, w, h);
      return 0;
    }

    if (op === 15 && typeof onHostCall === 'function' && reqN >= 12 && respMax >= 1) {
      const pl = getU32(req, 0), cl = getU32(req, 4), al = getU32(req, 8);
      if (12 + pl + cl + al > reqN) return -1;
      const port = dec.decode(req.subarray(12, 12 + pl));
      const cmd = dec.decode(req.subarray(12 + pl, 12 + pl + cl));
      const argJson = dec.decode(req.subarray(12 + pl + cl, 12 + pl + cl + al));
      const res = onHostCall(port, cmd, argJson);
      const ok = !!(res && res.ok);
      const ob = enc.encode(String(res && res.data !== undefined ? res.data : ''));
      if (1 + ob.length > respMax) return -1;
      mem[respP] = ok ? 1 : 0;
      mem.set(ob, respP + 1);
      return 1 + ob.length;
    }

    return -1;
  };
}
