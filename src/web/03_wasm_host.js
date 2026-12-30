/* Shimu Tier-1 WebAssembly Host Runtime (shimu.wasm)
 * Runs Shimu's real C99 VM compiled to wasm32-wasi reactor inside a bounded
 * linear-memory sandbox with zero-copy <canvas> presentation.
 * Tier-0 fallback remains src/web/01_engine.js (plain-text JS polyglot). */
(function (root, factory) {
  if (typeof module !== 'undefined' && module.exports) {
    module.exports = factory();
  } else {
    root.ShimuWasm = factory();
  }
})(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';

  const enc = new TextEncoder();
  const dec = new TextDecoder();

  // Error numbers and file types of WASI Preview 1
  const E = { BADF: 8, EXIST: 20, INVAL: 28, ISDIR: 31, LOOP: 32, MFILE: 33, NOENT: 44, NOSPC: 51, NOSYS: 52, NOTDIR: 54, NOTEMPTY: 55, SPIPE: 70 };
  const DIR = 3, FILE = 4, LINK = 7;

  // The files of one VM, in memory. A name is a string with one character for each byte, because a path can contain any byte.
  // An error is a number from `E`, thrown. `maxBytes` is the limit, because this memory is not in the linear memory of the VM.
  function makeFs(maxBytes) {
    let used = 0, lastIno = 0;
    const COST = 256; // the bytes that one empty file or folder uses, about
    const take = (n) => { if (used + n > maxBytes) throw E.NOSPC; used += n; };
    function node(type, mode) {
      take(COST);
      return { type, mode, ino: ++lastIno, nlink: 1, mtime: Date.now(), kids: type === DIR ? new Map() : null, data: new Uint8Array(0), size: 0, target: '' };
    }
    const root = node(DIR, 0o755);

    // Finds a path. The result has the parent folder, the last name and the node (undefined if there is none).
    // A new file gets its missing parent folders with `mkdirs`.
    function find(path, follow, mkdirs, depth) {
      if (depth > 40) throw E.LOOP;
      const parts = path.split('/').filter((x) => x !== '' && x !== '.');
      const mustBeDir = /(^|\/)\.{0,2}$/.test(path);
      const chain = [root];
      for (let i = 0; i < parts.length; i++) {
        const name = parts[i], dir = chain[chain.length - 1], last = i === parts.length - 1;
        if (dir.type !== DIR) throw E.NOTDIR;
        if (name === '..') { if (chain.length > 1) chain.pop(); continue; }
        let n = dir.kids.get(name);
        if (n && n.type === LINK && (!last || follow || mustBeDir)) {
          const rest = parts.slice(i + 1).join('/') + (mustBeDir && !last ? '/' : '');
          const base = n.target.startsWith('/') ? '' : '/' + pathOf(chain);
          return find(base + '/' + n.target + (last ? (mustBeDir ? '/' : '') : '/' + rest), follow, mkdirs, (depth || 0) + 1);
        }
        if (last) {
          if (n && mustBeDir && n.type !== DIR) throw E.NOTDIR;
          return { dir, name, node: n, mustBeDir };
        }
        if (!n) {
          if (!mkdirs) throw E.NOENT;
          n = node(DIR, 0o755); n.name = name; dir.kids.set(name, n);
        }
        n.name = name;
        chain.push(n);
      }
      return { dir: null, name: '', node: chain[chain.length - 1], mustBeDir };
    }
    const pathOf = (chain) => chain.slice(1).map((n) => n.name).join('/');
    function get(path, follow) { const r = find(path, follow); if (!r.node) throw E.NOENT; return r; }
    // The entry itself, to remove or to rename it. "link/" is an error, because it is not a folder.
    function entry(path) {
      const r = get(path.replace(/\/+$/, '') || '/', false);
      if (path.endsWith('/') && r.node.type !== DIR) throw E.NOTDIR;
      return r;
    }

    function resize(n, size) {
      take(size - n.size);
      if (size > n.data.length) {
        const bigger = new Uint8Array(Math.max(size, n.data.length * 2));
        bigger.set(n.data.subarray(0, n.size)); n.data = bigger;
      } else if (size < n.size) n.data.fill(0, size, n.size);
      n.size = size;
    }
    function write(n, off, bytes) {
      if (off + bytes.length > n.size) resize(n, off + bytes.length);
      n.data.set(bytes, off); n.mtime = Date.now();
    }
    function drop(r) {
      r.dir.kids.delete(r.name); r.dir.mtime = Date.now();
      if (--r.node.nlink === 0) used -= COST + r.node.size;
    }
    function add(r, n) { r.dir.kids.set(r.name, n); r.dir.mtime = Date.now(); return n; }
    function create(path, excl, mode) {
      if (path.endsWith('/')) throw excl && find(path.replace(/\/+$/, ''), false).node ? E.EXIST : E.ISDIR;
      const r = find(path, !excl, true);
      if (r.node) { if (excl) throw E.EXIST; return r.node; }
      if (r.mustBeDir) throw E.ISDIR;
      return add(r, node(FILE, mode));
    }
    function mkdir(path) {
      const bare = path.replace(/\/+$/, '');
      if (/(^|\/)\.{0,2}$/.test(bare)) { get(path, true); throw E.EXIST; }
      const r = find(bare, false);
      if (r.node) throw E.EXIST;
      add(r, node(DIR, 0o755));
    }
    function remove(path, wantDir) {
      const r = entry(path);
      if (!r.dir) throw E.INVAL;
      if (wantDir && r.node.type !== DIR) throw E.NOTDIR;
      if (!wantDir && r.node.type === DIR) throw E.ISDIR;
      if (wantDir && r.node.kids.size > 0) throw E.NOTEMPTY;
      drop(r);
    }
    const holds = (top, n) => top === n || (top.type === DIR && Array.from(top.kids.values()).some((k) => holds(k, n)));
    function rename(from, to) {
      const a = entry(from), b = find(to, false);
      if (!a.dir || !b.dir) throw E.INVAL;
      if (a.node === b.node) return;
      if (a.node.type === DIR) {
        if (holds(a.node, b.dir)) throw E.INVAL;
        if (b.node && b.node.type !== DIR) throw E.NOTDIR;
        if (b.node && b.node.kids.size > 0) throw E.NOTEMPTY;
      } else {
        if (b.node && b.node.type === DIR) throw E.ISDIR;
        if (b.mustBeDir) throw E.NOTDIR;
      }
      if (b.node) drop(b);
      a.dir.kids.delete(a.name); a.dir.mtime = Date.now();
      add(b, a.node);
    }
    function symlink(target, path) {
      if (path.endsWith('/')) throw E.NOENT;
      const r = find(path, false);
      if (r.node) throw E.EXIST;
      const n = node(LINK, 0o777); n.target = target; n.size = target.length; take(n.size); add(r, n);
    }
    return { root, get, resize, write, create, mkdir, remove, rename, symlink };
  }

  function makeWasi(getMem, fs, onStdout) {
    const view = () => new DataView(getMem().buffer);
    const u8 = () => new Uint8Array(getMem().buffer);
    const name = (ptr, len) => { let s = ''; for (const b of u8().subarray(ptr, ptr + len)) s += String.fromCharCode(b); return s; };
    const putName = (s, ptr, len) => { const n = Math.min(s.length, len), m = u8(); for (let i = 0; i < n; i++) m[ptr + i] = s.charCodeAt(i); return n; };
    // Descriptors 0, 1 and 2 are the standard streams. Descriptor 3 is the folder "/", and the C library finds each path from it.
    const fds = new Map([[3, { node: fs.root, pos: 0 }]]);
    const open = (fd) => { const f = fds.get(fd); if (!f) throw E.BADF; return f; };
    // Changes an error number of `fs` to the result of the call
    const call = (fn) => (...a) => { try { return fn(...a) || 0; } catch (e) { if (typeof e === 'number') return e; throw e; } };
    function putStat(n, ptr) {
      const dv = view(), ns = BigInt(Math.floor(n.mtime * 1000)) * 1000n;
      dv.setBigUint64(ptr, BigInt(n.mode), true); // WASI has no permissions. The C code reads them from the device number.
      dv.setBigUint64(ptr + 8, BigInt(n.ino), true);
      dv.setBigUint64(ptr + 16, BigInt(n.type), true);
      dv.setBigUint64(ptr + 24, BigInt(n.nlink), true);
      dv.setBigUint64(ptr + 32, BigInt(n.size), true);
      for (const o of [40, 48, 56]) dv.setBigUint64(ptr + o, ns, true);
    }
    const setTime = (n, mtim, flags) => { if (flags & 8) n.mtime = Date.now(); else if (flags & 4) n.mtime = Number(mtim / 1000n) / 1000; };
    function readAt(n, pos, iovs, cnt) {
      const dv = view(), mem = u8(); let total = 0;
      for (let i = 0; i < cnt; i++) {
        const ptr = dv.getUint32(iovs + i * 8, true), len = dv.getUint32(iovs + i * 8 + 4, true);
        const part = n.data.subarray(Math.min(pos + total, n.size), Math.min(pos + total + len, n.size));
        mem.set(part, ptr); total += part.length;
        if (part.length < len) break;
      }
      return total;
    }
    function gather(iovs, cnt) {
      const dv = view(), mem = u8(), parts = []; let total = 0;
      for (let i = 0; i < cnt; i++) {
        const ptr = dv.getUint32(iovs + i * 8, true), len = dv.getUint32(iovs + i * 8 + 4, true);
        parts.push(mem.subarray(ptr, ptr + len)); total += len;
      }
      const out = new Uint8Array(total); let o = 0;
      for (const p of parts) { out.set(p, o); o += p.length; }
      return out;
    }
    const noArgs = (cntPtr, bufPtr) => { view().setUint32(cntPtr, 0, true); view().setUint32(bufPtr, 0, true); return 0; };
    const wasi = {
      clock_time_get(clkId, _prec, outPtr) {
        const ms = (clkId === 1 && typeof performance !== 'undefined')
          ? performance.now()
          : Date.now();
        const ns = BigInt(Math.floor(ms)) * 1000000n;
        view().setBigUint64(outPtr, ns, true);
        return 0;
      },
      random_get(bufPtr, bufLen) {
        if (typeof crypto === 'undefined' || !crypto.getRandomValues) return E.NOSYS; // because `Math.random` is not safe for keys
        const dst = u8().subarray(bufPtr, bufPtr + bufLen);
        for (let off = 0; off < bufLen; off += 65536) {
          crypto.getRandomValues(dst.subarray(off, Math.min(bufLen, off + 65536)));
        }
        return 0;
      },
      fd_write: call((fd, iovs, cnt, outPtr) => {
        const bytes = gather(iovs, cnt);
        if (fd === 1 || fd === 2) { if (fd === 1 && bytes.length && onStdout) onStdout(dec.decode(bytes)); }
        else {
          const f = open(fd);
          if (f.node.type === DIR) throw E.BADF;
          if (f.append) f.pos = f.node.size;
          fs.write(f.node, f.pos, bytes); f.pos += bytes.length;
        }
        view().setUint32(outPtr, bytes.length, true);
      }),
      fd_read: call((fd, iovs, cnt, outPtr) => {
        let n = 0;
        if (fd !== 0) { const f = open(fd); if (f.node.type === DIR) throw E.ISDIR; n = readAt(f.node, f.pos, iovs, cnt); f.pos += n; }
        view().setUint32(outPtr, n, true);
      }),
      fd_pread: call((fd, iovs, cnt, off, outPtr) => { view().setUint32(outPtr, readAt(open(fd).node, Number(off), iovs, cnt), true); }),
      fd_close: call((fd) => { open(fd); fds.delete(fd); }),
      fd_seek: call((fd, off, whence, outPtr) => {
        if (fd <= 2) throw E.SPIPE;
        const f = open(fd), pos = Number(off) + [0, f.pos, f.node.size][whence];
        if (!(pos >= 0)) throw E.INVAL;
        f.pos = pos; view().setBigUint64(outPtr, BigInt(pos), true);
      }),
      fd_tell: call((fd, outPtr) => { view().setBigUint64(outPtr, BigInt(open(fd).pos), true); }),
      fd_sync() { return 0; },
      fd_datasync() { return 0; },
      fd_fdstat_get: call((fd, outPtr) => {
        const type = fd <= 2 ? 2 : open(fd).node.type, dv = view();
        dv.setBigUint64(outPtr, BigInt(type), true);
        dv.setBigUint64(outPtr + 8, fd <= 2 ? 0n : 0xffffffffffffffffn, true);
        dv.setBigUint64(outPtr + 16, fd <= 2 ? 0n : 0xffffffffffffffffn, true);
      }),
      fd_fdstat_set_flags() { return 0; },
      fd_filestat_get: call((fd, outPtr) => { putStat(open(fd).node, outPtr); }),
      fd_filestat_set_size: call((fd, size) => { const n = open(fd).node; fs.resize(n, Number(size)); n.mtime = Date.now(); }),
      fd_filestat_set_times: call((fd, _atim, mtim, flags) => { setTime(open(fd).node, mtim, flags); }),
      fd_prestat_get(fd, outPtr) {
        if (fd !== 3) return E.BADF;
        view().setUint32(outPtr, 0, true); view().setUint32(outPtr + 4, 1, true);
        return 0;
      },
      fd_prestat_dir_name(fd, ptr, len) { if (fd !== 3) return E.BADF; putName('/', ptr, len); return 0; },
      fd_readdir: call((fd, ptr, len, cookie, outPtr) => {
        const f = open(fd), n = f.node, mem = u8();
        if (n.type !== DIR) throw E.NOTDIR;
        // The list is made one time, because a program can remove files while it reads the folder
        if (cookie === 0n || !f.list) f.list = [['.', n], ['..', n], ...n.kids];
        const all = f.list;
        let o = 0;
        for (let i = Number(cookie); i < all.length && o < len; i++) {
          const [nm, k] = all[i], rec = new Uint8Array(24 + nm.length), dv = new DataView(rec.buffer);
          dv.setBigUint64(0, BigInt(i + 1), true); dv.setBigUint64(8, BigInt(k.ino), true);
          dv.setUint32(16, nm.length, true); dv.setUint8(20, k.type);
          for (let c = 0; c < nm.length; c++) rec[24 + c] = nm.charCodeAt(c);
          const part = rec.subarray(0, len - o);
          mem.set(part, ptr + o); o += part.length;
        }
        view().setUint32(outPtr, o, true);
      }),
      path_open: call((_dirfd, follow, ptr, len, oflags, rights, _inherit, fdflags, outPtr) => {
        const path = name(ptr, len), CREAT = 1, DIRECTORY = 2, EXCL = 4, TRUNC = 8;
        const n = (oflags & CREAT) ? fs.create(path, (oflags & EXCL) !== 0, 0o644) : fs.get(path, (follow & 1) !== 0).node;
        const writes = (rights & 64n) !== 0n; // FD_WRITE
        if (n.type === LINK) throw E.LOOP;
        if (n.type === DIR && (writes || (oflags & CREAT))) throw E.ISDIR;
        if ((oflags & DIRECTORY) && n.type !== DIR) throw E.NOTDIR;
        if (fds.size > 1000) throw E.MFILE;
        if (oflags & TRUNC) { fs.resize(n, 0); n.mtime = Date.now(); }
        let fd = 4; while (fds.has(fd)) fd++;
        fds.set(fd, { node: n, pos: 0, append: (fdflags & 1) !== 0 });
        view().setUint32(outPtr, fd, true);
      }),
      path_filestat_get: call((_fd, follow, ptr, len, outPtr) => { putStat(fs.get(name(ptr, len), (follow & 1) !== 0).node, outPtr); }),
      path_filestat_set_times: call((_fd, follow, ptr, len, _atim, mtim, flags) => { setTime(fs.get(name(ptr, len), (follow & 1) !== 0).node, mtim, flags); }),
      path_create_directory: call((_fd, ptr, len) => { fs.mkdir(name(ptr, len)); }),
      path_unlink_file: call((_fd, ptr, len) => { fs.remove(name(ptr, len), false); }),
      path_remove_directory: call((_fd, ptr, len) => { fs.remove(name(ptr, len), true); }),
      path_rename: call((_fd, ptr, len, _fd2, ptr2, len2) => { fs.rename(name(ptr, len), name(ptr2, len2)); }),
      path_symlink: call((ptr, len, _fd, ptr2, len2) => { fs.symlink(name(ptr, len), name(ptr2, len2)); }),
      path_readlink: call((_fd, ptr, len, bufPtr, bufLen, outPtr) => {
        const n = fs.get(name(ptr, len), false).node;
        if (n.type !== LINK) throw E.INVAL;
        view().setUint32(outPtr, putName(n.target, bufPtr, bufLen), true);
      }),
      environ_sizes_get: noArgs,
      environ_get() { return 0; },
      args_sizes_get: noArgs,
      args_get() { return 0; },
      poll_oneoff(_inPtr, _outPtr, _nsub, nevPtr) { view().setUint32(nevPtr, 0, true); return 0; },
      sched_yield() { return 0; },
      proc_exit(code) { throw new Error('shimu.wasm proc_exit(' + code + ')'); },
    };
    // `chmod` and `fchmod`, which WASI does not have. The path is empty if `fd` gives the file.
    const chmod = call((fd, ptr, len, mode) => { (fd >= 0 ? open(fd).node : fs.get(name(ptr, len), true).node).mode = mode & 0o7777; });
    return { wasi, chmod };
  }

  async function createVM(opts) {
    const o = opts || {};
    const initPages = 320;
    const maxPages = Math.max(initPages, Math.ceil(((o.maxMemoryMB || 64) * 1024 * 1024) / 65536));
    const memory = new WebAssembly.Memory({ initial: initPages, maximum: maxPages });
    let canvas = o.canvas || null;
    let ctx = canvas ? canvas.getContext('2d') : null;
    if (!canvas && o.canvasContainer && typeof document !== 'undefined') {
      canvas = document.createElement('canvas');
      canvas.width = 640;
      canvas.height = 400;
      o.canvasContainer.appendChild(canvas);
      ctx = canvas.getContext('2d');
    }

    const hostPorts = Object.assign({}, o.ports || {});
    let exRef = null;

    let cachedImgData = null;
    let cachedBuf = null;
    let cachedPtr = 0;
    let cachedW = 0;
    let cachedH = 0;

    function writeResultBuf(str) {
      const bytes = enc.encode(String(str));
      const ptr = exRef.shimu_wasm_alloc(bytes.length || 1);
      if (bytes.length > 0) new Uint8Array(memory.buffer, ptr, bytes.length).set(bytes);
      return { ptr, len: bytes.length };
    }

    const fs = makeFs((o.maxFilesMB || 64) * 1024 * 1024);
    const { wasi, chmod } = makeWasi(() => memory, fs, o.onStdout);
    const imports = {
      env: { memory },
      wasi_snapshot_preview1: wasi,
      shimu: {
        chmod,
        present(_winId, rgbaPtr, w, h) {
          if (ctx) {
            if (canvas.width !== w || canvas.height !== h) {
              canvas.width = w;
              canvas.height = h;
              cachedImgData = null;
            }
            if (!cachedImgData || cachedBuf !== memory.buffer || cachedPtr !== rgbaPtr || cachedW !== w || cachedH !== h) {
              const view = new Uint8ClampedArray(memory.buffer, rgbaPtr, w * h * 4);
              cachedImgData = new ImageData(view, w, h);
              cachedBuf = memory.buffer;
              cachedPtr = rgbaPtr;
              cachedW = w;
              cachedH = h;
            }
            ctx.putImageData(cachedImgData, 0, 0);
          }
          if (o.onPresent) {
            o.onPresent(new Uint8ClampedArray(memory.buffer, rgbaPtr, w * h * 4), w, h);
          }
        },
        call(portPtr, portLen, cmdPtr, cmdLen, argPtr, argLen, outPtrSlot, outLenSlot) {
          const dv = new DataView(memory.buffer);
          const u8 = new Uint8Array(memory.buffer);
          const port = dec.decode(u8.subarray(portPtr, portPtr + portLen));
          const cmd = dec.decode(u8.subarray(cmdPtr, cmdPtr + cmdLen));
          const argStr = argLen > 0 ? dec.decode(u8.subarray(argPtr, argPtr + argLen)) : 'null';
          let argVal = null;
          try { argVal = JSON.parse(argStr); } catch (_) { argVal = argStr; }
          try {
            const fn = Object.prototype.hasOwnProperty.call(hostPorts, port) ? hostPorts[port] : null;
            let res;
            if (typeof fn === 'function') {
              res = fn(cmd, argVal);
            } else if (typeof o.hostCall === 'function') {
              res = o.hostCall(port, cmd, argVal);
            } else {
              const eb = writeResultBuf("host/call: port '" + port + "' is not mounted");
              const dv2 = new DataView(memory.buffer);
              dv2.setUint32(outPtrSlot, eb.ptr, true);
              dv2.setUint32(outLenSlot, eb.len, true);
              return 0;
            }
            const rb = writeResultBuf(JSON.stringify(res === undefined ? null : res));
            const dv2 = new DataView(memory.buffer);
            dv2.setUint32(outPtrSlot, rb.ptr, true);
            dv2.setUint32(outLenSlot, rb.len, true);
            return 1;
          } catch (err) {
            const eb = writeResultBuf(String(err && err.message || err));
            const dv2 = new DataView(memory.buffer);
            dv2.setUint32(outPtrSlot, eb.ptr, true);
            dv2.setUint32(outLenSlot, eb.len, true);
            return 0;
          }
        },
      },
    };

    const rawBytes = (o.wasmBytes instanceof ArrayBuffer || ArrayBuffer.isView(o.wasmBytes))
      ? o.wasmBytes
      : (o.wasmUrl ? await (await fetch(o.wasmUrl)).arrayBuffer() : null);
    if (!rawBytes) throw new Error('ShimuWasm.createVM: provide wasmBytes or wasmUrl');

    const instRes = await WebAssembly.instantiate(rawBytes, imports);
    const ex = (instRes.instance || instRes).exports;
    exRef = ex;
    if (typeof ex._initialize === 'function') ex._initialize();

    function writeBytes(u8bytes) {
      const ptr = ex.shimu_wasm_alloc(u8bytes.length || 1);
      if (u8bytes.length > 0) new Uint8Array(memory.buffer, ptr, u8bytes.length).set(u8bytes);
      return ptr;
    }

    const allowStr = Array.isArray(o.allow) ? o.allow.join(',') : (typeof o.allow === 'string' ? o.allow : '');
    const allowU8 = enc.encode(allowStr);
    const allowPtr = writeBytes(allowU8);
    const initOk = ex.shimu_wasm_init(allowPtr, allowU8.length);
    ex.shimu_wasm_free(allowPtr);
    if (!initOk) throw new Error('ShimuWasm: shimu_wasm_init failed');

    const fileName = (path) => { let n = ''; for (const b of enc.encode(String(path))) n += String.fromCharCode(b); return n; };
    // Changes an error number of `fs` to an `Error` for the page
    function onFile(what, path, fn) {
      try { fn(fileName(path)); } catch (e) {
        if (typeof e !== 'number') throw e;
        const why = e === E.NOSPC ? `the files are too large (limit: ${o.maxFilesMB || 64} MiB, option maxFilesMB)` : (Object.keys(E).find((k) => E[k] === e) || e);
        throw new Error(`ShimuWasm.${what}: '${path}': ${why}`);
      }
    }
    function vfsSet(path, data) {
      const bytes = (data instanceof Uint8Array) ? data : enc.encode(String(data));
      onFile('vfsSet', path, (p) => { const n = fs.create(p, false, 0o644); if (n.type !== FILE) throw E.ISDIR; fs.resize(n, 0); fs.write(n, 0, bytes); });
    }
    function vfsRm(path) {
      onFile('vfsRm', path, (p) => { try { fs.remove(p, false); } catch (e) { if (e !== E.NOENT && e !== E.NOTDIR) throw e; } });
    }

    if (o.vfs) {
      const entries = (o.vfs instanceof Map) ? o.vfs.entries() : Object.entries(o.vfs);
      for (const [k, v] of entries) vfsSet(k, v);
    }

    // A trap, or an error from a host function such as `onPresent`, stops the C code in the middle of its work.
    // Thus this VM cannot run again.
    let stopped = null;
    function evalGuarded(ptr, len) {
      try {
        ex.shimu_wasm_eval(ptr, len);
      } catch (e) {
        const outOfMemory = e instanceof WebAssembly.RuntimeError && /unreachable/i.test(e.message);
        const why = outOfMemory ? `out of memory (limit: ${maxPages / 16} MiB, option maxMemoryMB)` : String((e && e.message) || e);
        stopped = `shimu.wasm stopped: ${why}`;
        throw new Error(stopped, { cause: e });
      }
    }

    function runRaw(code) {
      if (stopped) throw new Error(stopped);
      const cU8 = enc.encode(String(code));
      const cPtr = writeBytes(cU8);
      evalGuarded(cPtr, cU8.length);
      ex.shimu_wasm_free(cPtr);
      const outPtr = ex.shimu_wasm_out_ptr();
      const outLen = ex.shimu_wasm_out_len();
      const jsonStr = dec.decode(new Uint8Array(memory.buffer, outPtr, outLen));
      const parsed = JSON.parse(jsonStr);
      if (parsed.stdout && o.onStdout) o.onStdout(parsed.stdout);
      return parsed;
    }

    function run(code) {
      const r = runRaw(code);
      if (!r.ok) throw new Error(r.error || 'shimu.wasm error');
      return r.value;
    }

    return {
      runtime: 'wasm32',
      run,
      runRaw,
      vfsSet,
      vfsRm,
      mountPort(name, fn) { hostPorts[String(name)] = fn; },
      unmountPort(name) { delete hostPorts[String(name)]; },
      canvas,
      memory,
      exports: ex,
    };
  }

  return {
    createVM,
    valToJson: (v) => JSON.stringify(v),
  };
});
