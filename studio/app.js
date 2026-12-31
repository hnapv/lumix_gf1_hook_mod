/*
 * app.js - Interactive UI Controller for Lumix DMC-GF1 Film Hook Studio.
 */
(function () {
  "use strict";
  const E = window.GF1Engine;
  const $ = id => document.getElementById(id);

  const state = {
    slots: [],
    origSlots: [],
    activeIdx: 0,
    filter: "all",
    search: "",
    compareMode: "split", // 'after' | 'split' | 'before'
    splitRatio: 0.5,
    spaceHeld: false,
    warmBlend: 0,         // preview illuminant: 0=Day, 0.5=Mixed, 1=Warm
    matTarget: "both",    // 'both' | 'day' | 'warm'
    hslTarget: "both",
    activeSector: 3,      // default Red (idx 3)
    lumaOffsets: new Array(12).fill(0), // per-sector lightness assist

    // Tone interactive editor state (relative to chosen base curve)
    toneBaseKind: "current",
    toneBaseFn: null,
    toneKnots: [0, 0, 0, 0, 0, 0, 0], // 7 draggable offsets at x=0..1
    dragKnot: -1,

    // Colour parametric controls
    colBaseMatDay: null,
    colBaseMatWarm: null,

    // Last imported .cube / .xmp parsed object (for live strength re-fit)
    lastImport: null,

    // Undo / Redo history (per-action snapshots with smart drag coalescing)
    undoStack: [],
    redoStack: [],
    lastUndoKey: "",
    lastUndoTime: 0,

    // Preview photo buffers
    srcCanvas: document.createElement("canvas"),
    srcImgData: null,
    dstImgData: null,
    renderPending: false,
  };

  function setStatus(msg, warn = false) {
    $("statusLeft").innerHTML = `<span class="${warn ? "status-warn" : "status-ok"}">&#9679;</span> ${msg}`;
  }

  function curSlot() { return state.slots[state.activeIdx]; }

  // ---- Undo / Redo History ----
  const MAX_UNDO = 60;

  function updateUndoButtons() {
    const u = $("btnUndo"), r = $("btnRedo");
    if (!u || !r) return;
    u.disabled = state.undoStack.length === 0;
    r.disabled = state.redoStack.length === 0;
    u.title = state.undoStack.length
      ? `Undo: ${state.undoStack[state.undoStack.length - 1].label} (Ctrl+Z)`
      : "Undo (Ctrl+Z)";
    r.title = state.redoStack.length
      ? `Redo: ${state.redoStack[state.redoStack.length - 1].label} (Ctrl+Y)`
      : "Redo (Ctrl+Y)";
  }

  function pushUndo(label, coalesceKey = "") {
    if (!curSlot()) return;
    const now = Date.now();
    if (coalesceKey && coalesceKey === state.lastUndoKey && (now - state.lastUndoTime) < 650) {
      state.lastUndoTime = now;
      return;
    }
    state.undoStack.push({
      idx: state.activeIdx,
      slot: E.cloneSlot(curSlot()),
      label,
    });
    if (state.undoStack.length > MAX_UNDO) state.undoStack.shift();
    state.redoStack.length = 0;
    state.lastUndoKey = coalesceKey;
    state.lastUndoTime = now;
    updateUndoButtons();
  }

  function clearUndoHistory() {
    state.undoStack.length = 0;
    state.redoStack.length = 0;
    state.lastUndoKey = "";
    state.lastUndoTime = 0;
    updateUndoButtons();
  }

  function performUndo() {
    if (!state.undoStack.length) return;
    const entry = state.undoStack.pop();
    state.redoStack.push({
      idx: entry.idx,
      slot: E.cloneSlot(state.slots[entry.idx]),
      label: entry.label,
    });
    state.slots[entry.idx] = E.cloneSlot(entry.slot);
    state.lastUndoKey = "";
    selectSlot(entry.idx);
    updateUndoButtons();
    setStatus(`Undo: ${entry.label} (${state.undoStack.length} left)`);
  }

  function performRedo() {
    if (!state.redoStack.length) return;
    const entry = state.redoStack.pop();
    state.undoStack.push({
      idx: entry.idx,
      slot: E.cloneSlot(state.slots[entry.idx]),
      label: entry.label,
    });
    state.slots[entry.idx] = E.cloneSlot(entry.slot);
    state.lastUndoKey = "";
    selectSlot(entry.idx);
    updateUndoButtons();
    setStatus(`Redo: ${entry.label}`);
  }

  // ---- Built-in Rich Photographic Test Chart (Skin, Sky, Foliage, ColorChecker, Gradient) ----
  function generateSamplePhoto() {
    const W = 900, H = 600;
    const c = state.srcCanvas;
    c.width = W; c.height = H;
    const ctx = c.getContext("2d");

    // 1. Sky & golden sunset landscape gradient (top half)
    const sky = ctx.createLinearGradient(0, 0, 0, H * 0.54);
    sky.addColorStop(0.0, "#1d4e89");
    sky.addColorStop(0.42, "#5798c9");
    sky.addColorStop(0.78, "#e6c39c");
    sky.addColorStop(1.0, "#f29d63");
    ctx.fillStyle = sky;
    ctx.fillRect(0, 0, W, H * 0.54);

    // Distant teal mountains & lush green hills
    ctx.fillStyle = "#3c5a6d";
    ctx.beginPath();
    ctx.moveTo(0, 325); ctx.lineTo(170, 215); ctx.lineTo(350, 290);
    ctx.lineTo(560, 195); ctx.lineTo(750, 275); ctx.lineTo(900, 225);
    ctx.lineTo(900, 360); ctx.lineTo(0, 360); ctx.closePath(); ctx.fill();

    const hills = ctx.createLinearGradient(0, 260, 0, 400);
    hills.addColorStop(0, "#3b7a48");
    hills.addColorStop(0.6, "#285936");
    hills.addColorStop(1, "#1b3624");
    ctx.fillStyle = hills;
    ctx.beginPath();
    ctx.moveTo(0, 340); ctx.quadraticCurveTo(220, 265, 470, 325);
    ctx.quadraticCurveTo(700, 375, 900, 300); ctx.lineTo(900, 415); ctx.lineTo(0, 415);
    ctx.closePath(); ctx.fill();

    // Warm sun highlight + soft glow
    const sun = ctx.createRadialGradient(690, 120, 8, 690, 120, 130);
    sun.addColorStop(0, "rgba(255,248,225,0.98)");
    sun.addColorStop(0.3, "rgba(255,214,150,0.45)");
    sun.addColorStop(1, "rgba(255,180,100,0)");
    ctx.fillStyle = sun;
    ctx.fillRect(540, 0, 300, 260);

    // 2. Portrait Skin-Tone Spheres (light, medium, deep skin under warm/cool light)
    const skins = [
      { x: 135, y: 155, r: 58, hi: "#ffe1cb", mid: "#dfa483", sh: "#8a523c" },
      { x: 270, y: 155, r: 58, hi: "#f1be96", mid: "#b97a54", sh: "#623721" },
      { x: 405, y: 155, r: 58, hi: "#c48460", mid: "#7c472d", sh: "#381c11" },
    ];
    for (const sk of skins) {
      const g = ctx.createRadialGradient(sk.x - 18, sk.y - 18, 6, sk.x, sk.y, sk.r);
      g.addColorStop(0, sk.hi); g.addColorStop(0.55, sk.mid); g.addColorStop(1, sk.sh);
      ctx.fillStyle = g;
      ctx.beginPath(); ctx.arc(sk.x, sk.y, sk.r, 0, Math.PI * 2); ctx.fill();
    }

    // 3. Darkroom bottom calibration board
    ctx.fillStyle = "#191c22";
    ctx.fillRect(0, 392, W, H - 392);

    // 24-Patch ColorChecker Classic
    const patches = [
      "#735244","#c29682","#627a9d","#576c43","#8580b1","#67bdaa",
      "#d67e2c","#505ba6","#c15a63","#5e3c6c","#9dbc40","#e0a32e",
      "#383d96","#469449","#af363c","#e7c71f","#bb5695","#0885a1",
      "#f3f3f2","#c8c8c8","#a0a0a0","#7a7a79","#555555","#343434",
    ];
    const pw = 62, ph = 36, gx = 28, gy = 408;
    for (let i = 0; i < 24; i++) {
      const col = i % 6, row = Math.floor(i / 6);
      ctx.fillStyle = patches[i];
      ctx.fillRect(gx + col * (pw + 6), gy + row * (ph + 6), pw, ph);
    }

    // Smooth Hue Spectrum + Luma Ramp on right side
    const sx = 456, sy = 408, sw = 416;
    const hueGrad = ctx.createLinearGradient(sx, 0, sx + sw, 0);
    for (let i = 0; i <= 12; i++) hueGrad.addColorStop(i / 12, `hsl(${i * 30}, 82%, 52%)`);
    ctx.fillStyle = hueGrad;
    ctx.fillRect(sx, sy, sw, 56);

    const grayGrad = ctx.createLinearGradient(sx, 0, sx + sw, 0);
    grayGrad.addColorStop(0, "#050505");
    grayGrad.addColorStop(0.5, "#808080");
    grayGrad.addColorStop(1, "#fafafa");
    ctx.fillStyle = grayGrad;
    ctx.fillRect(sx, sy + 68, sw, 44);

    // Subtle step wedges (11 zones)
    for (let z = 0; z < 11; z++) {
      const v = Math.round((z / 10) * 255);
      ctx.fillStyle = `rgb(${v},${v},${v})`;
      ctx.fillRect(sx + z * (sw / 11), sy + 122, sw / 11 - 2, 40);
    }

    loadSourceFromCanvas();
  }

  function loadSourceFromCanvas() {
    const c = state.srcCanvas;
    const ctx = c.getContext("2d");
    state.srcImgData = ctx.getImageData(0, 0, c.width, c.height);
    const pv = $("previewCanvas");
    pv.width = c.width; pv.height = c.height;
    state.dstImgData = pv.getContext("2d").createImageData(c.width, c.height);
    requestRender();
  }

  function loadUserPhotoFile(file) {
    const url = URL.createObjectURL(file);
    const img = new Image();
    img.onload = () => {
      const maxDim = 1080;
      let w = img.naturalWidth, h = img.naturalHeight;
      if (w > maxDim || h > maxDim) {
        const sc = maxDim / Math.max(w, h);
        w = Math.round(w * sc); h = Math.round(h * sc);
      }
      state.srcCanvas.width = w; state.srcCanvas.height = h;
      state.srcCanvas.getContext("2d").drawImage(img, 0, 0, w, h);
      URL.revokeObjectURL(url);
      loadSourceFromCanvas();
      setStatus(`Loaded photo: ${file.name} (${w}x${h})`);
    };
    img.onerror = () => { URL.revokeObjectURL(url); setStatus("Failed to load image", true); };
    img.src = url;
  }

  // ---- Render Preview + Histogram + Tone Curve + Wheel + Canister ----
  function requestRender() {
    if (state.renderPending) return;
    state.renderPending = true;
    requestAnimationFrame(() => {
      state.renderPending = false;
      renderAllVisuals();
    });
  }

  function renderAllVisuals() {
    const slot = curSlot();
    if (!slot || !state.srcImgData) return;

    const split = state.spaceHeld ? 1.0
      : state.compareMode === "before" ? 1.0
      : state.compareMode === "after" ? 0.0
      : state.splitRatio;

    const pv = $("previewCanvas");
    const hist = E.applyLookToImageData(state.srcImgData, state.dstImgData, slot, {
      width: pv.width, height: pv.height,
      warmBlend: state.warmBlend,
      splitRatio: split,
      lumaOffset: state.lumaOffsets,
    });
    pv.getContext("2d").putImageData(state.dstImgData, 0, 0);

    // Split bar HUD
    const showSplit = !state.spaceHeld && state.compareMode === "split";
    $("splitLine").style.display = showSplit ? "block" : "none";
    $("splitLine").style.left = `${(state.splitRatio * 100).toFixed(1)}%`;
    $("tagLeft").style.display = (showSplit || split >= 0.99) ? "block" : "none";
    $("tagRight").style.display = (showSplit || split <= 0.01) ? "block" : "none";
    $("tagRight").textContent = `${slot.brand} ${slot.name}`.trim().toUpperCase();

    drawHistogram(hist);
    drawToneGraph();
    drawWheelGraph();
    drawCanisterCanvas($("hudCanister"), slot, 44, 44);
    drawCanisterCanvas($("canPreviewCanvas"), slot, 140, 168);

    const toneSum = slot.toneDeltas.reduce((a, b) => a + b, 0);
    $("toneSumBadge").textContent = `SUM ${toneSum}/512`;
    $("hudTitle").textContent = `#${String(state.activeIdx + 1).padStart(2, "0")} ${slot.brand} ${slot.name}`;
    $("hudSub").textContent = `${E.isSlotMono(slot) ? "MONOCHROME" : "COLOR"} | Tone ${toneSum}/512 | Day [${slot.matDay.slice(0,4).join(",")} | ${slot.matDay.slice(4).join(",")}]`;
  }

  function drawHistogram(h) {
    const c = $("histCanvas"), ctx = c.getContext("2d");
    const W = c.width, H = c.height;
    ctx.clearRect(0, 0, W, H);
    let mx = 1;
    for (let i = 1; i < 63; i++) {
      if (h.histR[i] > mx) mx = h.histR[i];
      if (h.histG[i] > mx) mx = h.histG[i];
      if (h.histB[i] > mx) mx = h.histB[i];
    }
    const drawCh = (arr, color) => {
      ctx.beginPath();
      ctx.moveTo(0, H);
      for (let i = 0; i < 64; i++) {
        const x = (i / 63) * W;
        const y = H - Math.min(1, arr[i] / mx) * (H - 4);
        ctx.lineTo(x, y);
      }
      ctx.lineTo(W, H);
      ctx.closePath();
      ctx.fillStyle = color;
      ctx.fill();
    };
    ctx.globalCompositeOperation = "lighter";
    drawCh(h.histR, "rgba(239,83,80,0.45)");
    drawCh(h.histG, "rgba(69,196,134,0.45)");
    drawCh(h.histB, "rgba(56,189,248,0.45)");
    ctx.globalCompositeOperation = "source-over";
  }

  function drawToneGraph() {
    const slot = curSlot();
    const c = $("toneCanvas"), ctx = c.getContext("2d");
    const W = c.width, H = c.height, pad = 18;
    ctx.clearRect(0, 0, W, H);

    // Grid
    ctx.strokeStyle = "#222938"; ctx.lineWidth = 1;
    for (let i = 0; i <= 4; i++) {
      const gx = pad + (W - 2*pad) * (i / 4);
      const gy = pad + (H - 2*pad) * (i / 4);
      ctx.beginPath(); ctx.moveTo(gx, pad); ctx.lineTo(gx, H - pad); ctx.stroke();
      ctx.beginPath(); ctx.moveTo(pad, gy); ctx.lineTo(W - pad, gy); ctx.stroke();
    }

    // Diagonal identity (GF1 Standard reference in sRGB -> sRGB space)
    ctx.strokeStyle = "rgba(140,150,170,0.45)";
    ctx.setLineDash([4, 4]);
    ctx.beginPath(); ctx.moveTo(pad, H - pad); ctx.lineTo(W - pad, pad); ctx.stroke();
    ctx.setLineDash([]);

    // Active GF1 70-byte Tone LUT (sRGB in -> GF1 out)
    const lut = E.buildToneLUT256(slot);
    ctx.strokeStyle = "#e5a93c"; ctx.lineWidth = 2.4;
    ctx.beginPath();
    for (let i = 0; i < 256; i++) {
      const x = pad + (i / 255) * (W - 2*pad);
      const y = (H - pad) - lut[i] * (H - 2*pad);
      if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    }
    ctx.stroke();

    // 7 draggable control knots
    for (let k = 0; k < state.toneKnots.length; k++) {
      const t = k / (state.toneKnots.length - 1);
      const idx = Math.round(t * 255);
      const x = pad + t * (W - 2*pad);
      const y = (H - pad) - lut[idx] * (H - 2*pad);
      ctx.fillStyle = (k === state.dragKnot) ? "#fff" : "#e5a93c";
      ctx.strokeStyle = "#111"; ctx.lineWidth = 1.5;
      ctx.beginPath(); ctx.arc(x, y, k === state.dragKnot ? 6 : 4.5, 0, Math.PI * 2);
      ctx.fill(); ctx.stroke();
    }
  }

  function drawWheelGraph() {
    const slot = curSlot();
    const c = $("wheelCanvas"), ctx = c.getContext("2d");
    const W = c.width, H = c.height, cx = W / 2, cy = H / 2, R = 82;
    ctx.clearRect(0, 0, W, H);

    // Concentric rings
    ctx.strokeStyle = "#252c3b"; ctx.lineWidth = 1;
    for (const r of [R * 0.45, R * 0.78, R]) {
      ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.stroke();
    }

    const useWarm = state.hslTarget === "warm";
    const arrA = useWarm ? slot.hueWarmA : slot.hueDayA;
    const arrB = useWarm ? slot.hueWarmB : slot.hueDayB;
    const stdA = useWarm ? E.STD_REF.hueWarmA : E.STD_REF.hueDayA;
    const stdB = useWarm ? E.STD_REF.hueWarmB : E.STD_REF.hueDayB;

    // Standard reference polygon
    ctx.strokeStyle = "rgba(140,150,170,0.4)"; ctx.setLineDash([3, 3]);
    ctx.beginPath();
    for (let k = 0; k < 12; k++) {
      const ang = (k * 30 - 90) * Math.PI / 180;
      const rr = R * 0.68;
      const px = cx + rr * Math.cos(ang), py = cy + rr * Math.sin(ang);
      if (k === 0) ctx.moveTo(px, py); else ctx.lineTo(px, py);
    }
    ctx.closePath(); ctx.stroke(); ctx.setLineDash([]);

    // Active GF1 12-sector distorted polygon
    ctx.beginPath();
    const pts = [];
    for (let k = 0; k < 12; k++) {
      const ratio = E.clamp((1 + arrA[k] / 128) / Math.max(0.25, 1 + stdA[k] / 128), 0.15, 1.55);
      const dhDeg = (arrB[k] - stdB[k]) * 0.45;
      const ang = (k * 30 - 90 + dhDeg) * Math.PI / 180;
      const rr = R * 0.68 * ratio;
      const px = cx + rr * Math.cos(ang), py = cy + rr * Math.sin(ang);
      pts.push({ px, py, k });
      if (k === 0) ctx.moveTo(px, py); else ctx.lineTo(px, py);
    }
    ctx.closePath();
    ctx.fillStyle = "rgba(229,169,60,0.18)";
    ctx.strokeStyle = "#e5a93c"; ctx.lineWidth = 2;
    ctx.fill(); ctx.stroke();

    // Sector nodes
    for (const p of pts) {
      const sec = E.SECTORS[p.k];
      const active = p.k === state.activeSector;
      ctx.fillStyle = sec.color;
      ctx.strokeStyle = active ? "#fff" : "#111";
      ctx.lineWidth = active ? 2.5 : 1.5;
      ctx.beginPath(); ctx.arc(p.px, p.py, active ? 6.5 : 4.5, 0, Math.PI * 2);
      ctx.fill(); ctx.stroke();
    }
  }

  function drawCanisterCanvas(canvas, slot, W, H) {
    const ctx = canvas.getContext("2d");
    ctx.clearRect(0, 0, W, H);
    const pal = E.getCanisterColors(slot);
    const sc = W / 70;
    ctx.save();
    ctx.scale(sc, sc);
    const cx = 10, cy = 8, cw = 46, bh = 52;

    // Top spool hub
    ctx.fillStyle = "#111"; ctx.fillRect(cx + 14, cy, 18, 6);
    ctx.fillStyle = "#cfd6e6"; ctx.fillRect(cx + 15, cy + 1, 16, 5);
    // Top cap
    ctx.fillStyle = "#111"; ctx.fillRect(cx - 1, cy + 6, 48, 5);
    ctx.fillStyle = "#5c6475"; ctx.fillRect(cx, cy + 7, 46, 2);
    // Right film leader
    ctx.fillStyle = "#111"; ctx.fillRect(cx + cw, cy + 18, 6, 36);
    ctx.fillStyle = "#2b303a"; ctx.fillRect(cx + cw + 1, cy + 20, 4, 32);
    ctx.fillStyle = "#c8cdd6";
    for (let s = 0; s < 4; s++) ctx.fillRect(cx + cw + 2, cy + 22 + s * 8, 2, 3);
    // Main body
    const by = cy + 11;
    ctx.fillStyle = pal.body; ctx.fillRect(cx, by, cw, 40);
    ctx.fillStyle = "#111"; ctx.fillRect(cx, by + 40, cw, 1);
    ctx.fillStyle = pal.band; ctx.fillRect(cx, by + 41, cw, 11);
    ctx.fillStyle = "rgba(255,255,255,0.35)"; ctx.fillRect(cx + 2, by, 2, bh);
    ctx.fillStyle = "rgba(0,0,0,0.45)"; ctx.fillRect(cx + cw - 2, by, 2, bh);
    // Bottom cap
    ctx.fillStyle = "#111"; ctx.fillRect(cx - 1, by + bh, 48, 5);
    ctx.fillStyle = "#5c6475"; ctx.fillRect(cx, by + bh + 1, 46, 2);

    if (W >= 100) {
      ctx.fillStyle = pal.fg;
      ctx.font = "bold 8px Consolas, monospace";
      ctx.textAlign = "center";
      ctx.fillText((slot.label1 || "").slice(0, 6).toUpperCase(), cx + cw / 2, by + 18);
      ctx.fillText((slot.label2 || "").slice(0, 6).toUpperCase(), cx + cw / 2, by + 31);
    }
    ctx.restore();
  }

  // ---- Slot List & Selection ----
  function renderSlotList() {
    const list = $("slotList");
    list.innerHTML = "";
    const q = state.search.trim().toLowerCase();
    let shown = 0;
    state.slots.forEach((s, idx) => {
      const mono = E.isSlotMono(s);
      if (state.filter === "color" && mono) return;
      if (state.filter === "bw" && !mono) return;
      if (state.filter === "mod" && !s.modified) return;
      if (q && !`${idx + 1} ${s.brand} ${s.name} ${s.label1} ${s.label2}`.toLowerCase().includes(q)) return;
      shown++;
      const pal = E.getCanisterColors(s);
      const el = document.createElement("div");
      el.className = "slot-item" + (idx === state.activeIdx ? " active" : "");
      el.innerHTML = `
        <span class="slot-num">${String(idx + 1).padStart(2, "0")}</span>
        <div class="slot-can" style="background:${pal.body};--band:${pal.band};"></div>
        <div class="slot-meta">
          <div class="slot-name">${escapeHtml(s.name)}</div>
          <div class="slot-brand">${escapeHtml(s.brand)}</div>
        </div>
        ${s.modified ? '<span class="slot-badge mod">MOD</span>' : (mono ? '<span class="slot-badge bw">B&amp;W</span>' : '')}
      `;
      el.onclick = () => selectSlot(idx);
      list.appendChild(el);
    });
    $("slotCountLbl").textContent = String(shown);

    // Populate "Copy From" dropdown
    const sel = $("selCopyFrom");
    const prev = sel.value;
    sel.innerHTML = state.slots.map((s, i) =>
      `<option value="${i}">#${String(i+1).padStart(2,"0")} ${escapeHtml(s.brand)} ${escapeHtml(s.name)}</option>`
    ).join("");
    if (prev) sel.value = prev;
  }

  function escapeHtml(str) {
    return (str || "").replace(/[&<>"]/g, c => ({ "&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;" }[c]));
  }

  function selectSlot(idx) {
    state.activeIdx = E.clamp(idx, 0, state.slots.length - 1);
    const s = curSlot();
    // Capture current slot's curve & matrix as baseline for non-destructive parametric sliders
    captureToneBaseline("current");
    resetToneSlidersUI();
    captureColourBaseline();
    resetColourSlidersUI();
    state.lumaOffsets.fill(0);
    syncMatrixInputsFromSlot();
    renderSectorControls();
    syncCanisterInputsFromSlot();
    renderSlotList();
    requestRender();
  }

  // ---- Tone Controls ----
  function captureToneBaseline(kind) {
    state.toneBaseKind = kind;
    const s = curSlot();
    const std = E.getStdTone();
    if (kind === "current") {
      const { xs, ys } = E.decodeTone(s.toneWidths, s.toneDeltas);
      state.toneBaseFn = x => E.interp1(x, xs, ys);
    } else if (kind === "std") {
      state.toneBaseFn = x => std.fwd(x);
    } else if (kind === "linear") {
      state.toneBaseFn = x => x;
    } else if (kind === "soft") {
      state.toneBaseFn = E.shapeToneCurve({ contrast: 1.08, pivot: 0.46, shadows: 0.15, highlights: -0.25 }, x => std.fwd(x));
    } else if (kind === "punch") {
      state.toneBaseFn = E.shapeToneCurve({ contrast: 1.28, pivot: 0.44, shadows: -0.2, highlights: -0.15 }, x => std.fwd(x));
    } else if (kind === "matte") {
      state.toneBaseFn = E.shapeToneCurve({ contrast: 1.05, blacks: 0.045, highlights: -0.35, whites: 0.96 }, x => std.fwd(x));
    }
    state.toneKnots = [0, 0, 0, 0, 0, 0, 0];
  }

  function resetToneSlidersUI() {
    $("baseCurveSel").value = state.toneBaseKind;
    $("slExp").value = 0; $("vExp").textContent = "0.00";
    $("slCon").value = 1; $("vCon").textContent = "1.00";
    $("slPiv").value = 0.45; $("vPiv").textContent = "0.45";
    $("slBlk").value = 0; $("vBlk").textContent = "0.00";
    $("slShd").value = 0; $("vShd").textContent = "0.00";
    $("slMid").value = 1; $("vMid").textContent = "1.00";
    $("slHi").value = 0; $("vHi").textContent = "0.00";
    $("slWht").value = 1; $("vWht").textContent = "1.00";
  }

  function applyToneFromSliders(undoLabel) {
    const lbl = (typeof undoLabel === "string") ? undoLabel : "Tone edit";
    pushUndo(lbl, "tone");
    const s = curSlot();
    const p = {
      exposure: parseFloat($("slExp").value),
      contrast: parseFloat($("slCon").value),
      pivot: parseFloat($("slPiv").value),
      blacks: parseFloat($("slBlk").value),
      shadows: parseFloat($("slShd").value),
      midtones: parseFloat($("slMid").value),
      highlights: parseFloat($("slHi").value),
      whites: parseFloat($("slWht").value),
      knots: state.toneKnots,
    };
    $("vExp").textContent = p.exposure.toFixed(2);
    $("vCon").textContent = p.contrast.toFixed(2);
    $("vPiv").textContent = p.pivot.toFixed(2);
    $("vBlk").textContent = p.blacks.toFixed(3);
    $("vShd").textContent = p.shadows.toFixed(2);
    $("vMid").textContent = p.midtones.toFixed(2);
    $("vHi").textContent = p.highlights.toFixed(2);
    $("vWht").textContent = p.whites.toFixed(3);

    const fn = E.shapeToneCurve(p, state.toneBaseFn);
    const enc = E.encodeToneFromFn(fn, s.toneWidths);
    s.toneDeltas = enc.deltas;
    s.modified = true;
    renderSlotList();
    requestRender();
  }

  // ---- Colour Matrix Controls ----
  function captureColourBaseline() {
    const s = curSlot();
    const mono = E.isSlotMono(s);
    state.colBaseMatDay = mono ? E.STD_REF.matDay.slice() : s.matDay.slice();
    state.colBaseMatWarm = mono ? E.STD_REF.matWarm.slice() : s.matWarm.slice();
  }

  function resetColourSlidersUI() {
    const mono = E.isSlotMono(curSlot());
    $("chkMono").checked = mono;
    $("bwFilterRow").style.display = mono ? "flex" : "none";
    $("colourSlidersCard").style.opacity = mono ? "0.45" : "1";
    $("slSat").value = 100; $("vSat").textContent = "100%";
    $("slHue").value = 0; $("vHue").innerHTML = "0&deg;";
    $("slWarm").value = 0; $("vWarm").textContent = "0";
    $("slTint").value = 0; $("vTint").textContent = "0";
    $("slCrP").value = 100; $("vCrP").textContent = "100%";
    $("slCrN").value = 100; $("vCrN").textContent = "100%";
    $("slCbP").value = 100; $("vCbP").textContent = "100%";
    $("slCbN").value = 100; $("vCbN").textContent = "100%";
    $("slXrb").value = 0; $("vXrb").textContent = "0";
    $("slXbr").value = 0; $("vXbr").textContent = "0";
  }

  function applyColourFromSliders(undoLabel) {
    const lbl = (typeof undoLabel === "string") ? undoLabel : "Colour edit";
    pushUndo(lbl, "colour");
    const s = curSlot();
    const mono = $("chkMono").checked;
    $("bwFilterRow").style.display = mono ? "flex" : "none";
    $("colourSlidersCard").style.opacity = mono ? "0.45" : "1";

    const ctrl = {
      mono,
      sat: parseFloat($("slSat").value),
      hue: parseFloat($("slHue").value),
      warmth: parseFloat($("slWarm").value),
      tint: parseFloat($("slTint").value),
      crPos: parseFloat($("slCrP").value),
      crNeg: parseFloat($("slCrN").value),
      cbPos: parseFloat($("slCbP").value),
      cbNeg: parseFloat($("slCbN").value),
      crossRB: parseFloat($("slXrb").value),
      crossBR: parseFloat($("slXbr").value),
    };
    $("vSat").textContent = `${ctrl.sat}%`;
    $("vHue").innerHTML = `${ctrl.hue}&deg;`;
    $("vWarm").textContent = String(ctrl.warmth);
    $("vTint").textContent = String(ctrl.tint);
    $("vCrP").textContent = `${ctrl.crPos}%`;
    $("vCrN").textContent = `${ctrl.crNeg}%`;
    $("vCbP").textContent = `${ctrl.cbPos}%`;
    $("vCbN").textContent = `${ctrl.cbNeg}%`;
    $("vXrb").textContent = String(ctrl.crossRB);
    $("vXbr").textContent = String(ctrl.crossBR);

    if (mono) {
      s.matDay = [0,0,0,0,0,0,0,0];
      s.matWarm = [0,0,0,0,0,0,0,0];
      s.hueDayA.fill(0); s.hueDayB.fill(0);
      s.hueWarmA.fill(0); s.hueWarmB.fill(0);
    } else {
      if (state.matTarget === "both" || state.matTarget === "day") {
        s.matDay = E.buildMatrixFromControls(ctrl, state.colBaseMatDay);
      }
      if (state.matTarget === "both" || state.matTarget === "warm") {
        s.matWarm = E.buildMatrixFromControls(ctrl, state.colBaseMatWarm);
      }
    }
    s.modified = true;
    syncMatrixInputsFromSlot();
    renderSectorControls();
    renderSlotList();
    requestRender();
  }

  function buildMatrixGridInputs() {
    const names = ["cCr1", "cCr2", "cCb1", "cCb2", "gCr1", "gCr2", "gCb1", "gCb2"];
    const makeGrid = (id, field) => {
      const box = $(id);
      box.innerHTML = "";
      names.forEach((nm, k) => {
        const cell = document.createElement("div");
        cell.className = "mat-cell";
        cell.innerHTML = `<span>${nm}</span><input class="num-input" type="number" min="-256" max="256" data-f="${field}" data-k="${k}">`;
        cell.querySelector("input").addEventListener("input", ev => {
          const v = parseInt(ev.target.value, 10);
          if (!isNaN(v)) {
            pushUndo("Hardware Matrix edit", `mat_${field}_${k}`);
            curSlot()[field][k] = E.clamp(v, -256, 256);
            curSlot().modified = true;
            requestRender();
          }
        });
        box.appendChild(cell);
      });
    };
    makeGrid("matDayGrid", "matDay");
    makeGrid("matWarmGrid", "matWarm");
  }

  function syncMatrixInputsFromSlot() {
    const s = curSlot();
    document.querySelectorAll("#matDayGrid input").forEach((inp, k) => { inp.value = s.matDay[k]; });
    document.querySelectorAll("#matWarmGrid input").forEach((inp, k) => { inp.value = s.matWarm[k]; });
  }

  // ---- 12-Sector HSL Controls ----
  function renderSectorControls() {
    const s = curSlot();
    const chips = $("sectorChips");
    chips.innerHTML = "";
    E.SECTORS.forEach(sec => {
      const btn = document.createElement("button");
      btn.className = "sec-chip" + (sec.idx === state.activeSector ? " active" : "");
      btn.innerHTML = `<span class="dot" style="background:${sec.color}"></span>${sec.name.slice(0, 3)}`;
      btn.onclick = () => { state.activeSector = sec.idx; renderSectorControls(); drawWheelGraph(); };
      chips.appendChild(btn);
    });

    const sec = E.SECTORS[state.activeSector];
    const useWarm = state.hslTarget === "warm";
    const curA = useWarm ? s.hueWarmA[sec.idx] : s.hueDayA[sec.idx];
    const curB = useWarm ? s.hueWarmB[sec.idx] : s.hueDayB[sec.idx];
    const curL = Math.round(state.lumaOffsets[sec.idx] * 100);

    const det = $("sectorDetail");
    det.innerHTML = `
      <div class="sidebar-row" style="margin-bottom:2px;">
        <span style="font-weight:700;display:flex;align-items:center;gap:6px;">
          <span style="width:10px;height:10px;border-radius:50%;background:${sec.color};display:inline-block;"></span>
          Sector #${sec.idx + 1}: ${sec.name} (${sec.deg}&deg;)
        </span>
        <button class="btn btn-sm btn-ghost" id="btnResetThisSec">Reset Sector</button>
      </div>
      <div class="srow">
        <label>Hue Shift (B)</label>
        <input type="range" id="slSecB" min="-64" max="64" step="1" value="${curB}">
        <span class="sval" id="vSecB">${curB}</span>
      </div>
      <div class="srow">
        <label>Saturation (A)</label>
        <input type="range" id="slSecA" min="-64" max="96" step="1" value="${curA}">
        <span class="sval" id="vSecA">${curA}</span>
      </div>
      <div class="srow">
        <label title="Preview lightness aid (GF1 hardware natively stores Hue B + Chroma A)">Lightness *</label>
        <input type="range" id="slSecL" min="-50" max="50" step="1" value="${curL}">
        <span class="sval" id="vSecL">${curL}</span>
      </div>
      <div class="hsl-grid" style="margin-top:6px;">
        <div class="hint" style="font-size:10px;">All 12 Sectors Quick Overview (click chip above to edit, or drag directly):</div>
        ${E.SECTORS.map(item => {
          const av = useWarm ? s.hueWarmA[item.idx] : s.hueDayA[item.idx];
          const bv = useWarm ? s.hueWarmB[item.idx] : s.hueDayB[item.idx];
          return `
            <div class="hsl-row">
              <div class="hsl-lbl"><span class="dot" style="background:${item.color}"></span>${item.name.slice(0,4)}</div>
              <div class="mini-ctrl">
                <input type="range" min="-64" max="64" value="${bv}" data-mini="B" data-i="${item.idx}">
                <span>${bv}</span>
              </div>
              <div class="mini-ctrl">
                <input type="range" min="-64" max="96" value="${av}" data-mini="A" data-i="${item.idx}">
                <span>${av}</span>
              </div>
            </div>`;
        }).join("")}
      </div>
    `;

    const setSectorAB = (idx, kind, val) => {
      pushUndo(`12-HSL ${E.SECTORS[idx].name}`, `hsl_${idx}_${kind}`);
      const slot = curSlot();
      if (state.hslTarget === "both" || state.hslTarget === "day") {
        if (kind === "A") slot.hueDayA[idx] = val; else slot.hueDayB[idx] = val;
      }
      if (state.hslTarget === "both" || state.hslTarget === "warm") {
        if (kind === "A") slot.hueWarmA[idx] = val; else slot.hueWarmB[idx] = val;
      }
      slot.modified = true;
      requestRender();
    };

    $("slSecB").oninput = e => { const v = parseInt(e.target.value, 10); $("vSecB").textContent = v; setSectorAB(sec.idx, "B", v); };
    $("slSecA").oninput = e => { const v = parseInt(e.target.value, 10); $("vSecA").textContent = v; setSectorAB(sec.idx, "A", v); };
    $("slSecL").oninput = e => { const v = parseInt(e.target.value, 10); $("vSecL").textContent = v; state.lumaOffsets[sec.idx] = v / 100; requestRender(); };
    $("btnResetThisSec").onclick = () => {
      setSectorAB(sec.idx, "A", E.STD_REF.hueDayA[sec.idx]);
      setSectorAB(sec.idx, "B", E.STD_REF.hueDayB[sec.idx]);
      state.lumaOffsets[sec.idx] = 0;
      renderSectorControls();
    };
    det.querySelectorAll("input[data-mini]").forEach(inp => {
      inp.addEventListener("input", e => {
        const idx = parseInt(e.target.dataset.i, 10);
        const kind = e.target.dataset.mini;
        const v = parseInt(e.target.value, 10);
        e.target.nextElementSibling.textContent = v;
        state.activeSector = idx;
        setSectorAB(idx, kind, v);
      });
    });
  }

  function applyHslPreset(kind) {
    pushUndo(`12-HSL Preset (${kind})`);
    const s = curSlot();
    const dA = new Array(12).fill(0), dB = new Array(12).fill(0);
    if (kind === "kodak") {
      dA[3]=8; dA[4]=14; dA[5]=10; dA[7]=-10; dA[9]=6;
      dB[3]=6; dB[4]=8; dB[5]=-6; dB[7]=-10;
    } else if (kind === "fuji") {
      dA[7]=14; dA[8]=18; dA[9]=14; dA[3]=-6;
      dB[4]=-4; dB[6]=8; dB[7]=14; dB[8]=10; dB[9]=-8;
    } else if (kind === "classicneg") {
      dA[3]=12; dA[4]=-8; dA[5]=-12; dA[7]=-14; dA[8]=10; dA[10]=-10;
      dB[3]=-10; dB[4]=-8; dB[6]=12; dB[7]=16; dB[9]=-10;
    } else if (kind === "vivid") {
      for (let i = 0; i < 12; i++) dA[i] = 22;
      dB[7] = 6; dB[2] = 6;
    } else if (kind === "muted") {
      for (let i = 0; i < 12; i++) dA[i] = -24;
    }
    for (let i = 0; i < 12; i++) {
      s.hueDayA[i] = E.clamp(E.STD_REF.hueDayA[i] + dA[i], -64, 96);
      s.hueDayB[i] = E.clamp(E.STD_REF.hueDayB[i] + dB[i], -64, 64);
      s.hueWarmA[i] = E.clamp(E.STD_REF.hueWarmA[i] + dA[i], -64, 96);
      s.hueWarmB[i] = E.clamp(E.STD_REF.hueWarmB[i] + dB[i], -64, 64);
    }
    s.modified = true;
    renderSectorControls();
    renderSlotList();
    requestRender();
  }

  // ---- Canister Metadata ----
  function syncCanisterInputsFromSlot() {
    const s = curSlot();
    $("inpBrand").value = s.brand || "";
    $("inpName").value = s.name || "";
    $("inpL1").value = s.label1 || "";
    $("inpL2").value = s.label2 || "";
    $("selCanStyle").value = String((s.canisterPal && s.canisterPal[1] === 7) ? 7 : 0);
  }

  // ---- .CUBE & .XMP Importer ----
  function handleImportFile(file) {
    const reader = new FileReader();
    reader.onload = () => {
      try {
        const text = reader.result;
        const lower = file.name.toLowerCase();
        const parsed = lower.endsWith(".xmp") ? E.parseXmpText(text) : E.parseCubeText(text);
        parsed.filename = file.name;
        state.lastImport = parsed;
        applyCurrentImportToSlot();
      } catch (err) {
        setStatus("Import error: " + err.message, true);
        const rep = $("importReport");
        rep.textContent = "ERROR: " + err.message;
        rep.classList.add("show");
      }
    };
    reader.readAsText(file);
  }

  function applyCurrentImportToSlot() {
    if (!state.lastImport) return;
    pushUndo(`Import ${state.lastImport.filename}`, `import_${state.lastImport.filename}`);
    const strength = parseFloat($("slImportStr").value) / 100;
    const fit = E.fitRgbFnToGf1(state.lastImport.evalRgb, strength);
    const s = curSlot();
    s.toneWidths = fit.toneWidths;
    s.toneDeltas = fit.toneDeltas;
    s.matDay = fit.matDay;
    s.matWarm = fit.matWarm;
    s.hueDayA = fit.hueDayA;
    s.hueDayB = fit.hueDayB;
    s.hueWarmA = fit.hueWarmA;
    s.hueWarmB = fit.hueWarmB;
    s.modified = true;

    if ($("chkImportRename").checked) {
      const baseName = (state.lastImport.title || state.lastImport.filename.replace(/\.[^.]+$/, ""))
        .replace(/[_-]+/g, " ").trim().slice(0, 31);
      s.brand = state.lastImport.filename.toLowerCase().endsWith(".xmp") ? "XMP Look" : "LUT Film";
      s.name = baseName || "Imported Look";
      const words = s.name.toUpperCase().split(/\s+/);
      s.label1 = (words[0] || "LUT").slice(0, 6);
      s.label2 = (words[1] || "").slice(0, 6);
    }

    const rep = $("importReport");
    rep.textContent =
      `Source   : ${state.lastImport.filename}\n` +
      `Format   : ${state.lastImport.kind}\n` +
      `Strength : ${Math.round(strength * 100)}%\n` +
      `Mode     : ${fit.isMono ? "Monochrome (B&W)" : "Color"}\n` +
      `GF1 Fit  : ${fit.matchPct}% match (RMS ${(fit.rms * 100).toFixed(2)}%)\n` +
      `Day Mat  : [${fit.matDay.slice(0,4).join(", ")} | ${fit.matDay.slice(4).join(", ")}]\n` +
      `Mapped   : 70B Tone Curve + Day/Warm Matrix + 12-Sector Hue/Chroma\n` +
      `Tip      : Switch to Tone / Colour / 12-HSL tabs to fine-tune!`;
    rep.classList.add("show");

    selectSlot(state.activeIdx);
    setStatus(`Imported ${state.lastImport.filename} -> Slot #${state.activeIdx + 1} (${fit.matchPct}% GF1 hardware match)`);
  }

  // ---- Export & Load GF1LOOKS.BIN ----
  async function exportLooksBin() {
    const packed = E.packLooksBin(state.slots);
    const hexCrc = packed.crc32.toString(16).toUpperCase().padStart(8, "0");

    // If running inside GF1_Film_Studio.exe, try native Windows SaveFileDialog first!
    try {
      const resp = await fetch("/api/save-looks", {
        method: "POST",
        headers: { "Content-Type": "application/octet-stream" },
        body: packed.bytes,
      });
      if (resp.ok) {
        const res = await resp.json();
        if (res.saved) {
          setStatus(`Exported GF1LOOKS.BIN -> ${res.path} (CRC32=${hexCrc}, ${packed.bytes.length} B)`);
          return;
        }
        if (res.cancelled) {
          setStatus("Export cancelled");
          return;
        }
      }
    } catch (_) {
      // Browser standalone fallback below
    }

    const blob = new Blob([packed.bytes], { type: "application/octet-stream" });
    const a = document.createElement("a");
    a.href = URL.createObjectURL(blob);
    a.download = "GF1LOOKS.BIN";
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 1500);
    setStatus(`Downloaded GF1LOOKS.BIN (${packed.bytes.length} B, CRC32=${hexCrc})`);
  }

  function loadLooksBinFile(file) {
    const reader = new FileReader();
    reader.onload = () => {
      try {
        const parsed = E.parseLooksBin(reader.result);
        state.slots = parsed.slots;
        state.origSlots = parsed.slots.map(E.cloneSlot);
        clearUndoHistory();
        selectSlot(0);
        setStatus(`Loaded ${file.name} (${parsed.slots.length} verified GF1 looks)`);
      } catch (err) {
        setStatus("Cannot load GF1LOOKS.BIN: " + err.message, true);
      }
    };
    reader.readAsArrayBuffer(file);
  }

  // ---- Wire All Events ----
  function initEvents() {
    // Tabs
    $("mainTabs").addEventListener("click", e => {
      const btn = e.target.closest(".tab-btn");
      if (!btn) return;
      document.querySelectorAll(".tab-btn").forEach(b => b.classList.remove("active"));
      document.querySelectorAll(".tab-panel").forEach(p => p.classList.remove("active"));
      btn.classList.add("active");
      $("tab-" + btn.dataset.tab).classList.add("active");
      if (btn.dataset.tab === "tone") drawToneGraph();
      if (btn.dataset.tab === "hsl") drawWheelGraph();
    });

    // Top actions
    $("btnUndo").onclick = performUndo;
    $("btnRedo").onclick = performRedo;
    $("btnLoadPhoto").onclick = () => $("filePhoto").click();
    $("filePhoto").onchange = e => { if (e.target.files[0]) loadUserPhotoFile(e.target.files[0]); e.target.value = ""; };
    $("btnOpenBin").onclick = () => $("fileBin").click();
    $("fileBin").onchange = e => { if (e.target.files[0]) loadLooksBinFile(e.target.files[0]); e.target.value = ""; };
    $("btnQuickImport").onclick = () => {
      document.querySelector('.tab-btn[data-tab="import"]').click();
      $("fileImport").click();
    };
    $("importDrop").onclick = () => $("fileImport").click();
    $("fileImport").onchange = e => { if (e.target.files[0]) handleImportFile(e.target.files[0]); e.target.value = ""; };
    $("btnExportBin").onclick = exportLooksBin;
    $("btnSamplePhoto").onclick = () => { generateSamplePhoto(); setStatus("Loaded built-in colour calibration chart"); };
    $("btnSaveJpg").onclick = () => {
      const a = document.createElement("a");
      a.href = $("previewCanvas").toDataURL("image/jpeg", 0.93);
      a.download = `GF1_${(curSlot().name || "look").replace(/\W+/g, "_")}.jpg`;
      a.click();
    };

    // Slot search & filter
    $("slotSearch").oninput = e => { state.search = e.target.value; renderSlotList(); };
    document.querySelectorAll(".pill").forEach(p => {
      p.onclick = () => {
        document.querySelectorAll(".pill").forEach(x => x.classList.remove("active"));
        p.classList.add("active");
        state.filter = p.dataset.filter;
        renderSlotList();
      };
    });
    $("btnResetSlot").onclick = () => {
      if (state.origSlots[state.activeIdx]) {
        pushUndo("Reset Slot");
        state.slots[state.activeIdx] = E.cloneSlot(state.origSlots[state.activeIdx]);
        selectSlot(state.activeIdx);
        setStatus(`Reset Slot #${state.activeIdx + 1} to original`);
      }
    };

    // Preview toolbar controls
    $("compareSeg").addEventListener("click", e => {
      const b = e.target.closest(".seg-btn"); if (!b) return;
      $("compareSeg").querySelectorAll(".seg-btn").forEach(x => x.classList.remove("active"));
      b.classList.add("active"); state.compareMode = b.dataset.mode; requestRender();
    });
    $("illumSeg").addEventListener("click", e => {
      const b = e.target.closest(".seg-btn"); if (!b) return;
      $("illumSeg").querySelectorAll(".seg-btn").forEach(x => x.classList.remove("active"));
      b.classList.add("active"); state.warmBlend = parseFloat(b.dataset.warm); requestRender();
    });

    // Split drag on preview canvas
    let draggingSplit = false;
    const updateSplit = clientX => {
      const rect = $("canvasWrap").getBoundingClientRect();
      state.splitRatio = E.clamp((clientX - rect.left) / rect.width, 0.02, 0.98);
      if (state.compareMode !== "split") {
        state.compareMode = "split";
        $("compareSeg").querySelectorAll(".seg-btn").forEach(x => x.classList.toggle("active", x.dataset.mode === "split"));
      }
      requestRender();
    };
    $("canvasWrap").addEventListener("pointerdown", e => { draggingSplit = true; $("canvasWrap").setPointerCapture(e.pointerId); updateSplit(e.clientX); });
    $("canvasWrap").addEventListener("pointermove", e => { if (draggingSplit) updateSplit(e.clientX); });
    $("canvasWrap").addEventListener("pointerup", () => { draggingSplit = false; });

    // Hold Spacebar for Before/After peek + Ctrl+Z / Ctrl+Y Undo/Redo
    window.addEventListener("keydown", e => {
      const el = document.activeElement;
      const inText = el && (el.tagName === "TEXTAREA" || (el.tagName === "INPUT" && (el.type === "text" || el.type === "search" || el.type === "number")));
      if ((e.ctrlKey || e.metaKey) && !inText) {
        const k = e.key.toLowerCase();
        if (k === "z" && !e.shiftKey) { e.preventDefault(); performUndo(); return; }
        if (k === "y" || (k === "z" && e.shiftKey)) { e.preventDefault(); performRedo(); return; }
      }
      if (e.code === "Space" && !inText) {
        e.preventDefault();
        if (!state.spaceHeld) { state.spaceHeld = true; requestRender(); }
      }
    });
    window.addEventListener("keyup", e => {
      if (e.code === "Space" && state.spaceHeld) { state.spaceHeld = false; requestRender(); }
    });

    // Global Drag & Drop (photo, .cube, .xmp, GF1LOOKS.BIN)
    const stage = $("previewPane");
    stage.addEventListener("dragover", e => { e.preventDefault(); $("dropOverlay").classList.add("show"); });
    stage.addEventListener("dragleave", e => { if (!stage.contains(e.relatedTarget)) $("dropOverlay").classList.remove("show"); });
    stage.addEventListener("drop", e => {
      e.preventDefault(); $("dropOverlay").classList.remove("show");
      const f = e.dataTransfer.files[0]; if (!f) return;
      const nm = f.name.toLowerCase();
      if (nm.endsWith(".cube") || nm.endsWith(".xmp")) {
        document.querySelector('.tab-btn[data-tab="import"]').click();
        handleImportFile(f);
      } else if (nm.endsWith(".bin")) {
        loadLooksBinFile(f);
      } else {
        loadUserPhotoFile(f);
      }
    });

    // Interactive Tone Curve Knots
    const tc = $("toneCanvas");
    const getCurvePos = e => {
      const rect = tc.getBoundingClientRect();
      const pad = 18;
      const x = ((e.clientX - rect.left) / rect.width) * tc.width;
      const y = ((e.clientY - rect.top) / rect.height) * tc.height;
      return {
        nx: E.clamp((x - pad) / (tc.width - 2 * pad), 0, 1),
        ny: E.clamp(1 - (y - pad) / (tc.height - 2 * pad), 0, 1),
      };
    };
    tc.addEventListener("pointerdown", e => {
      const pos = getCurvePos(e);
      let best = -1, bestD = 0.08;
      for (let k = 0; k < state.toneKnots.length; k++) {
        const kx = k / (state.toneKnots.length - 1);
        const d = Math.abs(pos.nx - kx);
        if (d < bestD) { bestD = d; best = k; }
      }
      if (best >= 0) { state.dragKnot = best; tc.setPointerCapture(e.pointerId); }
    });
    tc.addEventListener("pointermove", e => {
      if (state.dragKnot < 0) return;
      const pos = getCurvePos(e);
      const t = state.dragKnot / (state.toneKnots.length - 1);
      const noKnotFn = E.shapeToneCurve({
        exposure: parseFloat($("slExp").value),
        contrast: parseFloat($("slCon").value),
        pivot: parseFloat($("slPiv").value),
        blacks: parseFloat($("slBlk").value),
        shadows: parseFloat($("slShd").value),
        midtones: parseFloat($("slMid").value),
        highlights: parseFloat($("slHi").value),
        whites: parseFloat($("slWht").value),
        knots: null,
      }, state.toneBaseFn);
      const baseAt = noKnotFn(E.getStdTone().inv(t));
      state.toneKnots[state.dragKnot] = E.clamp(pos.ny - baseAt, -0.35, 0.35);
      applyToneFromSliders();
    });
    tc.addEventListener("pointerup", () => { state.dragKnot = -1; drawToneGraph(); });

    // Tone sliders
    ["slExp","slCon","slPiv","slBlk","slShd","slMid","slHi","slWht"].forEach(id => {
      $(id).addEventListener("input", applyToneFromSliders);
    });
    $("baseCurveSel").onchange = e => { captureToneBaseline(e.target.value); resetToneSlidersUI(); applyToneFromSliders(); };
    $("btnResetTone").onclick = () => {
      captureToneBaseline("std"); resetToneSlidersUI(); applyToneFromSliders();
      setStatus("Reset tone curve to GF1 Standard");
    };

    // Colour sliders
    $("chkMono").onchange = applyColourFromSliders;
    ["slSat","slHue","slWarm","slTint","slCrP","slCrN","slCbP","slCbN","slXrb","slXbr"].forEach(id => {
      $(id).addEventListener("input", applyColourFromSliders);
    });
    $("matTargetSeg").addEventListener("click", e => {
      const b = e.target.closest(".seg-btn"); if (!b) return;
      $("matTargetSeg").querySelectorAll(".seg-btn").forEach(x => x.classList.remove("active"));
      b.classList.add("active"); state.matTarget = b.dataset.tgt;
    });
    $("bwFilterSeg").addEventListener("click", e => {
      const b = e.target.closest(".seg-btn"); if (!b) return;
      $("bwFilterSeg").querySelectorAll(".seg-btn").forEach(x => x.classList.remove("active"));
      b.classList.add("active");
      const k = b.dataset.bwf;
      // Apply authentic B&W contrast shaping corresponding to optical filters
      const presets = {
        none: { contrast: 1.05, shadows: 0, highlights: 0 },
        yel:  { contrast: 1.14, shadows: -0.05, highlights: 0.08 },
        org:  { contrast: 1.24, shadows: -0.15, highlights: 0.12 },
        red:  { contrast: 1.38, shadows: -0.28, highlights: 0.15 },
        grn:  { contrast: 1.08, shadows: 0.18, highlights: -0.10 },
      };
      const pr = presets[k];
      captureToneBaseline("std");
      $("slCon").value = pr.contrast; $("slShd").value = pr.shadows; $("slHi").value = pr.highlights;
      applyToneFromSliders();
    });
    $("btnResetColour").onclick = () => {
      pushUndo("Reset Matrix");
      const s = curSlot();
      s.matDay = E.STD_REF.matDay.slice(); s.matWarm = E.STD_REF.matWarm.slice();
      s.hueDayA = E.STD_REF.hueDayA.slice(); s.hueDayB = E.STD_REF.hueDayB.slice();
      s.hueWarmA = E.STD_REF.hueWarmA.slice(); s.hueWarmB = E.STD_REF.hueWarmB.slice();
      s.modified = true;
      captureColourBaseline(); resetColourSlidersUI(); syncMatrixInputsFromSlot(); renderSectorControls(); renderSlotList(); requestRender();
    };

    // HSL controls
    $("hslTargetSeg").addEventListener("click", e => {
      const b = e.target.closest(".seg-btn"); if (!b) return;
      $("hslTargetSeg").querySelectorAll(".seg-btn").forEach(x => x.classList.remove("active"));
      b.classList.add("active"); state.hslTarget = b.dataset.tgt; renderSectorControls(); drawWheelGraph();
    });
    $("hslPresetSel").onchange = e => { if (e.target.value) { applyHslPreset(e.target.value); e.target.value = ""; } };
    $("btnResetHsl").onclick = () => { applyHslPreset("neutral"); state.lumaOffsets.fill(0); };

    // Import strength live re-fit
    $("slImportStr").oninput = e => { $("vImportStr").textContent = `${e.target.value}%`; if (state.lastImport) applyCurrentImportToSlot(); };

    // Single Look JSON export/import
    $("btnExportJson").onclick = () => {
      const s = curSlot();
      const blob = new Blob([JSON.stringify(s, null, 2)], { type: "application/json" });
      const a = document.createElement("a");
      a.href = URL.createObjectURL(blob);
      a.download = `gf1_look_${(s.name || "custom").replace(/\W+/g, "_")}.json`;
      a.click();
    };
    $("btnImportJson").onclick = () => $("fileJson").click();
    $("fileJson").onchange = e => {
      const f = e.target.files[0]; if (!f) return;
      const r = new FileReader();
      r.onload = () => {
        try {
          const obj = JSON.parse(r.result);
          if (!Array.isArray(obj.toneDeltas) || !Array.isArray(obj.matDay)) throw new Error("Invalid GF1 look JSON");
          pushUndo("Import Slot JSON");
          state.slots[state.activeIdx] = { ...E.cloneSlot(curSlot()), ...obj, id: state.activeIdx, modified: true };
          selectSlot(state.activeIdx);
          setStatus(`Imported JSON look into Slot #${state.activeIdx + 1}`);
        } catch (err) { setStatus("JSON error: " + err.message, true); }
      };
      r.readAsText(f);
      e.target.value = "";
    };

    // Canister metadata live editing
    $("inpBrand").oninput = e => { pushUndo("Edit Brand", "meta_brand"); curSlot().brand = e.target.value; curSlot().modified = true; renderSlotList(); requestRender(); };
    $("inpName").oninput = e => { pushUndo("Edit Name", "meta_name"); curSlot().name = e.target.value; curSlot().modified = true; renderSlotList(); requestRender(); };
    $("inpL1").oninput = e => { pushUndo("Edit Label 1", "meta_l1"); curSlot().label1 = e.target.value; curSlot().modified = true; requestRender(); };
    $("inpL2").oninput = e => { pushUndo("Edit Label 2", "meta_l2"); curSlot().label2 = e.target.value; curSlot().modified = true; requestRender(); };
    $("selCanStyle").onchange = e => { pushUndo("Change Canister Style"); curSlot().canisterPal[1] = parseInt(e.target.value, 10); curSlot().modified = true; renderSlotList(); requestRender(); };
    $("btnCopyFrom").onclick = () => {
      const srcIdx = parseInt($("selCopyFrom").value, 10);
      if (!isNaN(srcIdx) && state.slots[srcIdx]) {
        pushUndo(`Copy from Slot #${srcIdx + 1}`);
        const copy = E.cloneSlot(state.slots[srcIdx]);
        copy.id = state.activeIdx; copy.modified = true;
        state.slots[state.activeIdx] = copy;
        selectSlot(state.activeIdx);
        setStatus(`Copied Slot #${srcIdx + 1} into Slot #${state.activeIdx + 1}`);
      }
    };
    $("btnMakeBlankColor").onclick = () => {
      pushUndo("Blank Color Slot");
      state.slots[state.activeIdx] = E.makeNeutralSlot(state.activeIdx, "Custom", `Color ${state.activeIdx + 1}`, "COLOR", String(state.activeIdx + 1));
      state.slots[state.activeIdx].modified = true;
      selectSlot(state.activeIdx);
    };
    $("btnMakeBlankMono").onclick = () => {
      pushUndo("Blank B&W Slot");
      const m = E.makeNeutralSlot(state.activeIdx, "Custom", `Mono ${state.activeIdx + 1}`, "MONO", String(state.activeIdx + 1));
      m.matDay = [0,0,0,0,0,0,0,0]; m.matWarm = [0,0,0,0,0,0,0,0];
      m.hueDayA.fill(0); m.hueDayB.fill(0); m.hueWarmA.fill(0); m.hueWarmB.fill(0);
      m.modified = true;
      state.slots[state.activeIdx] = m;
      selectSlot(state.activeIdx);
    };

    // Heartbeat so native Windows EXE exits cleanly if window closes
    setInterval(() => { fetch("/api/ping").catch(() => {}); }, 2500);
  }

  // ---- Bootstrap ----
  async function boot() {
    buildMatrixGridInputs();
    initEvents();
    generateSamplePhoto();

    // 1. Optional exact GF1 reference from local EXE host
    try {
      const rRef = await fetch("/api/gf1-ref");
      if (rRef.ok) E.setStdRef(await rRef.json());
    } catch (_) {}

    // 2. Load bundled 63-slot GF1LOOKS.BIN from EXE host if available
    let loaded = false;
    try {
      const rBin = await fetch("/api/default-looks");
      if (rBin.ok) {
        const ab = await rBin.arrayBuffer();
        if (ab.byteLength >= 32 + 256) {
          const parsed = E.parseLooksBin(ab);
          state.slots = parsed.slots;
          state.origSlots = parsed.slots.map(E.cloneSlot);
          loaded = true;
          setStatus(`Loaded ${parsed.slots.length} calibrated GF1 film looks — ready to edit!`);
        }
      }
    } catch (_) {}

    if (!loaded) {
      state.slots = [];
      for (let i = 0; i < E.MAX_SLOTS; i++) {
        state.slots.push(E.makeNeutralSlot(i, "GF1 Lab", `Film Roll ${i + 1}`, "FILM", String(i + 1)));
      }
      state.origSlots = state.slots.map(E.cloneSlot);
      setStatus("Started with 63 neutral GF1 slots (click 'Open LOOKS.BIN' to load your pack)");
    }

    selectSlot(0);
  }

  boot();
})();
