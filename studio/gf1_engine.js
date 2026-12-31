/*
 * gf1_engine.js - Panasonic Lumix DMC-GF1 Venus Engine HD ISP Model,
 * GF1LOOKS.BIN binary codec, and .cube / .xmp hardware fitter.
 *
 * Exact GF1 v1.22 hardware structures (256-byte gf1_look_rec_t):
 *   +0x00 u16 id, u8 group, u8 flags, u8 meta[4]
 *   +0x08 char brand[16]
 *   +0x18 char name[32]
 *   +0x38 u8 canister_pal[8]
 *   +0x40 u8 tone_exp[14] + u16 tone_deltas[28] + u16 pad0  (72B, sum <= 512)
 *   +0x88 s16 matrix_day[8]   [cCr1,cCr2,cCb1,cCb2, gCr1,gCr2,gCb1,gCb2]
 *   +0x98 s16 matrix_warm[8]  [cCr1,cCr2,cCb1,cCb2, gCr1,gCr2,gCb1,gCb2]
 *   +0xA8 s8  hue_day[24]     A[0..11] chroma gain + B[0..11] hue shift
 *   +0xC0 s8  hue_warm[24]    A[0..11] chroma gain + B[0..11] hue shift
 *   +0xD8 char label1[16], char label2[16], u8 pad1[8]
 */
window.GF1Engine = (function () {
  "use strict";

  const MAGIC = 0x4B314647; // "GF1K" LE
  const REC_SIZE = 256;
  const MAX_SLOTS = 63;

  // Generic sRGB / BT.601 neutral fallback (overridden automatically by /api/gf1-ref
  // when launched via GF1_Film_Studio.exe built against your local GF1__122.bin).
  const STD_REF = {
    toneWidths: [7,7,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,9,9,10,10,11,11,12],
    toneDeltas: [24,20,30,28,24,22,20,18,16,16,14,14,13,12,12,11,11,10,10,9,9,16,14,22,18,32,26,41],
    matDay:  [40, 40, 84, 84, 64, 64, 64, 64],
    matWarm: [40, 40, 84, 84, 64, 64, 64, 64],
    hueDayA:  [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0],
    hueDayB:  [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0],
    hueWarmA: [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0],
    hueWarmB: [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0],
  };

  // 12 hardware colour sectors calibrated on real Lumix DMC-GF1 Venus Engine HD:
  //   angle_k = 30*k + 15 deg, A[k]: (64+A)/64 chroma, B[k]: -B*0.55 deg CCW (+B=CW/Yellow, -B=CCW/Teal)
  const SECTORS = [
    { idx: 0,  name: "Indigo",  deg: 15,  color: "#4f46e5" },
    { idx: 1,  name: "Magenta", deg: 45,  color: "#d946ef" },
    { idx: 2,  name: "Rose",    deg: 75,  color: "#f43f5e" },
    { idx: 3,  name: "Red",     deg: 105, color: "#ef4444" },
    { idx: 4,  name: "Orange",  deg: 135, color: "#f97316" },
    { idx: 5,  name: "Yellow",  deg: 165, color: "#eab308" },
    { idx: 6,  name: "Lime",    deg: 195, color: "#84cc16" },
    { idx: 7,  name: "Green",   deg: 225, color: "#22c55e" },
    { idx: 8,  name: "Teal",    deg: 255, color: "#14b8a6" },
    { idx: 9,  name: "Cyan",    deg: 285, color: "#06b6d4" },
    { idx: 10, name: "Sky",     deg: 315, color: "#0ea5e9" },
    { idx: 11, name: "Blue",    deg: 345, color: "#3b82f6" },
  ];

  // CRC-32 (IEEE 802.3) & FNV-1a-32 matching pack_hook.py & sdloader.c
  const CRC_TABLE = new Uint32Array(256);
  for (let i = 0; i < 256; i++) {
    let c = i;
    for (let k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320 ^ (c >>> 1)) : (c >>> 1);
    CRC_TABLE[i] = c >>> 0;
  }

  function crc32(bytes) {
    let c = 0xFFFFFFFF;
    for (let i = 0; i < bytes.length; i++) c = CRC_TABLE[(c ^ bytes[i]) & 0xFF] ^ (c >>> 8);
    return (c ^ 0xFFFFFFFF) >>> 0;
  }

  function fnv1a32(bytes) {
    let h = 0x811C9DC5;
    for (let i = 0; i < bytes.length; i++) {
      h ^= bytes[i];
      h = Math.imul(h, 0x01000193) >>> 0;
    }
    return h >>> 0;
  }

  function clamp(v, lo, hi) { return v < lo ? lo : v > hi ? hi : v; }

  function interp1(x, xs, ys) {
    if (x <= xs[0]) return ys[0];
    const last = xs.length - 1;
    if (x >= xs[last]) return ys[last];
    let lo = 0, hi = last;
    while (lo + 1 < hi) {
      const mid = (lo + hi) >> 1;
      if (xs[mid] <= x) lo = mid; else hi = mid;
    }
    const dx = xs[hi] - xs[lo];
    return dx === 0 ? ys[lo] : ys[lo] + (ys[hi] - ys[lo]) * (x - xs[lo]) / dx;
  }

  function decodeTone(widths, deltas) {
    const xs = [0], ys = [0];
    for (let i = 0; i < 28; i++) {
      xs.push(xs[i] + (1 << widths[i]));
      ys.push(ys[i] + deltas[i]);
    }
    return {
      xs: xs.map(v => v / 16384),
      ys: ys.map(v => v / 512),
    };
  }

  function encodeToneFromFn(fn, widths) {
    const w = widths || STD_REF.toneWidths;
    const xs = [0];
    for (let i = 0; i < 28; i++) xs.push(xs[i] + (1 << w[i]));
    const deltas = new Array(28);
    let acc = 0;
    for (let i = 0; i < 28; i++) {
      const target = Math.round(clamp(fn(xs[i + 1] / 16384), 0, 1) * 512);
      const d = clamp(target - acc, 0, 512 - acc);
      deltas[i] = d;
      acc += d;
    }
    return { widths: w.slice(), deltas };
  }

  // Standard GF1 tone curve evaluator + exact inverse (sRGB -> sensor domain 0..1)
  let _stdCurve = null;
  function getStdTone() {
    if (!_stdCurve) {
      const { xs, ys } = decodeTone(STD_REF.toneWidths, STD_REF.toneDeltas);
      const ux = [xs[0]], uy = [ys[0]];
      for (let i = 1; i < xs.length; i++) {
        if (ys[i] > uy[uy.length - 1]) { ux.push(xs[i]); uy.push(ys[i]); }
      }
      _stdCurve = {
        xs, ys,
        fwd: x => interp1(x, xs, ys),
        inv: y => interp1(y, uy, ux),
      };
    }
    return _stdCurve;
  }

  function setStdRef(ref) {
    if (!ref) return;
    Object.assign(STD_REF, ref);
    _stdCurve = null;
  }

  // ---- Binary GF1LOOKS.BIN Parse & Pack ----
  function readCStr(u8, off, maxLen) {
    let s = "";
    for (let i = 0; i < maxLen; i++) {
      const b = u8[off + i];
      if (b === 0) break;
      if (b >= 32 && b < 127) s += String.fromCharCode(b);
    }
    return s;
  }

  function writeCStr(u8, off, maxLen, str) {
    const clean = (str || "").slice(0, maxLen - 1);
    for (let i = 0; i < maxLen; i++) {
      u8[off + i] = i < clean.length ? (clean.charCodeAt(i) & 0x7F) : 0;
    }
  }

  function parseLooksBin(arrayBuffer) {
    const u8 = new Uint8Array(arrayBuffer);
    const dv = new DataView(arrayBuffer);
    if (u8.length < 32) throw new Error("File too small to be GF1LOOKS.BIN");
    const magic = dv.getUint32(0, true);
    const version = dv.getUint16(4, true);
    const recSize = dv.getUint16(6, true);
    const count = dv.getUint32(8, true);
    const hdrCrc = dv.getUint32(12, true);
    const hdrFnv = dv.getUint32(16, true);
    if (magic !== MAGIC) throw new Error("Invalid magic (expected GF1K)");
    if (recSize !== REC_SIZE) throw new Error("Unsupported record size: " + recSize);
    if (32 + count * REC_SIZE !== u8.length) throw new Error("File length mismatch");
    const body = u8.subarray(32);
    if (crc32(body) !== hdrCrc || fnv1a32(body) !== hdrFnv) {
      throw new Error("GF1LOOKS.BIN checksum mismatch (CRC32/FNV1a)");
    }

    const slots = [];
    for (let i = 0; i < count; i++) {
      const base = 32 + i * REC_SIZE;
      const widths = [];
      for (let k = 0; k < 14; k++) {
        const b = u8[base + 0x40 + k];
        widths.push(b & 0xF, (b >> 4) & 0xF);
      }
      const deltas = [];
      for (let k = 0; k < 28; k++) deltas.push(dv.getUint16(base + 0x4E + k * 2, true));

      const matDay = [], matWarm = [];
      for (let k = 0; k < 8; k++) {
        matDay.push(dv.getInt16(base + 0x88 + k * 2, true));
        matWarm.push(dv.getInt16(base + 0x98 + k * 2, true));
      }
      const hueDayA = [], hueDayB = [], hueWarmA = [], hueWarmB = [];
      for (let k = 0; k < 12; k++) {
        hueDayA.push(dv.getInt8(base + 0xA8 + k));
        hueDayB.push(dv.getInt8(base + 0xB4 + k));
        hueWarmA.push(dv.getInt8(base + 0xC0 + k));
        hueWarmB.push(dv.getInt8(base + 0xCC + k));
      }
      const canisterPal = Array.from(u8.subarray(base + 0x38, base + 0x40));
      slots.push({
        id: dv.getUint16(base + 0, true),
        group: u8[base + 2],
        flags: u8[base + 3],
        meta: Array.from(u8.subarray(base + 4, base + 8)),
        brand: readCStr(u8, base + 0x08, 16),
        name: readCStr(u8, base + 0x18, 32),
        canisterPal,
        toneWidths: widths,
        toneDeltas: deltas,
        matDay,
        matWarm,
        hueDayA,
        hueDayB,
        hueWarmA,
        hueWarmB,
        label1: readCStr(u8, base + 0xD8, 16),
        label2: readCStr(u8, base + 0xE8, 16),
        modified: false,
      });
    }
    return { version, slots };
  }

  function packLooksBin(slots) {
    const count = Math.min(MAX_SLOTS, slots.length);
    const total = 32 + count * REC_SIZE;
    const buf = new ArrayBuffer(total);
    const u8 = new Uint8Array(buf);
    const dv = new DataView(buf);

    for (let i = 0; i < count; i++) {
      const s = slots[i];
      const base = 32 + i * REC_SIZE;
      dv.setUint16(base + 0, s.id ?? i, true);
      u8[base + 2] = s.group ?? 0;
      u8[base + 3] = s.flags ?? 0;
      for (let k = 0; k < 4; k++) u8[base + 4 + k] = (s.meta && s.meta[k]) || 0;
      writeCStr(u8, base + 0x08, 16, s.brand || "Custom");
      writeCStr(u8, base + 0x18, 32, s.name || ("Look " + (i + 1)));
      for (let k = 0; k < 8; k++) u8[base + 0x38 + k] = (s.canisterPal && s.canisterPal[k]) || 0;

      // Tone curve (enforce sum <= 512 safety guard)
      const w = s.toneWidths || STD_REF.toneWidths;
      for (let k = 0; k < 14; k++) {
        u8[base + 0x40 + k] = ((w[2 * k] & 0xF) | ((w[2 * k + 1] & 0xF) << 4));
      }
      let acc = 0;
      for (let k = 0; k < 28; k++) {
        const d = clamp(Math.round(s.toneDeltas[k] || 0), 0, 512 - acc);
        dv.setUint16(base + 0x4E + k * 2, d, true);
        acc += d;
      }
      dv.setUint16(base + 0x86, 0, true);

      for (let k = 0; k < 8; k++) {
        dv.setInt16(base + 0x88 + k * 2, clamp(Math.round(s.matDay[k] || 0), -512, 512), true);
        dv.setInt16(base + 0x98 + k * 2, clamp(Math.round(s.matWarm[k] || 0), -512, 512), true);
      }
      for (let k = 0; k < 12; k++) {
        dv.setInt8(base + 0xA8 + k, clamp(Math.round(s.hueDayA[k] || 0), -64, 96));
        dv.setInt8(base + 0xB4 + k, clamp(Math.round(s.hueDayB[k] || 0), -64, 64));
        dv.setInt8(base + 0xC0 + k, clamp(Math.round(s.hueWarmA[k] || 0), -64, 96));
        dv.setInt8(base + 0xCC + k, clamp(Math.round(s.hueWarmB[k] || 0), -64, 64));
      }
      writeCStr(u8, base + 0xD8, 16, s.label1 || (s.name || "").slice(0, 6).toUpperCase());
      writeCStr(u8, base + 0xE8, 16, s.label2 || "");
    }

    const body = u8.subarray(32);
    const c = crc32(body);
    const f = fnv1a32(body);
    dv.setUint32(0, MAGIC, true);
    dv.setUint16(4, 1, true);
    dv.setUint16(6, REC_SIZE, true);
    dv.setUint32(8, count, true);
    dv.setUint32(12, c, true);
    dv.setUint32(16, f, true);
    return { bytes: u8, crc32: c, fnv1a: f, count };
  }

  function cloneSlot(s) {
    return {
      ...s,
      meta: (s.meta || [0,0,0,0]).slice(),
      canisterPal: (s.canisterPal || [0,0,0,0,0,0,0,0]).slice(),
      toneWidths: s.toneWidths.slice(),
      toneDeltas: s.toneDeltas.slice(),
      matDay: s.matDay.slice(),
      matWarm: s.matWarm.slice(),
      hueDayA: s.hueDayA.slice(),
      hueDayB: s.hueDayB.slice(),
      hueWarmA: s.hueWarmA.slice(),
      hueWarmB: s.hueWarmB.slice(),
    };
  }

  function makeNeutralSlot(id, brand, name, l1, l2) {
    return {
      id, group: 0, flags: 0, meta: [0,0,0,0],
      brand: brand || "Custom", name: name || ("Film " + (id + 1)),
      canisterPal: [0,0,0,0,0,0,0,0],
      toneWidths: STD_REF.toneWidths.slice(),
      toneDeltas: STD_REF.toneDeltas.slice(),
      matDay: STD_REF.matDay.slice(),
      matWarm: STD_REF.matWarm.slice(),
      hueDayA: STD_REF.hueDayA.slice(),
      hueDayB: STD_REF.hueDayB.slice(),
      hueWarmA: STD_REF.hueWarmA.slice(),
      hueWarmB: STD_REF.hueWarmB.slice(),
      label1: l1 || "CUSTOM", label2: l2 || String(id + 1),
      modified: false,
    };
  }

  // ---- Exact GF1 Matrix Algebra ----
  // Hardware half-axis matrix:
  //   Cr = (gCr/128) * [ (R-G) - (cCr/256)*(B-G) ]
  //   Cb = (gCb/128) * [ (B-G) - (cCb/256)*(R-G) ]
  function mat8To2x2(m, half) {
    const cCr = m[half], cCb = m[2 + half], gCr = m[4 + half], gCb = m[6 + half];
    const ar = gCr / 128, ab = -ar * (cCr / 256);
    const bb = gCb / 128, br = -bb * (cCb / 256);
    // Maps [B-G, R-G] -> [Cb, Cr]
    return [[bb, br], [ab, ar]];
  }

  function inv2x2(M) {
    const det = M[0][0] * M[1][1] - M[0][1] * M[1][0];
    if (Math.abs(det) < 1e-6) return [[0, 0], [0, 0]];
    return [[M[1][1] / det, -M[0][1] / det], [-M[1][0] / det, M[0][0] / det]];
  }

  function mul2x2(A, B) {
    return [
      [A[0][0]*B[0][0] + A[0][1]*B[1][0], A[0][0]*B[0][1] + A[0][1]*B[1][1]],
      [A[1][0]*B[0][0] + A[1][1]*B[1][0], A[1][0]*B[0][1] + A[1][1]*B[1][1]],
    ];
  }

  function composeGf1Matrix(Fpos, Fneg, stdMat8) {
    const out = new Array(8).fill(0);
    for (let half = 0; half < 2; half++) {
      const F = half === 0 ? Fpos : Fneg;
      if (Math.abs(F[0][0]) + Math.abs(F[0][1]) + Math.abs(F[1][0]) + Math.abs(F[1][1]) < 1e-5) {
        continue;
      }
      const Mstd = mat8To2x2(stdMat8, half);
      const Mnew = mul2x2(F, Mstd);
      const bp_b = Mnew[0][0], bp_r = Mnew[0][1];
      const ap_b = Mnew[1][0], ap_r = Mnew[1][1];
      out[half]     = clamp(Math.round(-(ap_b / Math.max(ap_r, 0.05)) * 256), -128, 128);
      out[2 + half] = clamp(Math.round(-(bp_r / Math.max(bp_b, 0.05)) * 256), -128, 128);
      out[4 + half] = clamp(Math.round(ap_r * 128), 0, 200);
      out[6 + half] = clamp(Math.round(bp_b * 128), 0, 200);
    }
    return out;
  }

  function isSlotMono(slot) {
    return (slot.matDay[4] === 0 && slot.matDay[5] === 0 && slot.matDay[6] === 0 && slot.matDay[7] === 0);
  }

  // ---- Real-Time GF1 Venus Engine HD Preview Processor ----
  // Evaluates Tone Curve + Day/Warm Matrix Delta + 12-Sector Hue/Chroma Delta on ImageData.
  function buildToneLUT256(slot) {
    const std = getStdTone();
    const { xs, ys } = decodeTone(slot.toneWidths, slot.toneDeltas);
    const lut = new Float32Array(256);
    for (let i = 0; i < 256; i++) {
      const srgb = i / 255;
      const sensor = std.inv(srgb);
      lut[i] = clamp(interp1(sensor, xs, ys), 0, 1);
    }
    return lut;
  }

  function applyLookToImageData(srcData, dstData, slot, opts) {
    const mixWarm = clamp((opts && opts.warmBlend) ?? 0.0, 0, 1); // 0=Day, 0.5=Mixed, 1=Warm
    const splitX = (opts && opts.splitRatio != null) ? opts.splitRatio : 0.0;
    const width = opts.width, height = opts.height;
    const lumaBoost = (opts && opts.lumaOffset) || null; // optional 12-sector preview hint

    const toneLut = buildToneLUT256(slot);
    const mono = isSlotMono(slot);

    // Blend active & standard matrices between Day and Warm
    const mAct = new Array(8), mStd = new Array(8);
    for (let k = 0; k < 8; k++) {
      mAct[k] = slot.matDay[k] * (1 - mixWarm) + slot.matWarm[k] * mixWarm;
      mStd[k] = STD_REF.matDay[k] * (1 - mixWarm) + STD_REF.matWarm[k] * mixWarm;
    }

    // Relative 2x2 chroma matrices F = M_act @ M_std^-1 for half 0 & half 1
    const F0 = mono ? [[0,0],[0,0]] : mul2x2(mat8To2x2(mAct, 0), inv2x2(mat8To2x2(mStd, 0)));
    const F1 = mono ? [[0,0],[0,0]] : mul2x2(mat8To2x2(mAct, 1), inv2x2(mat8To2x2(mStd, 1)));

    // 12-sector delta chroma scale & hue angle shift relative to GF1 Standard
    const dSat = new Float32Array(12);
    const dHueRad = new Float32Array(12);
    for (let k = 0; k < 12; k++) {
      const aAct = slot.hueDayA[k] * (1 - mixWarm) + slot.hueWarmA[k] * mixWarm;
      const aStd = STD_REF.hueDayA[k] * (1 - mixWarm) + STD_REF.hueWarmA[k] * mixWarm;
      const bAct = slot.hueDayB[k] * (1 - mixWarm) + slot.hueWarmB[k] * mixWarm;
      const bStd = STD_REF.hueDayB[k] * (1 - mixWarm) + STD_REF.hueWarmB[k] * mixWarm;
      // Calibrated on real GF1: A=-64 -> 0% chroma; +B rotates CW (-angle), -B rotates CCW (+angle)
      dSat[k] = clamp((1 + aAct / 64) / Math.max(0.15, 1 + aStd / 64), 0, 2.4);
      dHueRad[k] = (-(bAct - bStd) * 0.55) * (Math.PI / 180);
    }

    const histR = new Uint32Array(64), histG = new Uint32Array(64), histB = new Uint32Array(64), histY = new Uint32Array(64);
    const splitCol = Math.floor(width * splitX);
    const src = srcData.data, dst = dstData.data;
    const TWO_PI = Math.PI * 2;

    for (let y = 0; y < height; y++) {
      const rowOff = y * width * 4;
      for (let x = 0; x < width; x++) {
        const p = rowOff + x * 4;
        const r0 = src[p], g0 = src[p + 1], b0 = src[p + 2];

        if (x < splitCol) {
          dst[p] = r0; dst[p + 1] = g0; dst[p + 2] = b0; dst[p + 3] = 255;
          continue;
        }

        // 1. Apply GF1 70-byte Tone Curve on luma while preserving relative chroma ratio
        const yIn = 0.299 * r0 + 0.587 * g0 + 0.114 * b0;
        const yi = clamp(Math.round(yIn), 0, 255);
        const yOut = toneLut[yi];

        if (mono) {
          const v = clamp(Math.round(yOut * 255), 0, 255);
          dst[p] = v; dst[p + 1] = v; dst[p + 2] = v; dst[p + 3] = 255;
          const b64 = v >> 2;
          histR[b64]++; histG[b64]++; histB[b64]++; histY[b64]++;
          continue;
        }

        // 2. Extract BT.601 Cb, Cr and scale slightly with tone contrast slope
        const rN = r0 / 255, gN = g0 / 255, bN = b0 / 255;
        const yN = yIn / 255;
        let cb = (bN - yN) / 1.772;
        let cr = (rN - yN) / 1.402;

        // Apply half-axis GF1 relative colour matrix F0 (positive) / F1 (negative)
        const Fcb = cb >= 0 ? F0[0] : F1[0];
        const Fcr = cr >= 0 ? F0[1] : F1[1];
        let cb1 = Fcb[0] * cb + Fcb[1] * cr;
        let cr1 = Fcr[0] * cb + Fcr[1] * cr;

        // 3. Apply 12-Sector GF1 Hue/Chroma table (smooth circular interpolation)
        const ch = Math.hypot(cb1, cr1);
        let yFinal = yOut;
        if (ch > 0.002) {
          let ang = Math.atan2(cr1, cb1);
          if (ang < 0) ang += TWO_PI;
          let shifted = ang - (15 * Math.PI / 180);
          if (shifted < 0) shifted += TWO_PI;
          const pos = (shifted / TWO_PI) * 12;
          const i0 = Math.floor(pos) % 12;
          const i1 = (i0 + 1) % 12;
          const frac = pos - Math.floor(pos);
          const sc = dSat[i0] * (1 - frac) + dSat[i1] * frac;
          const dh = dHueRad[i0] * (1 - frac) + dHueRad[i1] * frac;
          const ang2 = ang + dh;
          const ch2 = ch * sc;
          cb1 = ch2 * Math.cos(ang2);
          cr1 = ch2 * Math.sin(ang2);
          if (lumaBoost) {
            const lb = lumaBoost[i0] * (1 - frac) + lumaBoost[i1] * frac;
            yFinal = clamp(yFinal + lb * Math.min(ch * 1.8, 0.35), 0, 1);
          }
        }

        const rOut = clamp(Math.round((yFinal + 1.402 * cr1) * 255), 0, 255);
        const bOut = clamp(Math.round((yFinal + 1.772 * cb1) * 255), 0, 255);
        const gOut = clamp(Math.round(((yFinal - 0.299 * (rOut/255) - 0.114 * (bOut/255)) / 0.587) * 255), 0, 255);

        dst[p] = rOut; dst[p + 1] = gOut; dst[p + 2] = bOut; dst[p + 3] = 255;
        histR[rOut >> 2]++; histG[gOut >> 2]++; histB[bOut >> 2]++;
        histY[clamp(Math.round(yFinal * 63), 0, 63)]++;
      }
    }
    return { histR, histG, histB, histY };
  }

  // ---- Parametric Tone + Colour Modifiers onto GF1 Hardware ----
  function shapeToneCurve(params, baseCurveFn) {
    const {
      exposure = 0, contrast = 1.0, pivot = 0.45,
      blacks = 0, shadows = 0, midtones = 1.0, highlights = 0, whites = 1.0,
      knots = null, // optional array of 7 knot offsets at x = 0, 1/6, ..., 1
    } = params;
    const std = getStdTone();
    const baseFn = baseCurveFn || (x => std.fwd(x));
    const evGain = Math.pow(2, exposure * 0.55);

    return function (xSensor) {
      let y = clamp(baseFn(xSensor), 0, 1);
      // Exposure
      if (exposure !== 0) y = clamp(1 - Math.pow(1 - clamp(y * evGain, 0, 1), 1) , 0, 1);
      // Midtone gamma
      if (midtones !== 1.0 && y > 0) y = Math.pow(y, 1 / midtones);
      // Contrast around pivot
      if (contrast !== 1.0) {
        y = y < pivot
          ? pivot * Math.pow(Math.max(y, 1e-6) / pivot, contrast)
          : 1 - (1 - pivot) * Math.pow(Math.max(1 - y, 0) / (1 - pivot), contrast);
      }
      // Shadows (toe)
      if (shadows !== 0 && y < 0.35) {
        y = 0.35 * Math.pow(Math.max(y, 1e-6) / 0.35, Math.pow(2, -shadows * 0.65));
      }
      // Highlights (shoulder rolloff)
      if (highlights !== 0 && y > 0.58) {
        const t = (y - 0.58) / 0.42;
        y = 0.58 + 0.42 * (t + highlights * 0.35 * t * (1 - t) * (1 - t) * 2.2);
      }
      // Blacks (lift) & Whites (ceiling)
      y = blacks + (whites - blacks) * y;
      // Optional interactive knot offsets
      if (knots && knots.length >= 2) {
        const kx = knots.map((_, i) => i / (knots.length - 1));
        y += interp1(clamp(y, 0, 1), kx, knots);
      }
      return clamp(y, 0, 1);
    };
  }

  function buildMatrixFromControls(ctrl, stdMat8) {
    if (ctrl.mono) return [0, 0, 0, 0, 0, 0, 0, 0];
    const sat = (ctrl.sat ?? 100) / 100;
    const rad = ((ctrl.hue ?? 0) * Math.PI) / 180;
    const c = Math.cos(rad), s = Math.sin(rad);

    // Warmth shifts Cr+ / Cb- vs Cr- / Cb+, Tint shifts Cr/Cb asymmetry
    const warm = (ctrl.warmth ?? 0) / 100; // -1..+1
    const tint = (ctrl.tint ?? 0) / 100;   // -1..+1
    const crP = (ctrl.crPos ?? 100) / 100;
    const crN = (ctrl.crNeg ?? 100) / 100;
    const cbP = (ctrl.cbPos ?? 100) / 100;
    const cbN = (ctrl.cbNeg ?? 100) / 100;
    const xRB = (ctrl.crossRB ?? 0) / 100; // -0.5..+0.5
    const xBR = (ctrl.crossBR ?? 0) / 100;

    // Positive half-axis (Cr+, Cb+) and Negative half-axis (Cr-, Cb-)
    const gCbP = sat * cbP * (1 - warm * 0.25) * (1 + tint * 0.12);
    const gCbN = sat * cbN * (1 + warm * 0.28) * (1 - tint * 0.12);
    const gCrP = sat * crP * (1 + warm * 0.28) * (1 + tint * 0.22);
    const gCrN = sat * crN * (1 - warm * 0.22) * (1 - tint * 0.25);

    const Fpos = [
      [gCbP * (c + xBR * 0.4), gCbP * (-s + xBR * 0.5)],
      [gCrP * (s + xRB * 0.5), gCrP * (c + xRB * 0.4)],
    ];
    const Fneg = [
      [gCbN * (c + xBR * 0.4), gCbN * (-s + xBR * 0.5)],
      [gCrN * (s + xRB * 0.5), gCrN * (c + xRB * 0.4)],
    ];
    return composeGf1Matrix(Fpos, Fneg, stdMat8);
  }

  // ---- Generic RGB Function -> Exact GF1 Hardware Fitter (for .cube & .xmp) ----
  function solve3x3(A, b) {
    const M = A.map((row, i) => row.concat([b[i]]));
    for (let col = 0; col < 3; col++) {
      let piv = col;
      for (let r = col + 1; r < 3; r++) if (Math.abs(M[r][col]) > Math.abs(M[piv][col])) piv = r;
      const tmp = M[col]; M[col] = M[piv]; M[piv] = tmp;
      const d = M[col][col];
      if (Math.abs(d) < 1e-10) return [1, 0, 0];
      for (let j = col; j < 4; j++) M[col][j] /= d;
      for (let r = 0; r < 3; r++) {
        if (r === col) continue;
        const f = M[r][col];
        for (let j = col; j < 4; j++) M[r][j] -= f * M[col][j];
      }
    }
    return [M[0][3], M[1][3], M[2][3]];
  }

  function rgbToYcc(r, g, b) {
    const y = 0.299 * r + 0.587 * g + 0.114 * b;
    return [y, (b - y) / 1.772, (r - y) / 1.402];
  }

  function fitRgbFnToGf1(fnRgb, strength = 1.0) {
    const std = getStdTone();
    const evalBlended = (r, g, b) => {
      const o = fnRgb(r, g, b);
      if (strength >= 0.999) return o;
      return [
        r + (o[0] - r) * strength,
        g + (o[1] - g) * strength,
        b + (o[2] - b) * strength,
      ];
    };

    // 1. Tone Curve from 129-point neutral greyscale ramp
    const greys = [], gy = [];
    for (let i = 0; i <= 128; i++) {
      const v = i / 128;
      greys.push(v);
      const o = evalBlended(v, v, v);
      gy.push(clamp(0.299 * o[0] + 0.587 * o[1] + 0.114 * o[2], 0, 1));
    }
    // Enforce monotone non-decreasing for valid GF1 delta encoding
    for (let i = 1; i < gy.length; i++) if (gy[i] < gy[i - 1]) gy[i] = gy[i - 1];
    const toneEnc = encodeToneFromFn(x => interp1(std.fwd(x), greys, gy), STD_REF.toneWidths);

    // 2. Sample 3D chroma grid -> fit 2x2 chroma matrix F + detect monochrome
    const A = [[0,0,0],[0,0,0],[0,0,0]];
    const bb = [0,0,0], br = [0,0,0];
    let maxOutCh = 0;
    const ys = [0.28, 0.50, 0.72];
    const rs = [0.12, 0.24, 0.36];
    for (const y of ys) {
      for (const radSc of rs) {
        for (let deg = 0; deg < 360; deg += 10) {
          const rad = (deg * Math.PI) / 180;
          const cbIn = radSc * Math.cos(rad), crIn = radSc * Math.sin(rad);
          const r = y + 1.402 * crIn;
          const b = y + 1.772 * cbIn;
          const g = (y - 0.299 * r - 0.114 * b) / 0.587;
          if (r < 0.02 || r > 0.98 || g < 0.02 || g > 0.98 || b < 0.02 || b > 0.98) continue;
          const out = evalBlended(r, g, b);
          const [, cbOut, crOut] = rgbToYcc(out[0], out[1], out[2]);
          const chOut = Math.hypot(cbOut, crOut);
          if (chOut > maxOutCh) maxOutCh = chOut;
          const w = Math.sqrt(Math.hypot(cbIn, crIn) + 0.05);
          const x = [cbIn, crIn, 1.0];
          for (let i = 0; i < 3; i++) {
            for (let j = 0; j < 3; j++) A[i][j] += w * x[i] * x[j];
            bb[i] += w * x[i] * cbOut;
            br[i] += w * x[i] * crOut;
          }
        }
      }
    }

    const isMono = maxOutCh < 0.018;
    let matDay, matWarm, hueDayA, hueDayB, hueWarmA, hueWarmB, F;

    if (isMono) {
      F = [[0,0],[0,0]];
      matDay = [0,0,0,0,0,0,0,0];
      matWarm = [0,0,0,0,0,0,0,0];
      hueDayA = new Array(12).fill(0);
      hueDayB = new Array(12).fill(0);
      hueWarmA = new Array(12).fill(0);
      hueWarmB = new Array(12).fill(0);
    } else {
      const kb = solve3x3(A, bb);
      const kr = solve3x3(A, br);
      F = [[kb[0], kb[1]], [kr[0], kr[1]]];
      matDay = composeGf1Matrix(F, F, STD_REF.matDay);
      matWarm = composeGf1Matrix(F, F, STD_REF.matWarm);

      // 3. Measure residual 12-sector saturation & hue error AFTER matrix F -> map to GF1 A[0..11], B[0..11]!
      hueDayA = STD_REF.hueDayA.slice();
      hueDayB = STD_REF.hueDayB.slice();
      hueWarmA = STD_REF.hueWarmA.slice();
      hueWarmB = STD_REF.hueWarmB.slice();

      for (let sec = 0; sec < 12; sec++) {
        const deg = sec * 30 + 15;
        const rad = (deg * Math.PI) / 180;
        let sumSatRatio = 0, sumHueDiff = 0, cnt = 0;
        for (const y of [0.38, 0.52, 0.66]) {
          for (const radSc of [0.16, 0.26]) {
            const cbIn = radSc * Math.cos(rad), crIn = radSc * Math.sin(rad);
            const r = y + 1.402 * crIn, b = y + 1.772 * cbIn;
            const g = (y - 0.299 * r - 0.114 * b) / 0.587;
            if (r < 0.02 || r > 0.98 || g < 0.02 || g > 0.98 || b < 0.02 || b > 0.98) continue;

            // Matrix-predicted chroma
            const cbPred = F[0][0] * cbIn + F[0][1] * crIn;
            const crPred = F[1][0] * cbIn + F[1][1] * crIn;
            const chPred = Math.hypot(cbPred, crPred);
            if (chPred < 0.02) continue;

            const out = evalBlended(r, g, b);
            const [, cbOut, crOut] = rgbToYcc(out[0], out[1], out[2]);
            const chOut = Math.hypot(cbOut, crOut);
            const satRatio = clamp(chOut / chPred, 0.15, 2.2);
            let dh = (Math.atan2(crOut, cbOut) - Math.atan2(crPred, cbPred)) * (180 / Math.PI);
            while (dh > 180) dh -= 360;
            while (dh < -180) dh += 360;
            sumSatRatio += satRatio;
            sumHueDiff += clamp(dh, -35, 35);
            cnt++;
          }
        }
        if (cnt > 0) {
          const avgRatio = sumSatRatio / cnt;
          const avgDh = sumHueDiff / cnt;
          // Calibrated GF1 hardware: A/64 chroma, -B*0.55 deg CCW hue shift
          const dA_day = Math.round(((1 + STD_REF.hueDayA[sec] / 64) * avgRatio - 1) * 64);
          const dA_warm = Math.round(((1 + STD_REF.hueWarmA[sec] / 64) * avgRatio - 1) * 64);
          const dB = Math.round(-avgDh / 0.55);
          hueDayA[sec] = clamp(dA_day, -64, 96);
          hueWarmA[sec] = clamp(dA_warm, -64, 96);
          hueDayB[sec] = clamp(STD_REF.hueDayB[sec] + dB, -64, 64);
          hueWarmB[sec] = clamp(STD_REF.hueWarmB[sec] + dB, -64, 64);
        }
      }
    }

    // 4. Compute Fit Accuracy Score (RMS RGB error on 64 colour test samples)
    let sqErr = 0, nPts = 0;
    const fittedSlot = {
      toneWidths: toneEnc.widths, toneDeltas: toneEnc.deltas,
      matDay, matWarm, hueDayA, hueDayB, hueWarmA, hueWarmB,
    };
    const toneLut = buildToneLUT256(fittedSlot);
    const Fchk = isMono ? [[0,0],[0,0]] : mul2x2(mat8To2x2(matDay, 0), inv2x2(mat8To2x2(STD_REF.matDay, 0)));
    for (let r = 0.15; r <= 0.85; r += 0.23) {
      for (let g = 0.15; g <= 0.85; g += 0.23) {
        for (let b = 0.15; b <= 0.85; b += 0.23) {
          const tgt = evalBlended(r, g, b);
          const yIn = 0.299 * r + 0.587 * g + 0.114 * b;
          const yOut = toneLut[clamp(Math.round(yIn * 255), 0, 255)];
          let pr, pg, pb;
          if (isMono) { pr = pg = pb = yOut; }
          else {
            const cb = (b - yIn) / 1.772, cr = (r - yIn) / 1.402;
            const cb1 = Fchk[0][0] * cb + Fchk[0][1] * cr;
            const cr1 = Fchk[1][0] * cb + Fchk[1][1] * cr;
            pr = clamp(yOut + 1.402 * cr1, 0, 1);
            pb = clamp(yOut + 1.772 * cb1, 0, 1);
            pg = clamp((yOut - 0.299 * pr - 0.114 * pb) / 0.587, 0, 1);
          }
          sqErr += (tgt[0]-pr)**2 + (tgt[1]-pg)**2 + (tgt[2]-pb)**2;
          nPts += 3;
        }
      }
    }
    const rms = Math.sqrt(sqErr / Math.max(1, nPts));
    const matchPct = clamp(Math.round((1 - rms * 2.2) * 100), 10, 100);

    return {
      toneWidths: toneEnc.widths,
      toneDeltas: toneEnc.deltas,
      matDay, matWarm,
      hueDayA, hueDayB, hueWarmA, hueWarmB,
      isMono, F, rms, matchPct,
    };
  }

  // ---- .CUBE (1D & 3D LUT) Parser ----
  function parseCubeText(text) {
    const lines = text.split(/\r?\n/);
    let title = "Imported LUT";
    let size3D = 0, size1D = 0;
    let dMin = [0, 0, 0], dMax = [1, 1, 1];
    const data = [];

    for (let raw of lines) {
      const line = raw.trim();
      if (!line || line.startsWith("#")) continue;
      if (line.startsWith("TITLE")) {
        const m = line.match(/TITLE\s+"?([^"]+)"?/);
        if (m) title = m[1].trim();
        continue;
      }
      if (line.startsWith("LUT_3D_SIZE")) { size3D = parseInt(line.split(/\s+/)[1], 10); continue; }
      if (line.startsWith("LUT_1D_SIZE")) { size1D = parseInt(line.split(/\s+/)[1], 10); continue; }
      if (line.startsWith("DOMAIN_MIN")) {
        const p = line.split(/\s+/).slice(1).map(Number);
        if (p.length >= 3) dMin = p.slice(0, 3);
        continue;
      }
      if (line.startsWith("DOMAIN_MAX")) {
        const p = line.split(/\s+/).slice(1).map(Number);
        if (p.length >= 3) dMax = p.slice(0, 3);
        continue;
      }
      const parts = line.split(/\s+/);
      if (parts.length >= 3 && !isNaN(Number(parts[0]))) {
        data.push(Number(parts[0]), Number(parts[1]), Number(parts[2]));
      }
    }

    if (size3D > 1 && data.length >= size3D * size3D * size3D * 3) {
      const N = size3D;
      const fn = (r, g, b) => {
        const rn = clamp((r - dMin[0]) / (dMax[0] - dMin[0] || 1), 0, 1) * (N - 1);
        const gn = clamp((g - dMin[1]) / (dMax[1] - dMin[1] || 1), 0, 1) * (N - 1);
        const bn = clamp((b - dMin[2]) / (dMax[2] - dMin[2] || 1), 0, 1) * (N - 1);
        const r0 = Math.floor(rn), r1 = Math.min(N - 1, r0 + 1), fr = rn - r0;
        const g0 = Math.floor(gn), g1 = Math.min(N - 1, g0 + 1), fg = gn - g0;
        const b0 = Math.floor(bn), b1 = Math.min(N - 1, b0 + 1), fb = bn - b0;
        const at = (ri, gi, bi) => {
          // Adobe .cube spec: Red changes fastest, then Green, then Blue
          const idx = ((bi * N + gi) * N + ri) * 3;
          return [data[idx], data[idx + 1], data[idx + 2]];
        };
        const c000 = at(r0,g0,b0), c100 = at(r1,g0,b0), c010 = at(r0,g1,b0), c110 = at(r1,g1,b0);
        const c001 = at(r0,g0,b1), c101 = at(r1,g0,b1), c011 = at(r0,g1,b1), c111 = at(r1,g1,b1);
        const out = [0, 0, 0];
        for (let ch = 0; ch < 3; ch++) {
          const c00 = c000[ch]*(1-fr) + c100[ch]*fr;
          const c10 = c010[ch]*(1-fr) + c110[ch]*fr;
          const c01 = c001[ch]*(1-fr) + c101[ch]*fr;
          const c11 = c011[ch]*(1-fr) + c111[ch]*fr;
          const c0 = c00*(1-fg) + c10*fg;
          const c1 = c01*(1-fg) + c11*fg;
          out[ch] = clamp(c0*(1-fb) + c1*fb, 0, 1);
        }
        return out;
      };
      return { kind: `3D LUT (${N}x${N}x${N})`, title, evalRgb: fn };
    }

    if (size1D > 1 && data.length >= size1D * 3) {
      const N = size1D;
      const fn = (r, g, b) => {
        const vals = [r, g, b];
        return vals.map((v, ch) => {
          const vn = clamp((v - dMin[ch]) / (dMax[ch] - dMin[ch] || 1), 0, 1) * (N - 1);
          const i0 = Math.floor(vn), i1 = Math.min(N - 1, i0 + 1), f = vn - i0;
          return clamp(data[i0*3 + ch]*(1-f) + data[i1*3 + ch]*f, 0, 1);
        });
      };
      return { kind: `1D LUT (${N} pts)`, title, evalRgb: fn };
    }

    throw new Error("Unsupported or incomplete .cube LUT file");
  }

  // ---- .XMP (Lightroom / Camera Raw / Darktable) Parser ----
  function parseXmpText(xml) {
    const numAttr = (name, def = 0) => {
      const m = xml.match(new RegExp(`crs:${name}="([^"]+)"`, "i"));
      return m ? parseFloat(m[1]) : def;
    };
    const strAttr = (name, def = "") => {
      const m = xml.match(new RegExp(`crs:${name}="([^"]+)"`, "i"));
      return m ? m[1] : def;
    };
    const parseCurve = (tag) => {
      const m = xml.match(new RegExp(`<crs:${tag}>([\\s\\S]*?)</crs:${tag}>`, "i"));
      if (!m) return null;
      const pts = [];
      const re = /<rdf:li>\s*([0-9.\-]+)\s*,\s*([0-9.\-]+)\s*<\/rdf:li>/g;
      let mm;
      while ((mm = re.exec(m[1])) !== null) {
        pts.push([parseFloat(mm[1]) / 255, parseFloat(mm[2]) / 255]);
      }
      return pts.length >= 2 ? pts : null;
    };

    const nameMatch = xml.match(/<crs:Name>[\s\S]*?<rdf:li[^>]*>([^<]+)<\/rdf:li>/i);
    const title = nameMatch ? nameMatch[1].trim() : (strAttr("LookName") || "XMP Preset");

    const p = {
      title,
      exposure: numAttr("Exposure2012", 0),
      contrast: numAttr("Contrast2012", 0),
      highlights: numAttr("Highlights2012", 0),
      shadows: numAttr("Shadows2012", 0),
      whites: numAttr("Whites2012", 0),
      blacks: numAttr("Blacks2012", 0),
      saturation: numAttr("Saturation", 0),
      vibrance: numAttr("Vibrance", 0),
      incTemp: numAttr("IncrementalTemperature", 0),
      incTint: numAttr("IncrementalTint", 0),
      mono: strAttr("ConvertToGrayscale", "False").toLowerCase() === "true",
      curveL: parseCurve("ToneCurvePV2012"),
      curveR: parseCurve("ToneCurvePV2012Red"),
      curveG: parseCurve("ToneCurvePV2012Green"),
      curveB: parseCurve("ToneCurvePV2012Blue"),
      splitShadowHue: numAttr("SplitToningShadowHue", numAttr("ColorGradeShadowHue", 0)),
      splitShadowSat: numAttr("SplitToningShadowSaturation", numAttr("ColorGradeShadowSat", 0)),
      splitHighHue: numAttr("SplitToningHighlightHue", numAttr("ColorGradeHighlightHue", 0)),
      splitHighSat: numAttr("SplitToningHighlightSaturation", numAttr("ColorGradeHighlightSat", 0)),
      calRedH: numAttr("RedHue", 0), calRedS: numAttr("RedSaturation", 0),
      calGrnH: numAttr("GreenHue", 0), calGrnS: numAttr("GreenSaturation", 0),
      calBluH: numAttr("BlueHue", 0), calBluS: numAttr("BlueSaturation", 0),
      hsl: [
        { name: "Red",     deg: 90,  h: numAttr("HueAdjustmentRed", 0),     s: numAttr("SaturationAdjustmentRed", 0),     l: numAttr("LuminanceAdjustmentRed", 0) },
        { name: "Orange",  deg: 120, h: numAttr("HueAdjustmentOrange", 0),  s: numAttr("SaturationAdjustmentOrange", 0),  l: numAttr("LuminanceAdjustmentOrange", 0) },
        { name: "Yellow",  deg: 155, h: numAttr("HueAdjustmentYellow", 0),  s: numAttr("SaturationAdjustmentYellow", 0),  l: numAttr("LuminanceAdjustmentYellow", 0) },
        { name: "Green",   deg: 210, h: numAttr("HueAdjustmentGreen", 0),   s: numAttr("SaturationAdjustmentGreen", 0),   l: numAttr("LuminanceAdjustmentGreen", 0) },
        { name: "Aqua",    deg: 265, h: numAttr("HueAdjustmentAqua", 0),    s: numAttr("SaturationAdjustmentAqua", 0),    l: numAttr("LuminanceAdjustmentAqua", 0) },
        { name: "Blue",    deg: 335, h: numAttr("HueAdjustmentBlue", 0),    s: numAttr("SaturationAdjustmentBlue", 0),    l: numAttr("LuminanceAdjustmentBlue", 0) },
        { name: "Purple",  deg: 25,  h: numAttr("HueAdjustmentPurple", 0),  s: numAttr("SaturationAdjustmentPurple", 0),  l: numAttr("LuminanceAdjustmentPurple", 0) },
        { name: "Magenta", deg: 60,  h: numAttr("HueAdjustmentMagenta", 0), s: numAttr("SaturationAdjustmentMagenta", 0), l: numAttr("LuminanceAdjustmentMagenta", 0) },
      ],
    };

    const evalPts = (pts, v) => {
      if (!pts) return v;
      return clamp(interp1(v, pts.map(q => q[0]), pts.map(q => q[1])), 0, 1);
    };

    const evalRgb = (r0, g0, b0) => {
      let r = r0, g = g0, b = b0;
      // Exposure / Contrast / Shadows / Highlights / Blacks / Whites
      const ev = Math.pow(2, p.exposure * 0.45);
      const con = 1 + p.contrast / 130;
      const sh = p.shadows / 100, hi = p.highlights / 100;
      const blk = p.blacks / 450, wht = 1 + p.whites / 450;

      const shapeCh = (v) => {
        let x = clamp(v * ev, 0, 1);
        if (Math.abs(con - 1) > 1e-3) {
          x = x < 0.48
            ? 0.48 * Math.pow(Math.max(x, 1e-6) / 0.48, con)
            : 1 - 0.52 * Math.pow(Math.max(1 - x, 0) / 0.52, con);
        }
        if (sh !== 0 && x < 0.4) x = 0.4 * Math.pow(Math.max(x, 1e-6) / 0.4, Math.pow(2, -sh * 0.6));
        if (hi !== 0 && x > 0.55) {
          const t = (x - 0.55) / 0.45;
          x = 0.55 + 0.45 * (t + hi * 0.35 * t * (1 - t));
        }
        x = clamp(blk + (wht - blk) * x, 0, 1);
        return evalPts(p.curveL, x);
      };

      r = evalPts(p.curveR, shapeCh(r));
      g = evalPts(p.curveG, shapeCh(g));
      b = evalPts(p.curveB, shapeCh(b));

      // Incremental Temp / Tint
      r = clamp(r * (1 + p.incTemp * 0.0022 + p.incTint * 0.0012), 0, 1);
      g = clamp(g * (1 - p.incTint * 0.0020), 0, 1);
      b = clamp(b * (1 - p.incTemp * 0.0024 + p.incTint * 0.0012), 0, 1);

      let [y, cb, cr] = rgbToYcc(r, g, b);
      if (p.mono) return [y, y, y];

      // Global Saturation + Vibrance + Camera Calibration + 8-band HSL
      let ang = Math.atan2(cr, cb) * (180 / Math.PI);
      if (ang < 0) ang += 360;
      let ch = Math.hypot(cb, cr);
      const satK = 1 + p.saturation / 100 + (p.vibrance / 160) * (1 - Math.min(ch * 2.2, 0.8));
      let dh = 0, ds = satK, dl = 0;

      for (const band of p.hsl) {
        if (!band.h && !band.s && !band.l) continue;
        let diff = (ang - band.deg + 540) % 360 - 180;
        const w = Math.exp(-((diff / 34) ** 2));
        dh += w * (band.h * 0.25);
        ds *= 1 + w * (band.s / 130);
        dl += w * (band.l / 400);
      }
      // Calibration primary hue/sat approximate contribution
      if (p.calRedH || p.calBluH || p.calGrnH) {
        const wR = Math.exp(-((((ang - 90 + 540) % 360 - 180) / 55) ** 2));
        const wG = Math.exp(-((((ang - 210 + 540) % 360 - 180) / 55) ** 2));
        const wB = Math.exp(-((((ang - 335 + 540) % 360 - 180) / 55) ** 2));
        dh += wR * p.calRedH * 0.18 + wG * p.calGrnH * 0.18 + wB * p.calBluH * 0.18;
        ds *= 1 + (wR * p.calRedS + wG * p.calGrnS + wB * p.calBluS) / 200;
      }

      const rad2 = ((ang + dh) * Math.PI) / 180;
      ch = clamp(ch * ds, 0, 0.65);
      cb = ch * Math.cos(rad2);
      cr = ch * Math.sin(rad2);
      y = clamp(y + dl, 0, 1);

      // Split toning gentle tint
      if (p.splitShadowSat > 0 || p.splitHighSat > 0) {
        const ws = (1 - y) * (1 - y) * (p.splitShadowSat / 100) * 0.08;
        const wh = y * y * (p.splitHighSat / 100) * 0.08;
        const hs = (p.splitShadowHue * Math.PI) / 180;
        const hh = (p.splitHighHue * Math.PI) / 180;
        cb += ws * Math.cos(hs) + wh * Math.cos(hh);
        cr += ws * Math.sin(hs) + wh * Math.sin(hh);
      }

      const ro = clamp(y + 1.402 * cr, 0, 1);
      const bo = clamp(y + 1.772 * cb, 0, 1);
      const go = clamp((y - 0.299 * ro - 0.114 * bo) / 0.587, 0, 1);
      return [ro, go, bo];
    };

    return { kind: "Lightroom / ACR XMP", title, params: p, evalRgb };
  }

  // Exact canister colour mapping matching src/hook/osd.c get_canister_palette()
  function getCanisterColors(slot) {
    const bw = isSlotMono(slot);
    const b0 = (slot.brand || "")[0] || "";
    const b1 = (slot.brand || "")[1] || "";
    const n0 = (slot.name || "")[0] || "";
    const n1 = (slot.name || "")[1] || "";
    if (bw) {
      if (b0 === "I") return { body: "#c8cdd6", band: "#181a1f", fg: "#111" };
      if (b0 === "K") return { body: "#2c303a", band: "#e5a93c", fg: "#fff" };
      if (b0 === "F" && b1 === "u") return { body: "#2c303a", band: "#2f9e66", fg: "#fff" };
      if (b0 === "A") return { body: "#2c303a", band: "#d94343", fg: "#fff" };
      return { body: "#2c303a", band: "#e6eaf2", fg: "#fff" };
    }
    if (b0 === "K") {
      if (n0 === "P") return { body: "#e8b47c", band: "#e06d2b", fg: "#111" };
      if (n0 === "K" || (n0 === "E" && n1 === "k" && (slot.name || "")[4] === "r")) return { body: "#e06d2b", band: "#e5a93c", fg: "#fff" };
      if (n0 === "V") return { body: "#4b5a73", band: "#e5a93c", fg: "#fff" };
      if ((slot.canisterPal && slot.canisterPal[1] === 7)) return { body: "#efe2c0", band: "#2bb5cc", fg: "#111" };
      return { body: "#e5a93c", band: "#d94343", fg: "#111" };
    }
    if (b0 === "F" && b1 === "u") {
      if (n0 === "V") return { body: "#27995e", band: "#8b4ec7", fg: "#fff" };
      if (n0 === "E" || (n0 === "C" && (slot.name || "")[8] === "C")) return { body: "#1d7d82", band: "#eef2f7", fg: "#fff" };
      if ((n0 === "P" && (slot.name || "")[3] === "v") || n0 === "A" || (n0 === "S" && n1 === "e")) return { body: "#27995e", band: "#2bb5cc", fg: "#fff" };
      return { body: "#62cc94", band: "#eef2f7", fg: "#111" };
    }
    if (b0 === "A") return { body: "#d94343", band: "#e5a93c", fg: "#fff" };
    if (b0 === "C") return n0 === "8" ? { body: "#2b5db8", band: "#e63946", fg: "#fff" } : { body: "#2bb5cc", band: "#e5a93c", fg: "#111" };
    if (b0 === "L") return { body: "#8b4ec7", band: "#e5a93c", fg: "#fff" };
    return { body: "#4b5a73", band: "#2bb5cc", fg: "#fff" };
  }

  return {
    STD_REF, SECTORS, MAX_SLOTS,
    crc32, fnv1a32, clamp, interp1,
    setStdRef, getStdTone, decodeTone, encodeToneFromFn,
    parseLooksBin, packLooksBin, cloneSlot, makeNeutralSlot,
    isSlotMono, buildToneLUT256, applyLookToImageData,
    shapeToneCurve, buildMatrixFromControls, fitRgbFnToGf1,
    parseCubeText, parseXmpText, getCanisterColors,
  };
})();
