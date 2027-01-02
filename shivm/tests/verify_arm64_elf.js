#!/usr/bin/env node
// tests/verify_arm64_elf.js — Strict bit-level ELF64 + ARMv8-A instruction verifier for build/shivm-arm64!
'use strict';
const fs = require('fs');

const buf = fs.readFileSync(process.argv[2]);
if (buf.length < 120) throw new Error('ELF too small');
if (buf[0] !== 0x7f || buf[1] !== 0x45 || buf[2] !== 0x4c || buf[3] !== 0x46) throw new Error('Bad ELF magic');
if (buf[4] !== 2 || buf[5] !== 1 || buf[6] !== 1) throw new Error('Not ELF64 LSB v1');
const e_type = buf.readUInt16LE(16);
const e_machine = buf.readUInt16LE(18);
const e_entry = Number(buf.readBigUInt64LE(24));
const e_phoff = Number(buf.readBigUInt64LE(32));
const e_ehsize = buf.readUInt16LE(52);
const e_phentsize = buf.readUInt16LE(54);
const e_phnum = buf.readUInt16LE(56);
const p_type = buf.readUInt32LE(64);
const p_flags = buf.readUInt32LE(68);
const p_offset = Number(buf.readBigUInt64LE(72));
const p_vaddr = Number(buf.readBigUInt64LE(80));
const p_paddr = Number(buf.readBigUInt64LE(88));
const p_filesz = Number(buf.readBigUInt64LE(96));
const p_memsz = Number(buf.readBigUInt64LE(104));
const p_align = Number(buf.readBigUInt64LE(112));

if (e_type !== 2) throw new Error(`Expected ET_EXEC(2), got ${e_type}`);
if (e_machine !== 183) throw new Error(`Expected EM_AARCH64(183), got ${e_machine}`);
if (e_entry !== 0x00400078) throw new Error(`Bad entry 0x${e_entry.toString(16)}`);
if (e_phoff !== 64 || e_ehsize !== 64 || e_phentsize !== 56 || e_phnum !== 1) throw new Error('Bad ELF header layout');
if (p_type !== 1 || p_flags !== 7 || p_offset !== 0 || p_vaddr !== 0x00400000 || p_paddr !== 0x00400000 || p_align !== 0x1000) {
  throw new Error('Bad PT_LOAD header');
}
if (p_filesz !== buf.length) throw new Error(`p_filesz ${p_filesz} != file len ${buf.length}`);
if (p_memsz < 0x00200000) throw new Error(`p_memsz too small: 0x${p_memsz.toString(16)}`);

const codeBytes = buf.length - 120;
if (codeBytes % 4 !== 0) throw new Error(`AArch64 code not 4-byte aligned: ${codeBytes}`);
const nInsn = codeBytes / 4;

// Strict bitmask validator for every ARMv8-A instruction form emitted by gen_elf_arm64.sva
function checkArm64Insn(w, idx) {
  // Exact fixed encodings
  if (w === 0xd4000001) return 'svc';
  if (w === 0xd65f03c0) return 'ret';
  if (w === 0x93407c00) return 'sxtw';
  if (w === 0x12001c00) return 'and_u8';
  if (w === 0x1b018040) return 'msub';
  if (w === 0x1a9fa7e0 || w === 0x1a9f17e0) return 'cset';
  if (w === 0x9bc47c45 || w === 0x9b047c42 || w === 0x9b037c00 || w === 0xab000042) return 'mul64';
  if (w === 0xb100101f || w === 0xb13ffc1f) return 'cmn64';
  if (w === 0x92800004 || w === 0x9ac22000) return 'mem64';

  // B / BL: (w & 0x7c000000) == 0x14000000
  if (((w & 0x7c000000) >>> 0) === 0x14000000) {
    let imm26 = w & 0x03ffffff;
    if (imm26 & 0x02000000) imm26 -= 0x04000000;
    const tgt = idx + imm26;
    if (tgt < 0 || tgt >= nInsn) throw new Error(`B/BL at insn ${idx} targets OOB ${tgt}`);
    return 'branch';
  }
  // B.cond: (w & 0xff000010) == 0x54000000, cond != 14,15
  if (((w & 0xff000010) >>> 0) === 0x54000000) {
    const cond = w & 0xf;
    if (cond >= 14) throw new Error(`Bad B.cond condition ${cond} at insn ${idx}`);
    let imm19 = (w >>> 5) & 0x7ffff;
    if (imm19 & 0x40000) imm19 -= 0x80000;
    const tgt = idx + imm19;
    if (tgt < 0 || tgt >= nInsn) throw new Error(`B.cond at insn ${idx} targets OOB ${tgt}`);
    return 'branch';
  }
  // MOVZ / MOVK / MOVN (32/64, shift 0 or 16)
  if (((w & 0xffe00000) >>> 0) === 0xd2800000) return 'movz64';
  if (((w & 0xffe00000) >>> 0) === 0xf2a00000) return 'movk64';
  if (((w & 0xffe00000) >>> 0) === 0x52800000) return 'movz32';
  if (((w & 0xffe00000) >>> 0) === 0x12800000) return 'movn32';
  // Pre-indexed LDR Wt, [Xn, #-4]! (MUST have bits[11:10] == 11, NEVER LDUR 00!)
  if (((w & 0xfffffc00) >>> 0) === 0xb85fcc00) return 'pop_preidx';
  // Post-indexed STR Wt, [Xn], #4 (MUST have bits[11:10] == 01!)
  if (((w & 0xfffffc00) >>> 0) === 0xb8004400) return 'push_postidx';
  // Explicitly catch broken LDUR/STUR unscaled forms!
  if (((w & 0xffe00c00) >>> 0) === 0xb8400000 || ((w & 0xffe00c00) >>> 0) === 0xb8000000) {
    throw new Error(`Broken unscaled LDUR/STUR (missing writeback!) at insn ${idx}: 0x${w.toString(16)}`);
  }
  // Unsigned-offset LDR/STR (32/64/byte): 0xb94/0xb90/0xf94/0xf90/0x394/0x390
  const uoff = (w & 0xffc00000) >>> 0;
  if (uoff === 0x39400000) {
    // Reject broken a_chk_b bug: LDRB w<rd>, [x0, #1] (rn==0 && imm12==1) should never occur!
    const rn = (w >>> 5) & 31, imm12 = (w >>> 10) & 4095;
    if (rn === 0 && imm12 === 1) throw new Error(`Broken a_chk_b LDRB [x0, #1] at insn ${idx}: 0x${w.toString(16)}`);
    return 'ldst_uoff';
  }
  if (uoff === 0xb9400000 || uoff === 0xb9000000 || uoff === 0xf9400000 ||
      uoff === 0xf9000000 || uoff === 0x39000000) return 'ldst_uoff';
  // Register-offset LDR/STR/LDRB/STRB (LSL #2 / #3 / #0)
  const roff = (w & 0xffe0fc00) >>> 0;
  if (roff === 0xb8607800 || roff === 0xb8207800 || roff === 0xf8607800 ||
      roff === 0xb8606800 || roff === 0xb8206800 ||
      roff === 0x38606800 || roff === 0x38206800) return 'ldst_reg';
  // ADD/SUB/SUBS immediate (32/64, shift=0): 0x110/0x510/0x710/0x910/0xd10/0xf10
  const ai = (w & 0xffc00000) >>> 0;
  if (ai === 0x11000000 || ai === 0x51000000 || ai === 0x71000000 ||
      ai === 0x91000000 || ai === 0xd1000000 || ai === 0xf1000000) return 'addsub_imm';
  // ADD/SUB/SUBS/AND/ORR/EOR shifted-register (shift=0, imm6=0)
  const ar = (w & 0xffe0fc00) >>> 0;
  if (ar === 0x0b000000 || ar === 0x4b000000 || ar === 0x6b000000 ||
      ar === 0x8b000000 || ar === 0xcb000000 || ar === 0xeb000000 ||
      ar === 0x0a000000 || ar === 0x2a000000 || ar === 0x4a000000 ||
      ar === 0xaa000000) return 'alu_reg';
  // MUL (MADD Wd,Wn,Wm,WZR), SDIV, LSLV, LSRV
  const dp = (w & 0xffe0fc00) >>> 0;
  if (dp === 0x1b007c00 || dp === 0x1ac00c00 || dp === 0x1ac02000 || dp === 0x1ac02400) return 'dp2';

  throw new Error(`Invalid/unrecognized AArch64 instruction at insn ${idx} (off 0x${(120 + idx * 4).toString(16)}): 0x${w.toString(16)}`);
}

let branches = 0, svcs = 0, rets = 0, pops = 0, pushes = 0;
for (let i = 0; i < nInsn; i++) {
  const w = buf.readUInt32LE(120 + i * 4);
  const k = checkArm64Insn(w, i);
  if (k === 'branch') branches++;
  else if (k === 'svc') svcs++;
  else if (k === 'ret') rets++;
  else if (k === 'pop_preidx') pops++;
  else if (k === 'push_postidx') pushes++;
}
if (pops === 0 || pushes === 0) throw new Error(`Expected pre-indexed pops & post-indexed pushes, got pops=${pops}, pushes=${pushes}`);
console.log(`PASS: strict Linux AArch64 ELF64 (${buf.length} bytes, ${nInsn} bit-verified ARMv8-A insns, ${branches} branches, ${pops} pre-idx pops, ${pushes} post-idx pushes, ${svcs} svcs, ${rets} rets)`);
