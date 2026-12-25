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

  function makeWasiStubs(getMem, onStdout) {
    const view = () => new DataView(getMem().buffer);
    const u8 = () => new Uint8Array(getMem().buffer);
    return {
      clock_time_get(clkId, _prec, outPtr) {
        const ms = (clkId === 1 && typeof performance !== 'undefined')
          ? performance.now()
          : Date.now();
        const ns = BigInt(Math.floor(ms)) * 1000000n;
        view().setBigUint64(outPtr, ns, true);
        return 0;
      },
      random_get(bufPtr, bufLen) {
        const dst = u8().subarray(bufPtr, bufPtr + bufLen);
        if (typeof crypto !== 'undefined' && crypto.getRandomValues) {
          for (let off = 0; off < bufLen; off += 65536) {
            crypto.getRandomValues(dst.subarray(off, Math.min(bufLen, off + 65536)));
          }
        } else {
          for (let i = 0; i < bufLen; i++) dst[i] = (Math.random() * 256) | 0;
        }
        return 0;
      },
      fd_write(fd, iovsPtr, iovsLen, nwrittenPtr) {
        const dv = view();
        const bytes = u8();
        let total = 0;
        let text = '';
        for (let i = 0; i < iovsLen; i++) {
          const ptr = dv.getUint32(iovsPtr + i * 8, true);
          const len = dv.getUint32(iovsPtr + i * 8 + 4, true);
          total += len;
          if ((fd === 1 || fd === 2) && len > 0) {
            text += dec.decode(bytes.subarray(ptr, ptr + len));
          }
        }
        dv.setUint32(nwrittenPtr, total, true);
        if (fd === 1 && text && onStdout) onStdout(text);
        return 0;
      },
      fd_read(_fd, _iovs, _len, nreadPtr) { view().setUint32(nreadPtr, 0, true); return 0; },
      fd_close() { return 0; },
      fd_seek(_fd, _off, _whence, newOffPtr) { view().setBigUint64(newOffPtr, 0n, true); return 29; },
      fd_fdstat_get(fd, outPtr) {
        const dv = view();
        dv.setUint8(outPtr, fd <= 2 ? 2 : 4);
        dv.setUint16(outPtr + 2, 0, true);
        dv.setBigUint64(outPtr + 8, 0n, true);
        dv.setBigUint64(outPtr + 16, 0n, true);
        return 0;
      },
      fd_fdstat_set_flags() { return 0; },
      fd_prestat_get() { return 8; }, // EBADF (no host dirs!)
      fd_prestat_dir_name() { return 8; },
      fd_filestat_get() { return 8; },
      fd_readdir() { return 8; },
      path_open() { return 44; }, // ENOENT
      path_filestat_get() { return 44; },
      path_filestat_set_times() { return 63; },
      path_create_directory() { return 63; },
      path_unlink_file() { return 63; },
      path_remove_directory() { return 63; },
      path_rename() { return 63; },
      path_symlink() { return 63; },
      path_readlink() { return 44; },
      environ_sizes_get(cntPtr, bufPtr) {
        const dv = view();
        dv.setUint32(cntPtr, 0, true);
        dv.setUint32(bufPtr, 0, true);
        return 0;
      },
      environ_get() { return 0; },
      args_sizes_get(cntPtr, bufPtr) {
        const dv = view();
        dv.setUint32(cntPtr, 0, true);
        dv.setUint32(bufPtr, 0, true);
        return 0;
      },
      args_get() { return 0; },
      poll_oneoff(_inPtr, _outPtr, _nsub, nevPtr) { view().setUint32(nevPtr, 0, true); return 0; },
      sched_yield() { return 0; },
      proc_exit(code) { throw new Error('shimu.wasm proc_exit(' + code + ')'); },
    };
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

    const imports = {
      env: { memory },
      wasi_snapshot_preview1: makeWasiStubs(() => memory, o.onStdout),
      shimu: {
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

    function vfsSet(path, data) {
      const pU8 = enc.encode(String(path));
      const dU8 = (data instanceof Uint8Array) ? data : enc.encode(String(data));
      const pPtr = writeBytes(pU8);
      const dPtr = writeBytes(dU8);
      ex.shimu_wasm_vfs_set(pPtr, pU8.length, dPtr, dU8.length);
      ex.shimu_wasm_free(pPtr);
      ex.shimu_wasm_free(dPtr);
    }

    function vfsRm(path) {
      const pU8 = enc.encode(String(path));
      const pPtr = writeBytes(pU8);
      ex.shimu_wasm_vfs_rm(pPtr, pU8.length);
      ex.shimu_wasm_free(pPtr);
    }

    if (o.vfs) {
      const entries = (o.vfs instanceof Map) ? o.vfs.entries() : Object.entries(o.vfs);
      for (const [k, v] of entries) vfsSet(k, v);
    }

    function runRaw(code) {
      const cU8 = enc.encode(String(code));
      const cPtr = writeBytes(cU8);
      ex.shimu_wasm_eval(cPtr, cU8.length);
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
