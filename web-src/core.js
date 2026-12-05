/* Rune It: Rune Rings (enchant) + Unweave Threads (disenchant).
 * Plain ES2017, canvas 2D only. Runs inside PrismaUI (Ultralight) and in a normal browser.
 *
 * C++ -> JS : window.rfStart(jsonString), window.rfCancel('')
 * JS -> C++ : window.rfReady(''), window.rfResult(jsonString)
 */
(function () {
  'use strict';

  var PREVIEW = !!window.RF_PREVIEW;
  var DEBUG = !!window.RF_DEBUG;
  var TAU = Math.PI * 2;
  var DEG = Math.PI / 180;
  var INTRO = 1.05;

  // Skyrim menu palette: neutral greys and white, with a pale icy tint kept for magic only.
  var STEEL = '#a4a4a4';
  var BONE = '#f4f2ec';
  var ICE = '#b9d6e8';
  var FONT = '"Futura Condensed", "Futura Std Condensed", "Futura Medium Condensed", "Bahnschrift Condensed", "Arial Narrow", "Roboto Condensed", "Oswald", "Trebuchet MS", "Segoe UI", sans-serif';

  /* ---------- helpers ---------- */
  function $(id) { return document.getElementById(id); }
  function clamp(v, a, b) { return v < a ? a : (v > b ? b : v); }
  function lerp(a, b, t) { return a + (b - a) * t; }
  function wrapDeg(d) { d = d % 360; if (d > 180) { d -= 360; } else if (d < -180) { d += 360; } return d; }
  function easeOut(t) { t = clamp(t, 0, 1); return 1 - Math.pow(1 - t, 3); }
  function isFiniteNum(v) { return typeof v === 'number' && isFinite(v); }
  function rng32(seed) {
    var a = seed >>> 0;
    return function () {
      a = (a + 0x6D2B79F5) >>> 0;
      var t = a;
      t = Math.imul(t ^ (t >>> 15), t | 1);
      t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
      return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
  }
  function hexRgb(h) { var n = parseInt(h.slice(1), 16); return [(n >> 16) & 255, (n >> 8) & 255, n & 255]; }
  function rgba(h, a) { var c = hexRgb(h); return 'rgba(' + c[0] + ',' + c[1] + ',' + c[2] + ',' + a + ')'; }
  function mixRgb(h1, h2, t) {
    var a = hexRgb(h1), b = hexRgb(h2);
    return 'rgb(' + Math.round(lerp(a[0], b[0], t)) + ',' + Math.round(lerp(a[1], b[1], t)) + ',' + Math.round(lerp(a[2], b[2], t)) + ')';
  }
  function isAction(k) { return k === ' ' || k === 'Spacebar' || k === 'Enter' || k === 'e' || k === 'E'; }

  /* ---------- tiers ---------- */
  var DEFAULT_TIERS = {
    enchant: [
      { id: 'failed', label: 'Failed', min: 0 },
      { id: 'flawed', label: 'Flawed', min: 0.30 },
      { id: 'standard', label: 'Standard', min: 0.55 },
      { id: 'fine', label: 'Fine', min: 0.75 },
      { id: 'superior', label: 'Superior', min: 0.90 },
      { id: 'masterwork', label: 'Masterwork', min: 0.97 }
    ],
    disenchant: [
      { id: 'backlash', label: 'Backlash', min: 0 },
      { id: 'partial', label: 'Partial', min: 0.35 },
      { id: 'clean', label: 'Clean', min: 0.65 },
      { id: 'perfect', label: 'Perfect', min: 0.90 }
    ]
  };
  var TIER_COLORS = {
    failed: '#c4503f', flawed: '#cf9150', standard: '#e3e7ea', fine: '#9cc9ae', superior: '#8cc3ea', masterwork: '#efdca0',
    backlash: '#c4503f', partial: '#cf9150', clean: '#9cc9ae', perfect: '#efdca0'
  };
  var FALLBACK_COLORS = ['#c4503f', '#cf9150', '#e3e7ea', '#9cc9ae', '#8cc3ea', '#efdca0'];
  function tierColor(t, idx, n) {
    if (TIER_COLORS.hasOwnProperty(t.id)) { return TIER_COLORS[t.id]; }
    var f = n > 1 ? idx / (n - 1) : 1;
    return FALLBACK_COLORS[Math.round(f * (FALLBACK_COLORS.length - 1))];
  }
  function pickTier(tiers, score) {
    var idx = 0;
    for (var i = 0; i < tiers.length; i++) { if (score >= tiers[i].min - 1e-9) { idx = i; } }
    return idx;
  }

  function normalize(raw) {
    var c = raw;
    if (typeof raw === 'string') { c = JSON.parse(raw); }
    if (!c || typeof c !== 'object') { c = {}; }
    var mode = c.mode === 'disenchant' ? 'disenchant' : 'enchant';
    var tiers = [];
    if (Array.isArray(c.tiers)) {
      for (var i = 0; i < c.tiers.length; i++) {
        var t = c.tiers[i];
        if (t && typeof t.id === 'string') {
          var mn = Number(t.min);
          tiers.push({ id: t.id, label: String(t.label || t.id), min: isFinite(mn) ? mn : 0 });
        }
      }
    }
    if (!tiers.length) {
      tiers = DEFAULT_TIERS[mode].map(function (t) { return { id: t.id, label: t.label, min: t.min }; });
    }
    tiers.sort(function (a, b) { return a.min - b.min; });
    var d = Number(c.difficulty), lk = Number(c.luckyChance), ts = Number(c.timeScale);
    return {
      mode: mode,
      difficulty: (c.difficulty !== undefined && c.difficulty !== null && isFinite(d)) ? clamp(d, 0, 1) : 0.5,
      itemName: c.itemName ? String(c.itemName) : 'Unnamed item',
      effectName: c.effectName ? String(c.effectName) : '',
      tiers: tiers,
      luckyChance: (c.luckyChance !== undefined && c.luckyChance !== null && isFinite(lk)) ? clamp(lk, 0, 1) : 0,
      timeScale: (c.timeScale !== undefined && c.timeScale !== null && isFinite(ts) && ts > 0) ? clamp(ts, 0.25, 4) : 1,
      showHints: c.showHints !== false
    };
  }

  /* ---------- dom ---------- */
  var root = $('rf-root'), stageEl = $('rf-stage'), canvas = $('rf-canvas');
  var ctx = canvas.getContext('2d');
  var elMode = $('rf-mode'), elItem = $('rf-item'), elEffect = $('rf-effect');
  var elRows = $('rf-rows'), elBars = $('rf-bars'), elTip = $('rf-tip'), elKeys = $('rf-keys'), elCol1 = $('rf-col1');
  var elFb = $('rf-fb'), elCount = $('rf-count');
  var elReveal = $('rf-reveal'), elKicker = $('rf-kicker'), elTier = $('rf-tier'), elSub = $('rf-sub');
  var elLadder = $('rf-ladder'), elGlyph = $('rf-glyph'), elNote = $('rf-note'), elCont = $('rf-cont');

  function setText(el, s) { el.textContent = s; }
  function retrigger(el, cls) {
    el.classList.remove(cls);
    void el.offsetWidth;
    el.classList.add(cls);
  }
  function setFeedback(text, color) { elFb.textContent = text; elFb.style.color = color || ''; }
  function clearEl(el) { while (el.firstChild) { el.removeChild(el.firstChild); } }

  // Inventory-style list rows (icon, name, precision, result) shared by both minigames.
  function makeRow(name, iconKind) {
    var el = document.createElement('div'); el.className = 'rf-row';
    var ic = document.createElement('span'); ic.className = 'rf-ic ' + iconKind;
    var nm = document.createElement('span'); nm.className = 'rf-r-name'; nm.textContent = name;
    var a = document.createElement('span'); a.className = 'rf-r-a'; a.textContent = '-';
    var b = document.createElement('span'); b.className = 'rf-r-b'; b.textContent = '-';
    el.appendChild(ic); el.appendChild(nm); el.appendChild(a); el.appendChild(b);
    return { el: el, ic: ic, nm: nm, a: a, b: b, sel: false, done: false };
  }
  function setRowState(row, sel, done) {
    if (row.sel === sel && row.done === done) { return; }
    row.sel = sel; row.done = done;
    row.el.className = 'rf-row' + (sel ? ' sel' : '') + (done ? ' done' : '');
  }
  function fillRow(row, pct, word, color, perfect) {
    row.a.textContent = pct;
    row.b.textContent = word;
    row.b.style.color = color;
    row.ic.style.color = color;
    if (perfect) {
      var mark = document.createElement('span'); mark.className = 'rf-perf';
      row.nm.appendChild(mark);
    }
  }
  function renderKeys(list) {
    clearEl(elKeys);
    for (var i = 0; i < list.length; i++) {
      var k = document.createElement('span'); k.className = 'rf-key';
      var b = document.createElement('b'); b.textContent = list[i][0];
      var t = document.createElement('span'); t.textContent = list[i][1];
      k.appendChild(b); k.appendChild(t); elKeys.appendChild(k);
    }
  }

  /* ---------- layout ---------- */
  var L = { W: 1000, H: 680, cx: 700, cy: 372, R: 230, s: 1, q: 1, rw: 0, rh: 0, portrait: false };
  var S = {
    state: 'idle', cfg: null, game: null, t: 0, settleT: 0, settleDur: 0.6, revealT: 0,
    tierIdx: 0, score: 0, perfect: false, lucky: false, luckyCand: false, luckyPhase: '',
    susT: 0, flick: 0, contAt: 0.65, canCont: false, raf: 0, last: 0, finished: true, cnt: 0, running: false
  };
  var particles = [];
  var floaters = [];

  function layout(force) {
    var rw = root.clientWidth || window.innerWidth || 1280;
    var rh = root.clientHeight || window.innerHeight || 720;
    if (!force && rw === L.rw && rh === L.rh) { return; }
    L.rw = rw; L.rh = rh;
    var portrait = rw / rh < 0.82;
    var W = portrait ? 560 : 1000, H = portrait ? 880 : 680;
    var s = Math.min(rw / (W + 28), rh / (H + 28));
    if (!(s > 0) || !isFinite(s)) { s = 1; }
    var dpr = window.devicePixelRatio || 1;
    var q = clamp(s * dpr, 0.5, 2.5);
    var changed = force || W !== L.W || H !== L.H || Math.abs(q - L.q) > 0.01;
    L.W = W; L.H = H; L.s = s; L.q = q; L.portrait = portrait;
    L.cx = portrait ? W / 2 : 700; L.cy = portrait ? 600 : 372; L.R = portrait ? 190 : 230;
    stageEl.style.width = W + 'px';
    stageEl.style.height = H + 'px';
    // CSS zoom instead of a transform: a transformed layer composites wrongly under some Magelight
    // setups (dark parts of the page come out see-through); plain layout zoom stays in the page layer.
    stageEl.style.zoom = String(s);
    stageEl.style.marginLeft = (-W / 2) + 'px';
    stageEl.style.marginTop = (-H / 2) + 'px';
    if (portrait) { root.classList.add('rf-portrait'); } else { root.classList.remove('rf-portrait'); }
    elCount.style.top = L.cy + 'px';
    elCount.style.left = (L.cx - 200) + 'px';
    if (changed) {
      canvas.width = Math.round(W * q);
      canvas.height = Math.round(H * q);
      canvas.style.width = W + 'px';
      canvas.style.height = H + 'px';
      if (S.game) { S.game.relayout(); }
    }
  }

  /* ---------- particles + floaters ---------- */
  function spawn(x, y, color, n, speed, life, size, grav) {
    for (var i = 0; i < n; i++) {
      var a = Math.random() * TAU, v = speed * (0.35 + Math.random() * 0.65);
      particles.push({
        x: x, y: y, vx: Math.cos(a) * v, vy: Math.sin(a) * v, age: 0,
        life: life * (0.6 + Math.random() * 0.4), c: color, r: size * (0.6 + Math.random() * 0.8), g: grav || 0
      });
    }
    if (particles.length > 420) { particles.splice(0, particles.length - 420); }
  }
  function floater(x, y, text, color) { floaters.push({ x: x, y: y, text: text, c: color, t: 0, dur: 1.0 }); }
  function stepFx(dt) {
    var i;
    for (i = particles.length - 1; i >= 0; i--) {
      var p = particles[i];
      p.age += dt;
      if (p.age >= p.life) { particles.splice(i, 1); continue; }
      p.vy += p.g * dt;
      var damp = Math.max(0, 1 - 1.4 * dt);
      p.vx *= damp; p.vy *= damp;
      p.x += p.vx * dt; p.y += p.vy * dt;
    }
    for (i = floaters.length - 1; i >= 0; i--) {
      floaters[i].t += dt;
      if (floaters[i].t >= floaters[i].dur) { floaters.splice(i, 1); }
    }
  }
  function drawFx(g) {
    var i;
    for (i = 0; i < particles.length; i++) {
      var p = particles[i], al = 1 - p.age / p.life;
      g.globalAlpha = al;
      g.fillStyle = p.c;
      g.beginPath();
      g.arc(p.x, p.y, Math.max(0.5, p.r * (0.4 + 0.6 * al)), 0, TAU);
      g.fill();
    }
    g.globalAlpha = 1;
    g.textAlign = 'center';
    g.textBaseline = 'middle';
    g.lineJoin = 'round';
    for (i = 0; i < floaters.length; i++) {
      var f = floaters[i], k = f.t / f.dur;
      var a = k < 0.15 ? k / 0.15 : 1 - (k - 0.15) / 0.85;
      g.globalAlpha = clamp(a, 0, 1);
      g.font = '600 32px ' + FONT;
      g.lineWidth = 6;
      g.strokeStyle = 'rgba(5,7,12,0.9)';
      var y = f.y - 34 * easeOut(k);
      g.strokeText(f.text, f.x, y);
      g.fillStyle = f.c;
      g.fillText(f.text, f.x, y);
    }
    g.globalAlpha = 1;
  }

  /* =====================================================================
   * Rune Rings (enchant)
   * ===================================================================== */
  var RUNES = [
    [[0, -1, 0, 1], [0, 1, 0.75, 0.35], [0, 0.2, 0.75, -0.4]],
    [[-0.1, -1, -0.1, 1], [-0.1, 0.9, 0.7, 0.35], [0.7, 0.35, -0.1, -0.2]],
    [[0, -1, 0, 1], [-0.7, 0.55, 0, 0], [0.7, 0.55, 0, 0]],
    [[-0.6, -1, -0.6, 1], [-0.6, 0.9, 0.6, 0.1], [0.6, 0.1, -0.6, -0.7]],
    [[-0.7, -1, 0, 1], [0, 1, 0.7, -1], [-0.35, 0, 0.35, 0]],
    [[0, -1, 0, 1], [-0.65, -0.2, 0, 0.5], [0.65, -0.2, 0, 0.5]],
    [[-0.7, 1, 0.7, 1], [-0.7, 1, -0.7, -1], [0.7, 1, 0.7, -1]],
    [[0, 1, 0.7, 0], [0.7, 0, 0, -1], [0, -1, -0.7, 0], [-0.7, 0, 0, 1]],
    [[-0.6, -1, 0.6, 1], [0.6, -1, -0.6, 1]],
    [[-0.5, 1, -0.5, -1], [-0.5, 0, 0.6, 0.9], [-0.5, 0, 0.6, -0.9]],
    [[0, -1, 0, 1], [-0.6, 0.6, 0.6, 0.6], [-0.6, -0.1, 0.6, -0.1]],
    [[-0.65, -0.9, 0, 1], [0, 1, 0.65, -0.9], [-0.4, -0.1, 0.4, -0.1], [-0.65, -0.9, -0.2, -0.9]],
    [[0, -1, 0, 0.3], [-0.6, 0.9, 0, 0.3], [0.6, 0.9, 0, 0.3]]
  ];

  function ringGeometry(G) {
    var n = G.n, gapB = 7;
    G.gemR = L.R * 0.25;
    var rin = G.gemR * 1.38;
    var thick = ((L.R - rin) - (n - 1) * gapB) / n;
    G.thick = thick;
    for (var i = 0; i < n; i++) {
      var r = G.rings[i];
      r.ro = L.R - i * (thick + gapB);
      r.ri = r.ro - thick;
      r.imgs = {};
    }
  }

  function ringImage(G, r, mode) {
    if (r.imgs[mode]) { return r.imgs[mode]; }
    var size = Math.ceil((r.ro * 2 + 14) * L.q);
    var c = document.createElement('canvas');
    c.width = size; c.height = size;
    c.lw = size / L.q;
    var g = c.getContext('2d');
    g.scale(L.q, L.q);
    g.translate(c.lw / 2, c.lw / 2);

    var gh = (G.pw + 3) * DEG;
    var mid = (r.ro + r.ri) / 2, th = r.ro - r.ri;
    var a0 = -Math.PI / 2 + gh, a1 = -Math.PI / 2 + TAU - gh;
    var bandCol, edgeHex, edgeA, runeCol, keyCol;
    if (mode === 'locked') {
      bandCol = rgba(r.color, 0.11); edgeHex = r.color; edgeA = 0.9;
      runeCol = mixRgb(r.color, '#ffffff', 0.4); keyCol = r.color;
    } else if (mode === 'active') {
      bandCol = 'rgba(255,255,255,0.10)'; edgeHex = '#f2f2f2'; edgeA = 0.95;
      runeCol = 'rgba(255,255,255,0.95)'; keyCol = ICE;
    } else {
      bandCol = 'rgba(180,180,180,0.05)'; edgeHex = STEEL; edgeA = 0.5;
      runeCol = 'rgba(180,180,180,0.5)'; keyCol = 'rgba(185,214,232,0.5)';
    }
    g.lineCap = 'butt';
    g.beginPath(); g.arc(0, 0, mid, a0, a1); g.lineWidth = th; g.strokeStyle = bandCol; g.stroke();
    if (mode !== 'dim') {
      g.lineWidth = 4; g.strokeStyle = rgba(edgeHex, 0.06);
      g.beginPath(); g.arc(0, 0, r.ro, a0, a1); g.stroke();
      g.beginPath(); g.arc(0, 0, r.ri, a0, a1); g.stroke();
    }
    g.lineWidth = 1.4; g.strokeStyle = rgba(edgeHex, edgeA);
    g.beginPath(); g.arc(0, 0, r.ro, a0, a1); g.stroke();
    g.beginPath(); g.arc(0, 0, r.ri, a0, a1); g.stroke();
    // end caps
    g.lineWidth = 1.6;
    g.beginPath();
    g.moveTo(r.ri * Math.sin(gh), -r.ri * Math.cos(gh)); g.lineTo(r.ro * Math.sin(gh), -r.ro * Math.cos(gh));
    g.moveTo(-r.ri * Math.sin(gh), -r.ri * Math.cos(gh)); g.lineTo(-r.ro * Math.sin(gh), -r.ro * Math.cos(gh));
    g.stroke();
    // runes
    var nr = Math.max(10, Math.round(TAU * mid / (th * 1.25)));
    var sz = th * 0.30;
    var rnd = rng32(r.seed);
    var runeHalf = Math.atan2(sz, mid);
    g.lineCap = 'round';
    g.lineWidth = Math.max(1.3, th * 0.055);
    g.strokeStyle = runeCol;
    for (var k = 0; k < nr; k++) {
      var phi = k * TAU / nr + 0.2;
      var pick = Math.floor(rnd() * RUNES.length);
      var dist = Math.min(phi % TAU, TAU - (phi % TAU));
      if (dist < gh + runeHalf * 1.3) { continue; }
      g.save();
      g.translate(mid * Math.sin(phi), -mid * Math.cos(phi));
      g.rotate(phi);
      var segs = RUNES[pick];
      g.beginPath();
      for (var s = 0; s < segs.length; s++) {
        g.moveTo(segs[s][0] * sz * 0.7, -segs[s][1] * sz);
        g.lineTo(segs[s][2] * sz * 0.7, -segs[s][3] * sz);
      }
      g.stroke();
      g.restore();
    }
    // keystone diamond floating in the gap
    var ks = th * 0.30;
    g.beginPath();
    g.moveTo(0, -mid - ks); g.lineTo(ks * 0.7, -mid); g.lineTo(0, -mid + ks); g.lineTo(-ks * 0.7, -mid); g.closePath();
    g.fillStyle = keyCol; g.fill();
    r.imgs[mode] = c;
    return c;
  }

  function makeRings(cfg) {
    var d = cfg.difficulty;
    var rnd = rng32((Date.now() ^ 0x9e3779b9) >>> 0);
    var n = d < 0.34 ? 3 : (d < 0.67 ? 4 : 5);
    var G = {
      kind: 'rings', n: n, pw: lerp(7, 3.5, d), mw: lerp(28, 17, d),
      cur: 0, finished: false, endReason: '', rings: [], glow: 0, T: 0, perfectCount: 0, rows: []
    };
    var base = lerp(105, 250, d);
    for (var i = 0; i < n; i++) {
      G.rings.push({
        i: i, dir: (i % 2 === 0) ? 1 : -1,
        speed: base * (0.85 + 0.12 * i) * (0.9 + 0.2 * rnd()),
        angle: 70 + rnd() * 220, locked: false, err: 0, score: 0, q: '', color: '#ffffff',
        seed: Math.floor(rnd() * 1e9), imgs: {}, ro: 0, ri: 0
      });
    }
    ringGeometry(G);

    function refreshRows() {
      for (var i = 0; i < G.rows.length; i++) {
        setRowState(G.rows[i], i === G.cur && !G.finished, G.rings[i].locked);
      }
    }

    G.rows = [];
    G.buildHud = function (rowsHost) {
      elCol1.textContent = 'Ring';
      G.rows = [];
      for (var i = 0; i < G.n; i++) {
        var rw = makeRow('Ring ' + (i + 1), 'ring');
        rowsHost.appendChild(rw.el);
        G.rows.push(rw);
      }
      refreshRows();
    };
    G.tip = 'Lock each ring as the gap in its band passes the marker at the top. Rings turn in opposite directions.';
    G.keys = [['Space / Click', 'Lock ring'], ['Esc', 'Cancel']];
    G.relayout = function () { ringGeometry(G); };

    G.update = function (gdt, dt) {
      G.T += dt;
      if (!G.finished) {
        for (var i = 0; i < G.n; i++) {
          var r = G.rings[i];
          if (!r.locked) {
            r.angle = (r.angle + r.dir * r.speed * gdt) % 360;
            if (r.angle < 0) { r.angle += 360; }
          }
        }
      }
      var sum = 0;
      for (var j = 0; j < G.n; j++) { if (G.rings[j].locked) { sum += G.rings[j].score; } }
      var target = sum / G.n;
      G.glow += (target - G.glow) * Math.min(1, dt * 6);
    };

    G.action = function () {
      if (G.finished) { return; }
      var r = G.rings[G.cur];
      var err = Math.abs(wrapDeg(r.angle));
      var sc = err <= G.pw ? 1 : (err >= G.mw ? 0 : 1 - (err - G.pw) / (G.mw - G.pw));
      r.locked = true; r.err = err; r.score = sc;
      r.q = err <= G.pw ? 'perfect' : (sc >= 0.5 ? 'good' : 'poor');
      r.color = r.q === 'perfect' ? BONE : (r.q === 'good' ? ICE : '#d27a52');
      r.imgs.locked = null;
      if (r.q === 'perfect') { G.perfectCount++; }
      var rad = (r.ro + r.ri) / 2;
      spawn(L.cx + rad * Math.sin(r.angle * DEG), L.cy - rad * Math.cos(r.angle * DEG), r.color,
        r.q === 'perfect' ? 24 : 12, 170, 0.7, 3, 0);
      var word = r.q === 'perfect' ? 'Perfect!' : (r.q === 'good' ? 'Good' : 'Poor');
      floater(L.cx, L.cy + 4, word, r.color);
      setFeedback('Ring ' + (G.cur + 1) + ': ' + word + ' (' + Math.round(sc * 100) + '%)', r.color);
      fillRow(G.rows[G.cur], Math.round(sc * 100) + '%', r.q === 'perfect' ? 'Perfect' : (r.q === 'good' ? 'Good' : 'Poor'), r.color, r.q === 'perfect');
      G.cur++;
      if (G.cur >= G.n) { G.finished = true; G.endReason = 'done'; }
      refreshRows();
    };
    G.key = function (k) {
      if (isAction(k)) { G.action(); return true; }
      return false;
    };
    G.pointer = function (lx, ly, isDown) {
      if (isDown) { G.action(); return true; }
      return false;
    };
    G.result = function () {
      var sum = 0, perfect = G.n > 0;
      for (var i = 0; i < G.n; i++) {
        var r = G.rings[i];
        sum += r.locked ? r.score : 0;
        if (!r.locked || r.q !== 'perfect') { perfect = false; }
      }
      return { score: sum / G.n, perfect: perfect };
    };
    G.debug = function () {
      return {
        kind: 'rings', n: G.n, cur: G.cur, pw: G.pw, mw: G.mw, finished: G.finished,
        angles: G.rings.map(function (r) { return r.angle; }),
        speeds: G.rings.map(function (r) { return r.dir * r.speed; }),
        locked: G.rings.map(function (r) { return r.locked; }),
        qs: G.rings.map(function (r) { return r.q; })
      };
    };

    G.draw = function (g, a) {
      var cx = L.cx, cy = L.cy, gr = G.gemR, glow = G.glow;
      var pulse = 0.5 + 0.5 * Math.sin(G.T * 2.4);
      var k = 0.22 + 0.78 * glow;
      g.globalAlpha = a;
      // aura
      var aura = g.createRadialGradient(cx, cy, gr * 0.2, cx, cy, gr * 3.4);
      aura.addColorStop(0, 'rgba(225,232,238,' + (0.07 + 0.26 * k + 0.04 * pulse) + ')');
      aura.addColorStop(1, 'rgba(225,232,238,0)');
      g.fillStyle = aura;
      g.fillRect(cx - gr * 3.4, cy - gr * 3.4, gr * 6.8, gr * 6.8);
      // light channel up to the marker, stronger with each perfect lock
      var beam = 0.05 + 0.5 * (G.perfectCount / G.n);
      var lg0 = g.createLinearGradient(cx, cy, cx, cy - L.R);
      lg0.addColorStop(0, 'rgba(241,237,226,' + beam + ')');
      lg0.addColorStop(1, 'rgba(241,237,226,0)');
      g.strokeStyle = lg0; g.lineWidth = 2;
      g.beginPath(); g.moveTo(cx, cy - gr); g.lineTo(cx, cy - L.R - 8); g.stroke();
      // gem
      var s = gr * 0.8;
      g.beginPath();
      g.moveTo(cx, cy - 1.15 * s); g.lineTo(cx + 0.72 * s, cy - 0.1 * s); g.lineTo(cx, cy + 1.2 * s); g.lineTo(cx - 0.72 * s, cy - 0.1 * s);
      g.closePath();
      var fg = g.createLinearGradient(cx, cy - s, cx, cy + s);
      fg.addColorStop(0, mixRgb('#2b2b2b', '#f6f6f6', k));
      fg.addColorStop(1, mixRgb('#161616', '#b9d6e8', k));
      g.fillStyle = fg; g.fill();
      g.lineWidth = 1.4; g.strokeStyle = 'rgba(240,240,240,' + (0.4 + 0.5 * k) + ')'; g.stroke();
      g.beginPath();
      g.moveTo(cx - 0.72 * s, cy - 0.1 * s); g.lineTo(cx + 0.72 * s, cy - 0.1 * s);
      g.moveTo(cx, cy - 1.15 * s); g.lineTo(cx, cy + 1.2 * s);
      g.lineWidth = 1; g.strokeStyle = 'rgba(255,255,255,0.25)'; g.stroke();
      // perfect-window hint wedge
      if (S.cfg && S.cfg.showHints) {
        var w0 = -Math.PI / 2 - G.pw * DEG, w1 = -Math.PI / 2 + G.pw * DEG;
        g.beginPath();
        g.arc(cx, cy, L.R + 6, w0, w1, false);
        g.arc(cx, cy, gr * 1.2, w1, w0, true);
        g.closePath();
        g.fillStyle = 'rgba(255,255,255,0.07)'; g.fill();
        g.lineWidth = 1; g.strokeStyle = 'rgba(255,255,255,0.45)'; g.stroke();
      }
      // rings
      for (var i = 0; i < G.n; i++) {
        var r = G.rings[i];
        var mode = r.locked ? 'locked' : ((i === G.cur && !G.finished) ? 'active' : 'dim');
        var img = ringImage(G, r, mode);
        g.save();
        g.translate(cx, cy);
        g.rotate(r.angle * DEG);
        g.drawImage(img, -img.lw / 2, -img.lw / 2, img.lw, img.lw);
        g.restore();
      }
      // marker
      var my0 = cy - L.R - 12;
      g.beginPath(); g.moveTo(cx, my0 + 9); g.lineTo(cx, cy - L.R - 1);
      g.lineWidth = 1.2; g.strokeStyle = 'rgba(241,237,226,0.85)'; g.stroke();
      g.beginPath();
      g.moveTo(cx, my0 - 9); g.lineTo(cx + 7, my0); g.lineTo(cx, my0 + 9); g.lineTo(cx - 7, my0); g.closePath();
      g.fillStyle = BONE; g.fill();
      g.lineWidth = 1.2; g.strokeStyle = 'rgba(8,10,14,0.9)'; g.stroke();
      g.globalAlpha = 1;
    };
    return G;
  }

  /* =====================================================================
   * Unweave Threads (disenchant)
   * ===================================================================== */
  function makeUnweave(cfg) {
    var d = cfg.difficulty;
    var rnd = rng32((Date.now() ^ 0x51ed270b) >>> 0);
    var n = 3 + Math.floor(clamp(d, 0, 0.999) * 4);
    var G = {
      kind: 'unweave', n: n, limit: 17, t: 0, T: 0, tension: 0, sel: 0, threads: [], cracks: [], frags: [],
      finished: false, endReason: '', shake: 0, elTension: null, elTime: null, elTensionTrack: null
    };
    var pMax = lerp(1.7, 1.4, d), pMin = lerp(1.2, 0.8, d);
    var periods = [], i;
    for (i = 0; i < n; i++) { periods.push(lerp(pMax, pMin, n > 1 ? i / (n - 1) : 0)); }
    for (i = n - 1; i > 0; i--) { var j = Math.floor(rnd() * (i + 1)); var tmp = periods[i]; periods[i] = periods[j]; periods[j] = tmp; }
    for (i = 0; i < n; i++) {
      G.threads.push({ ang: i * 360 / n, period: periods[i], phase: rnd(), cut: false, p: 0, cutT: 0 });
    }
    // crack polylines for the medallion
    for (i = 0; i < 8; i++) {
      var a = (i / 8) * TAU + rnd() * 0.5, pts = [], rr = 6;
      for (var s = 0; s < 5; s++) { rr += 9 + rnd() * 5; a += (rnd() - 0.5) * 0.5; pts.push([Math.cos(a) * rr, Math.sin(a) * rr]); }
      G.cracks.push(pts);
    }
    var MED = 54, R0 = 78;
    G.rows = [];
    var lastSelRow = -2;

    function bright(th) { return 0.5 + 0.5 * Math.cos(TAU * (G.t / th.period + th.phase)); }
    function nodePos(th) {
      var a = th.ang * DEG, r1 = L.R - 8;
      return { x: L.cx + Math.sin(a) * r1, y: L.cy - Math.cos(a) * r1 };
    }
    function uncutCount() { var c = 0; for (var i = 0; i < G.n; i++) { if (!G.threads[i].cut) { c++; } } return c; }
    function nextUncut(from, dir) {
      for (var k = 1; k <= G.n; k++) {
        var idx = (from + dir * k + G.n * 4) % G.n;
        if (!G.threads[idx].cut) { return idx; }
      }
      return from;
    }
    function refreshBars() {
      if (!G.elTension) { return; }
      G.elTension.style.width = Math.round(clamp(G.tension, 0, 1) * 100) + '%';
      G.elTension.style.background = mixRgb('#e9e9e9', '#d9694c', clamp(G.tension, 0, 1));
      if (G.tension > 0.7) { G.elTensionTrack.classList.add('warn'); } else { G.elTensionTrack.classList.remove('warn'); }
      G.elTime.style.width = Math.round(clamp(1 - G.t / G.limit, 0, 1) * 100) + '%';
    }

    function syncRows() {
      var s = (!G.finished && G.threads[G.sel] && !G.threads[G.sel].cut) ? G.sel : -1;
      if (s === lastSelRow) { return; }
      lastSelRow = s;
      for (var i = 0; i < G.rows.length; i++) { setRowState(G.rows[i], i === s, G.threads[i].cut); }
    }

    G.buildHud = function (rowsHost, barsHost) {
      elCol1.textContent = 'Thread';
      G.rows = [];
      for (var i = 0; i < G.n; i++) {
        var rw = makeRow('Thread ' + (i + 1), 'thread');
        rowsHost.appendChild(rw.el);
        G.rows.push(rw);
      }
      function bar(label) {
        var w = document.createElement('div'); w.className = 'rf-bar';
        var l = document.createElement('span'); l.className = 'rf-bar-l'; l.textContent = label;
        var t = document.createElement('div'); t.className = 'rf-bar-t';
        var f = document.createElement('div'); f.className = 'rf-bar-f';
        t.appendChild(f); w.appendChild(l); w.appendChild(t); barsHost.appendChild(w);
        return { fill: f, track: t };
      }
      var b1 = bar('Backlash'), b2 = bar('Time');
      G.elTension = b1.fill; G.elTensionTrack = b1.track; G.elTime = b2.fill;
      b2.fill.style.background = '#d6d6d6';
      lastSelRow = -2;
      syncRows();
      refreshBars();
    };
    G.tip = 'Cut each thread while it glows brightest. Cutting early or late builds backlash; too much shatters the item.';
    G.keys = [['1-' + n, 'Cut thread'], ['\u2190 \u2192', 'Select'], ['Space', 'Cut selected'], ['Esc', 'Cancel']];
    G.relayout = function () { };

    G.update = function (gdt, dt) {
      G.T += dt;
      if (!G.finished) {
        G.t += gdt;
        if (G.t >= G.limit) {
          G.t = G.limit; G.finished = true; G.endReason = 'time';
          setFeedback('Time is up', '#d9a05a');
        }
      }
      for (var i = 0; i < G.n; i++) { if (G.threads[i].cut) { G.threads[i].cutT += dt; } }
      for (var f = 0; f < G.frags.length; f++) {
        var fr = G.frags[f];
        fr.age += dt; fr.x += fr.vx * dt; fr.y += fr.vy * dt; fr.vy += 260 * dt; fr.rot += fr.vr * dt;
      }
      G.shake = Math.max(0, G.shake - dt * 3);
      refreshBars();
      syncRows();
    };

    function shatter() {
      G.finished = true; G.endReason = 'shatter'; G.shake = 1.2;
      for (var i = 0; i < 14; i++) {
        var a = Math.random() * TAU, v = 90 + Math.random() * 230;
        G.frags.push({
          x: L.cx, y: L.cy, vx: Math.cos(a) * v, vy: Math.sin(a) * v - 90, rot: Math.random() * TAU, vr: (Math.random() - 0.5) * 9,
          size: 9 + Math.random() * 14, age: 0
        });
      }
      spawn(L.cx, L.cy, '#c2573a', 40, 260, 0.9, 3.5, 140);
      spawn(L.cx, L.cy, '#e4a46a', 24, 180, 0.8, 3, 140);
      setFeedback('Backlash! The item shatters', '#d9694c');
    }

    function cut(i) {
      var th = G.threads[i];
      if (G.finished || !th || th.cut) { return; }
      var p = Math.pow(bright(th), 1.5);
      th.cut = true; th.p = p; th.cutT = 0;
      G.tension += (1 - p) * 0.62;
      var q = p >= 0.95 ? 'Perfect' : (p >= 0.7 ? 'Good' : 'Poor');
      var col = p >= 0.95 ? BONE : (p >= 0.7 ? ICE : '#d27a52');
      var np = nodePos(th);
      spawn(np.x, np.y, col, p >= 0.95 ? 22 : 12, 170, 0.7, 3, 0);
      floater(np.x, np.y - 6, q + ' ' + Math.round(p * 100) + '%', col);
      G.shake = Math.max(G.shake, p < 0.5 ? 0.9 : 0.25);
      fillRow(G.rows[i], Math.round(p * 100) + '%', q, col, p >= 0.95);
      lastSelRow = -2;
      setFeedback('Thread ' + (i + 1) + ': ' + q + ' (' + Math.round(p * 100) + '%)', col);
      if (G.tension >= 1) { G.tension = 1; refreshBars(); shatter(); return; }
      if (uncutCount() === 0) { G.finished = true; G.endReason = 'done'; refreshBars(); return; }
      G.sel = nextUncut(i, 1);
      refreshBars();
    }

    G.action = function () { if (!G.threads[G.sel].cut) { cut(G.sel); } else { cut(nextUncut(G.sel, 1)); } };
    G.key = function (k) {
      if (G.finished) { return false; }
      if (k.length === 1 && k >= '1' && k <= '9') { var i = Number(k) - 1; if (i < G.n) { cut(i); } return true; }
      if (k === 'ArrowLeft' || k === 'a' || k === 'A') { G.sel = nextUncut(G.sel, -1); return true; }
      if (k === 'ArrowRight' || k === 'd' || k === 'D') { G.sel = nextUncut(G.sel, 1); return true; }
      if (isAction(k)) { G.action(); return true; }
      return false;
    };
    G.pointer = function (lx, ly, isDown) {
      if (G.finished) { return false; }
      var best = -1, bd = 1e9;
      for (var i = 0; i < G.n; i++) {
        var th = G.threads[i];
        if (th.cut) { continue; }
        var a = th.ang * DEG, dx = Math.sin(a), dy = -Math.cos(a);
        var x0 = L.cx + dx * R0, y0 = L.cy + dy * R0, np = nodePos(th);
        var vx = np.x - x0, vy = np.y - y0, wx = lx - x0, wy = ly - y0;
        var tt = clamp((wx * vx + wy * vy) / (vx * vx + vy * vy), 0, 1);
        var dist = Math.sqrt(Math.pow(wx - vx * tt, 2) + Math.pow(wy - vy * tt, 2));
        if (dist < bd) { bd = dist; best = i; }
      }
      if (best >= 0 && bd < 34) { G.sel = best; if (isDown) { cut(best); } return true; }
      return false;
    };
    G.result = function () {
      var sum = 0, allGood = true;
      for (var i = 0; i < G.n; i++) {
        var th = G.threads[i];
        sum += th.cut ? th.p : 0;
        if (!th.cut || th.p < 0.95) { allGood = false; }
      }
      if (G.endReason === 'shatter') { return { score: 0, perfect: false }; }
      return { score: sum / G.n, perfect: allGood && G.endReason === 'done' };
    };
    G.debug = function () {
      return {
        kind: 'unweave', n: G.n, t: G.t, limit: G.limit, tension: G.tension, sel: G.sel, finished: G.finished,
        threads: G.threads.map(function (t) { return { period: t.period, phase: t.phase, cut: t.cut, p: t.p }; })
      };
    };

    function drawThread(g, th, idx) {
      var a = th.ang * DEG, dx = Math.sin(a), dy = -Math.cos(a);
      var nx = Math.cos(a), ny = Math.sin(a);
      var x0 = L.cx + dx * R0, y0 = L.cy + dy * R0;
      var np = nodePos(th), x1 = np.x, y1 = np.y;
      var wob = Math.sin(G.T * 1.3 + idx * 1.7) * 14;
      var mx = (x0 + x1) / 2 + nx * wob, my = (y0 + y1) / 2 + ny * wob;
      g.lineCap = 'round';
      if (!th.cut) {
        var b = bright(th);
        g.beginPath(); g.moveTo(x0, y0); g.quadraticCurveTo(mx, my, x1, y1);
        g.lineWidth = 12 * (0.7 + 0.3 * b); g.strokeStyle = 'rgba(215,220,225,' + (0.03 + 0.11 * b) + ')'; g.stroke();
        g.lineWidth = 4; g.strokeStyle = 'rgba(232,234,237,' + (0.12 + 0.3 * b) + ')'; g.stroke();
        g.lineWidth = 1.6; g.strokeStyle = 'rgba(255,255,255,' + (0.35 + 0.65 * b) + ')'; g.stroke();
        // node
        var nr = 17;
        var ng = g.createRadialGradient(x1, y1, 2, x1, y1, nr + 14 * b);
        ng.addColorStop(0, 'rgba(238,240,242,' + (0.3 + 0.45 * b) + ')');
        ng.addColorStop(1, 'rgba(215,220,225,0)');
        g.fillStyle = ng; g.fillRect(x1 - 40, y1 - 40, 80, 80);
        g.beginPath(); g.arc(x1, y1, nr, 0, TAU);
        g.fillStyle = 'rgba(7,9,13,0.92)'; g.fill();
        g.lineWidth = 1.6; g.strokeStyle = mixRgb('#5c5c5c', '#ffffff', b); g.stroke();
        if (cfg.showHints && b > 0.965) {
          g.beginPath(); g.arc(x1, y1, nr + 6, 0, TAU);
          g.lineWidth = 1.6; g.strokeStyle = 'rgba(255,255,255,0.92)'; g.stroke();
        }
        g.font = '600 21px ' + FONT; g.textAlign = 'center'; g.textBaseline = 'middle';
        g.fillStyle = mixRgb('#8e8e8e', '#ffffff', b); g.fillText(String(idx + 1), x1, y1 + 1);
      } else {
        var k = easeOut(th.cutT / 0.5);
        var fade = Math.max(0.16, 0.5 - th.cutT * 0.5);
        g.lineWidth = 2; g.strokeStyle = 'rgba(205,208,212,' + fade + ')';
        g.beginPath(); g.moveTo(x0, y0); g.lineTo(x0 + (x1 - x0) * 0.3, y0 + (y1 - y0) * 0.3); g.stroke();
        g.beginPath();
        g.moveTo(x0 + (x1 - x0) * (0.7 + 0.04 * k), y0 + (y1 - y0) * (0.7 + 0.04 * k));
        g.lineTo(x1 + dx * 8 * k, y1 + dy * 8 * k); g.stroke();
        g.beginPath(); g.arc(x1, y1, 17, 0, TAU);
        g.fillStyle = 'rgba(7,9,13,0.7)'; g.fill();
        g.lineWidth = 1.4; g.strokeStyle = 'rgba(125,125,125,0.5)'; g.stroke();
        g.font = '600 18px ' + FONT; g.textAlign = 'center'; g.textBaseline = 'middle';
        g.fillStyle = 'rgba(145,145,145,0.7)'; g.fillText(String(idx + 1), x1, y1 + 1);
      }
    }

    G.draw = function (g, a) {
      var cx = L.cx, cy = L.cy, i;
      g.save();
      g.globalAlpha = a;
      if (G.shake > 0) { g.translate((Math.random() - 0.5) * 9 * Math.min(1, G.shake), (Math.random() - 0.5) * 9 * Math.min(1, G.shake)); }
      var rem = uncutCount() / G.n;
      var shattered = G.endReason === 'shatter';
      var warm = mixRgb('#cfd4d9', '#c2573a', clamp(G.tension, 0, 1));
      var wc = hexFromRgbStr(warm);
      var aura = g.createRadialGradient(cx, cy, 10, cx, cy, 190);
      aura.addColorStop(0, 'rgba(' + wc + ',' + (shattered ? 0.04 : 0.07 + 0.2 * rem) + ')');
      aura.addColorStop(1, 'rgba(' + wc + ',0)');
      g.fillStyle = aura; g.fillRect(cx - 200, cy - 200, 400, 400);
      for (i = 0; i < G.n; i++) { drawThread(g, G.threads[i], i); }
      if (!shattered) {
        g.beginPath(); g.arc(cx, cy, MED, 0, TAU);
        var mg = g.createRadialGradient(cx, cy - 10, 4, cx, cy, MED);
        mg.addColorStop(0, '#262626'); mg.addColorStop(1, '#0a0a0a');
        g.fillStyle = mg; g.fill();
        g.lineWidth = 2; g.strokeStyle = 'rgba(200,200,200,0.85)'; g.stroke();
        g.beginPath(); g.arc(cx, cy, MED - 12, 0, TAU);
        g.lineWidth = 1; g.strokeStyle = 'rgba(200,200,200,0.4)'; g.stroke();
        // star
        var rot = G.T * 0.35 * (0.3 + rem);
        g.beginPath();
        for (i = 0; i < 16; i++) {
          var rr = (i % 2 === 0) ? 33 : 15, aa = rot + i * Math.PI / 8;
          if (i === 0) { g.moveTo(cx + Math.sin(aa) * rr, cy - Math.cos(aa) * rr); } else { g.lineTo(cx + Math.sin(aa) * rr, cy - Math.cos(aa) * rr); }
        }
        g.closePath();
        g.lineWidth = 1.4; g.strokeStyle = 'rgba(238,238,238,' + (0.25 + 0.65 * rem) + ')'; g.stroke();
        g.fillStyle = 'rgba(225,225,225,' + (0.04 + 0.14 * rem) + ')'; g.fill();
        // cracks
        var cc = Math.ceil(G.tension * 8);
        for (i = 0; i < cc && i < G.cracks.length; i++) {
          var pts = G.cracks[i];
          g.beginPath(); g.moveTo(cx, cy);
          for (var s = 0; s < pts.length; s++) { g.lineTo(cx + pts[s][0], cy + pts[s][1]); }
          g.lineWidth = 4; g.strokeStyle = 'rgba(194,87,58,0.25)'; g.stroke();
          g.lineWidth = 1.4; g.strokeStyle = 'rgba(232,150,125,0.95)'; g.stroke();
        }
      }
      // selection bracket
      if (!G.finished && G.threads[G.sel] && !G.threads[G.sel].cut) {
        var sp = nodePos(G.threads[G.sel]);
        g.beginPath(); g.arc(sp.x, sp.y, 27, 0, TAU);
        g.lineWidth = 1.4; g.strokeStyle = 'rgba(255,255,255,0.9)'; g.stroke();
      }
      // fragments
      for (i = 0; i < G.frags.length; i++) {
        var fr = G.frags[i], fa = clamp(1 - fr.age / 1.3, 0, 1);
        if (fa <= 0) { continue; }
        g.save(); g.translate(fr.x, fr.y); g.rotate(fr.rot); g.globalAlpha = a * fa;
        g.beginPath(); g.moveTo(-fr.size, fr.size * 0.6); g.lineTo(fr.size * 0.2, -fr.size); g.lineTo(fr.size, fr.size * 0.5); g.closePath();
        g.fillStyle = '#1b1b1b'; g.fill(); g.lineWidth = 1.2; g.strokeStyle = 'rgba(195,195,195,0.9)'; g.stroke();
        g.restore();
      }
      g.restore();
      g.globalAlpha = 1;
    };
    return G;
  }
  function hexFromRgbStr(s) { var m = s.match(/\d+/g); return m[0] + ',' + m[1] + ',' + m[2]; }

  /* =====================================================================
   * Controller
   * ===================================================================== */
  function frame(now) {
    if (!S.running) { return; }
    if (typeof now !== 'number') { now = Date.now(); }
    var dt = Math.min(0.05, Math.max(0, (now - S.last) / 1000));
    S.last = now;
    step(dt);
    render();
    S.raf = window.requestAnimationFrame(frame);
  }
  function startLoop() {
    if (S.running) { return; }
    S.running = true;
    S.last = (window.performance && performance.now) ? performance.now() : Date.now();
    S.raf = window.requestAnimationFrame(frame);
  }
  function stopLoop() {
    S.running = false;
    if (S.raf) { window.cancelAnimationFrame(S.raf); S.raf = 0; }
  }

  function step(dt) {
    layout(false);
    var G = S.game;
    stepFx(dt);
    if (!G) { return; }
    if (S.state === 'intro') {
      S.t += dt;
      var idx = Math.min(2, Math.floor(S.t / (INTRO / 3)));
      if (idx !== S.cnt) { S.cnt = idx; setCount(3 - idx); }
      G.update(0, dt);
      if (S.t >= INTRO) {
        S.state = 'play';
        clearCount();
        setFeedback('', '');
      }
    } else if (S.state === 'play') {
      G.update(dt * S.cfg.timeScale, dt);
      if (G.finished) { S.state = 'settle'; S.settleT = 0; S.settleDur = G.endReason === 'shatter' ? 0.95 : 0.65; }
    } else if (S.state === 'settle') {
      G.update(0, dt);
      S.settleT += dt;
      if (S.settleT >= S.settleDur) { enterReveal(); }
    } else if (S.state === 'reveal') {
      G.update(0, dt);
      stepReveal(dt);
    }
  }

  function setCount(n) { elCount.textContent = String(n); retrigger(elCount, 'pop'); }
  function clearCount() { elCount.textContent = ''; elCount.classList.remove('pop'); }

  // Slow drifting dust, like the particles in Skyrim's menus.
  var MOTES = (function () {
    var r = rng32(77), a = [];
    for (var i = 0; i < 38; i++) {
      a.push({ x: r(), y: r(), vx: (r() - 0.5) * 6, vy: -(4 + r() * 9), s: 0.6 + r() * 1.4, a: 0.1 + r() * 0.28, ph: r() * 6.28 });
    }
    return a;
  })();
  function drawMotes(g) {
    var t = (window.performance && performance.now ? performance.now() : Date.now()) / 1000;
    g.fillStyle = '#e6e6e6';
    for (var i = 0; i < MOTES.length; i++) {
      var m = MOTES[i];
      var x = (((m.x * L.W + m.vx * t + Math.sin(t * 0.4 + m.ph) * 12) % L.W) + L.W) % L.W;
      var y = (((m.y * L.H + m.vy * t) % L.H) + L.H) % L.H;
      g.globalAlpha = m.a * (0.6 + 0.4 * Math.sin(t * 0.9 + m.ph));
      g.beginPath(); g.arc(x, y, m.s, 0, TAU); g.fill();
    }
    g.globalAlpha = 1;
  }

  function render() {
    var g = ctx;
    g.setTransform(L.q, 0, 0, L.q, 0, 0);
    g.clearRect(0, 0, L.W, L.H);
    if (!S.game) { return; }
    drawMotes(g);
    var a = S.state === 'intro' ? easeOut(S.t / 0.45) : 1;
    S.game.draw(g, a);
    if (S.state === 'reveal') {
      var d = Math.min(0.9, S.revealT * 1.8);
      var og = g.createLinearGradient(0, 0, L.W, 0);   // same side fade as the stage, so no hard edge shows
      og.addColorStop(0, 'rgba(8,8,9,0)'); og.addColorStop(0.08, 'rgba(8,8,9,' + d + ')');
      og.addColorStop(0.92, 'rgba(8,8,9,' + d + ')'); og.addColorStop(1, 'rgba(8,8,9,0)');
      g.fillStyle = og;
      g.fillRect(0, 0, L.W, L.H);
      // one thin expanding ring behind the tier text
      var col = S.tierColor, k = easeOut(S.revealT / 0.9);
      g.lineWidth = 1.2;
      g.strokeStyle = rgba(col, 0.4 * (1 - k));
      g.beginPath(); g.arc(L.W / 2, L.H / 2, 40 + k * 300, 0, TAU); g.stroke();
    }
    drawFx(g);
  }

  function enterReveal() {
    var G = S.game, cfg = S.cfg;
    var res = G.result();
    S.score = clamp(res.score, 0, 1);
    S.perfect = !!res.perfect;
    var tiers = cfg.tiers;
    S.tierIdx = G.endReason === 'shatter' ? 0 : pickTier(tiers, S.score);
    var tier = tiers[S.tierIdx];
    var col = tierColor(tier, S.tierIdx, tiers.length);
    S.tierColor = col;

    setText(elKicker, cfg.mode === 'enchant' ? 'Enchanting result' : 'Disenchanting result');
    setText(elTier, tier.label);
    elTier.style.color = col;
    retrigger(elTier, 'pop');
    var pct = Math.round(S.score * 100);
    var sub;
    if (G.endReason === 'shatter') { sub = 'The weave snapped and the item shattered.'; }
    else {
      sub = (cfg.mode === 'enchant' ? 'Rune precision ' : 'Unweave precision ') + pct + '%';
      if (G.endReason === 'time') { sub += ' (time ran out)'; }
      if (S.perfect) { sub += ', flawless'; }
    }
    setText(elSub, sub);
    clearEl(elLadder);
    var lc = document.createElement('div'); lc.className = 'rf-lcols';
    var lc1 = document.createElement('span'); lc1.textContent = 'Quality';
    var lc2 = document.createElement('span'); lc2.textContent = 'Needs';
    lc.appendChild(lc1); lc.appendChild(lc2); elLadder.appendChild(lc);
    // best tier first, like a sorted inventory list
    for (var i = tiers.length - 1; i >= 0; i--) {
      var lr = document.createElement('div');
      var l1 = document.createElement('span'), l2 = document.createElement('span');
      lr.className = 'rf-lrow' + (i === S.tierIdx ? ' on' : '');
      l1.textContent = tiers[i].label;
      l2.textContent = tiers[i].min > 0 ? Math.round(tiers[i].min * 100) + '%' : '-';
      if (i === S.tierIdx) { l1.style.color = col; }
      lr.appendChild(l1); lr.appendChild(l2); elLadder.appendChild(lr);
    }
    elGlyph.className = 'rf-glyph';
    elGlyph.style.opacity = '';
    setText(elNote, '');
    elNote.style.color = '';
    elCont.classList.remove('on');

    S.luckyCand = cfg.mode === 'disenchant' && tier.id === 'perfect' && cfg.luckyChance > 0 && G.endReason !== 'shatter';
    S.luckyPhase = S.luckyCand ? 'tier' : '';
    S.lucky = false;
    S.canCont = false;
    S.contAt = 0.65;
    S.revealT = 0;
    S.state = 'reveal';
    stageEl.classList.add('rf-revealing');
    elReveal.classList.add('on');

    var f = tiers.length > 1 ? S.tierIdx / (tiers.length - 1) : 1;
    spawn(L.W / 2, L.H / 2 - 60, col, Math.round(14 + 44 * f), 120 + 150 * f, 1.1, 3.2, f < 0.2 ? 240 : 0);
    if (f > 0.7) { spawn(L.W / 2, L.H / 2 - 60, '#ffffff', 16, 200, 0.8, 2.2, 0); }
  }

  function stepReveal(dt) {
    S.revealT += dt;
    if (S.luckyCand) {
      if (S.luckyPhase === 'tier' && S.revealT > 1.2) {
        S.luckyPhase = 'suspense'; S.susT = 0; S.flick = 0;
        elGlyph.className = 'rf-glyph on';
        setText(elNote, 'The weave trembles...');
        elNote.style.color = '#ffffff';
      } else if (S.luckyPhase === 'suspense') {
        S.susT += dt;
        S.flick -= dt;
        if (S.flick <= 0) { elGlyph.style.opacity = String(0.2 + 0.8 * Math.random()); S.flick = 0.06; }
        if (S.susT >= 1.1) {
          S.lucky = Math.random() < S.cfg.luckyChance;
          S.luckyPhase = 'outcome';
          elGlyph.style.opacity = '';
          if (S.lucky) {
            elGlyph.className = 'rf-glyph on survived';
            setText(elNote, 'The item survived!'); elNote.style.color = '#9cc9ae';
            spawn(L.W / 2, L.H / 2 + 120, '#9cc9ae', 40, 220, 1.0, 3, 0);
          } else {
            elGlyph.className = 'rf-glyph on crumbled';
            setText(elNote, 'The item crumbles.'); elNote.style.color = '#d0705a';
            spawn(L.W / 2, L.H / 2 + 120, '#a7a7a7', 30, 120, 1.1, 3, 200);
          }
          S.contAt = S.revealT + 0.6;
        }
      }
    }
    if (!S.canCont && S.revealT >= S.contAt && (!S.luckyCand || S.luckyPhase === 'outcome')) {
      S.canCont = true;
      setText(elCont, 'Press Space or click to continue');
      elCont.classList.add('on');
    }
  }

  /* ---------- lifecycle ---------- */
  function showRoot() { root.classList.add('rf-on'); }
  function hideRoot() {
    root.classList.remove('rf-on');
    stageEl.classList.remove('rf-revealing');
    elReveal.classList.remove('on');
    elCont.classList.remove('on');
    elGlyph.className = 'rf-glyph';
    clearCount();
  }
  function resetRuntime() {
    stopLoop();
    S.state = 'idle'; S.game = null; S.t = 0; S.cnt = 0; S.canCont = false; S.luckyCand = false; S.luckyPhase = ''; S.lucky = false;
    particles.length = 0; floaters.length = 0;
    clearEl(elRows); clearEl(elBars); clearEl(elKeys);
    setText(elTip, '');
    setFeedback('', '');
  }

  function start(raw) {
    var cfg;
    try { cfg = normalize(raw); } catch (e) { if (window.console) { console.error('rfStart: bad payload', e); } return; }
    if (S.state !== 'idle') { resetRuntime(); hideRoot(); }
    S.cfg = cfg;
    S.finished = false;
    S.tierColor = '#ffffff';
    try { if (document.activeElement && document.activeElement.blur) { document.activeElement.blur(); } } catch (e2) { /* ignore */ }
    showRoot();
    layout(true);
    setText(elMode, cfg.mode === 'enchant' ? 'Enchanting' : 'Disenchanting');
    setText(elItem, cfg.itemName);
    var nameLen = String(cfg.itemName).length;
    elItem.style.fontSize = nameLen > 46 ? '16px' : (nameLen > 38 ? '18px' : (nameLen > 30 ? '20px' : ''));
    setText(elEffect, cfg.effectName ? (cfg.mode === 'enchant' ? 'Imbuing ' : 'Unweaving ') + cfg.effectName : '');
    S.game = cfg.mode === 'enchant' ? makeRings(cfg) : makeUnweave(cfg);
    clearEl(elRows); clearEl(elBars);
    S.game.buildHud(elRows, elBars);
    setText(elTip, cfg.showHints ? S.game.tip : '');
    renderKeys(cfg.showHints ? S.game.keys : []);
    setFeedback('Get ready', '#c8c8c8');
    stageEl.classList.remove('rf-revealing');
    elReveal.classList.remove('on');
    S.state = 'intro'; S.t = 0; S.cnt = 0;
    setCount(3);
    startLoop();
    render();
  }

  function sendResult(obj) {
    if (typeof window.rfResult === 'function') {
      try { window.rfResult(JSON.stringify(obj)); } catch (e) { if (window.console) { console.error('rfResult failed', e); } }
    } else if (window.console) { console.warn('rfResult is not available'); }
  }

  function finish(status) {
    if (S.finished) { return; }
    S.finished = true;
    var cfg = S.cfg;
    var obj;
    if (status === 'done') {
      obj = {
        mode: cfg.mode, status: 'done', score: Math.round(S.score * 10000) / 10000,
        tierId: cfg.tiers[S.tierIdx].id, perfect: S.perfect, lucky: S.lucky
      };
    } else {
      obj = { mode: cfg.mode, status: 'cancelled', score: 0, tierId: '', perfect: false, lucky: false };
    }
    resetRuntime();
    hideRoot();
    sendResult(obj);
  }

  function cancelSilently() {
    if (S.state === 'idle') { return; }
    S.finished = true;
    resetRuntime();
    hideRoot();
  }

  function tryContinue() { if (S.state === 'reveal' && S.canCont) { finish('done'); return true; } return false; }

  /* ---------- input ---------- */
  // Pointer position in stage units (the 1000x680 canvas space). The stage is scaled with CSS zoom, and
  // getBoundingClientRect() / clientX disagree about zoom in WebKit-based hosts (Ultralight), which made every
  // click land far from the threads. So this is computed from the layout instead: root is not zoomed, the
  // stage's margin box is centred in it, and the canvas starts inside the stage border (STAGE_BORDER, = css).
  var STAGE_BORDER = 2;
  function stageCoords(e) {
    var rr = root.getBoundingClientRect();
    var s = L.s || 1;
    var ox = rr.left + (root.clientWidth || rr.width) / 2 - (L.W / 2) * s + STAGE_BORDER * s;
    var oy = rr.top + (root.clientHeight || rr.height) / 2 - (L.H / 2) * s + STAGE_BORDER * s;
    return { x: (e.clientX - ox) / s, y: (e.clientY - oy) / s };
  }
  function onPointer(e, isDown) {
    if (S.state === 'idle') { return; }
    if (isDown) {
      if (S.state === 'reveal') { tryContinue(); return; }
      if (S.state !== 'play' || !S.game) { return; }
      var c = stageCoords(e);
      S.game.pointer(c.x, c.y, true);
    } else if (S.state === 'play' && S.game) {
      var c2 = stageCoords(e);
      S.game.pointer(c2.x, c2.y, false);
    }
  }
  root.addEventListener('mousedown', function (e) { if (e.button === 0) { onPointer(e, true); } });
  root.addEventListener('mousemove', function (e) { onPointer(e, false); });
  root.addEventListener('touchstart', function (e) {
    if (S.state === 'idle') { return; }
    var t = e.touches && e.touches[0];
    if (t) { e.preventDefault(); onPointer({ clientX: t.clientX, clientY: t.clientY }, true); }
  }, false);

  function handledKey(k) {
    return isAction(k) || k === 'Escape' || k === 'Esc' || k === 'ArrowLeft' || k === 'ArrowRight' ||
      k === 'a' || k === 'A' || k === 'd' || k === 'D' || (k.length === 1 && k >= '1' && k <= '9');
  }
  window.addEventListener('keydown', function (e) {
    if (S.state === 'idle') { return; }
    var k = e.key;
    if (typeof k !== 'string') { return; }
    if (k === 'Escape' || k === 'Esc') { e.preventDefault(); finish('cancel'); return; }
    if (handledKey(k)) { e.preventDefault(); }
    if (e.repeat) { return; }
    if (S.state === 'reveal') { if (isAction(k)) { tryContinue(); } return; }
    if (S.state === 'play' && S.game) { S.game.key(k); }
  }, true);
  window.addEventListener('keyup', function (e) {
    if (S.state !== 'idle' && typeof e.key === 'string' && handledKey(e.key)) { e.preventDefault(); }
  }, true);
  window.addEventListener('resize', function () { layout(false); });

  /* ---------- public api ---------- */
  window.rfStart = function (json) { start(json); };
  window.rfCancel = function () { cancelSilently(); };

  if (DEBUG) {
    window.__rfDebug = function () {
      return {
        state: S.state, tierIdx: S.tierIdx, score: S.score, canCont: S.canCont, luckyPhase: S.luckyPhase,
        game: S.game && S.game.debug ? S.game.debug() : null, L: { W: L.W, H: L.H, s: L.s, q: L.q, portrait: L.portrait }
      };
    };
  }

  layout(true);
  var readyTries = 0;
  function tryReady() {
    if (typeof window.rfReady === 'function') {
      try { window.rfReady(''); } catch (e) { /* ignore */ }
      return;
    }
    if (++readyTries < 80) { setTimeout(tryReady, 250); }
  }
  tryReady();
})();
