(function () {
  'use strict';
  var TIERS = {
    enchant: [
      { id: 'failed', label: 'Failed', min: 0 }, { id: 'flawed', label: 'Flawed', min: 0.30 },
      { id: 'standard', label: 'Standard', min: 0.55 }, { id: 'fine', label: 'Fine', min: 0.75 },
      { id: 'superior', label: 'Superior', min: 0.90 }, { id: 'masterwork', label: 'Masterwork', min: 0.97 }
    ],
    disenchant: [
      { id: 'backlash', label: 'Backlash', min: 0 }, { id: 'partial', label: 'Partial', min: 0.35 },
      { id: 'clean', label: 'Clean', min: 0.65 }, { id: 'perfect', label: 'Perfect', min: 0.90 }
    ]
  };
  var KEYS = {
    enchant: [
      [['Space', 'Enter', 'E'], 'Lock the outermost free ring'],
      [['Click', 'Tap'], 'Lock the ring'],
      [['Esc'], 'Cancel the craft']
    ],
    disenchant: [
      [['1', '2', '3', '4', '5', '6'], 'Cut that thread'],
      [['Click', 'Tap'], 'Cut the thread under the cursor'],
      [['←', '→', 'Space'], 'Move the selection, then cut it'],
      [['Esc'], 'Cancel']
    ]
  };
  function $(id) { return document.getElementById(id); }
  var form = $('pv-form'), diff = $('pv-diff'), lucky = $('pv-lucky'), speed = $('pv-speed');
  var mode = 'enchant';

  function counts(d) {
    if (mode === 'enchant') { return (d < 0.34 ? 3 : (d < 0.67 ? 4 : 5)) + ' rings'; }
    return (3 + Math.floor(Math.min(d, 0.999) * 4)) + ' threads';
  }
  function refreshOutputs() {
    $('pv-diff-out').textContent = Number(diff.value).toFixed(2) + ', ' + counts(Number(diff.value));
    $('pv-lucky-out').textContent = Math.round(Number(lucky.value) * 100) + '%';
    $('pv-speed-out').textContent = '×' + Number(speed.value).toFixed(2);
  }
  function refreshMode() {
    mode = $('pv-mode-disenchant').checked ? 'disenchant' : 'enchant';
    lucky.disabled = mode !== 'disenchant';
    $('pv-lucky-note').style.opacity = mode === 'disenchant' ? '1' : '0.5';
    var ul = $('pv-tiers'); ul.textContent = '';
    TIERS[mode].forEach(function (t) {
      var li = document.createElement('li');
      li.textContent = t.label + (t.min > 0 ? ' ≥ ' + Math.round(t.min * 100) + '%' : '');
      ul.appendChild(li);
    });
    var keys = $('pv-keys'); keys.textContent = '';
    KEYS[mode].forEach(function (row) {
      var li = document.createElement('li');
      var k = document.createElement('span'); k.className = 'pv-k';
      row[0].forEach(function (name) { var kb = document.createElement('kbd'); kb.textContent = name; k.appendChild(kb); });
      var d = document.createElement('span'); d.textContent = row[1];
      li.appendChild(k); li.appendChild(d); keys.appendChild(li);
    });
    refreshOutputs();
  }
  function payload() {
    return {
      mode: mode, difficulty: Number(diff.value),
      itemName: $('pv-item').value || 'Unnamed item', effectName: $('pv-effect').value,
      tiers: TIERS[mode], luckyChance: mode === 'disenchant' ? Number(lucky.value) : 0,
      timeScale: Number(speed.value), showHints: $('pv-hints').checked
    };
  }
  form.addEventListener('submit', function (e) {
    e.preventDefault();
    window.rfStart(JSON.stringify(payload()));
    // On phones the controls sit below the game: bring the game panel into view.
    var stageEl = document.querySelector('.rf-root');
    if (stageEl && stageEl.scrollIntoView) { stageEl.scrollIntoView({ block: 'center' }); }
  });
  $('pv-cancel').addEventListener('click', function () {
    window.rfCancel('');
    renderMessage('Aborted from the page. The plugin gets no result in this case.');
  });
  $('pv-wide').addEventListener('click', function () {
    var wide = $('pv').classList.toggle('pv-wide');
    this.setAttribute('aria-pressed', wide ? 'true' : 'false');
    window.dispatchEvent(new Event('resize'));
  });
  [diff, lucky, speed].forEach(function (el) { el.addEventListener('input', refreshOutputs); });
  $('pv-mode-enchant').addEventListener('change', refreshMode);
  $('pv-mode-disenchant').addEventListener('change', refreshMode);

  var out = $('pv-result');
  function renderMessage(text) {
    out.textContent = '';
    var p = document.createElement('p'); p.className = 'pv-sub'; p.textContent = text; out.appendChild(p);
  }
  var TIER_COL = { failed: 'var(--bad)', backlash: 'var(--bad)', perfect: 'var(--gold)', masterwork: 'var(--gold)', clean: 'var(--ok)', fine: 'var(--ok)' };
  window.rfResult = function (s) {
    var o;
    try { o = JSON.parse(s); } catch (e) { renderMessage('Could not read the result: ' + s); return; }
    out.textContent = '';
    var top = document.createElement('div'); top.className = 'pv-result-top';
    var tier = document.createElement('span'); tier.className = 'pv-result-tier';
    var label = o.tierId || 'none';
    (TIERS[o.mode] || []).forEach(function (t) { if (t.id === o.tierId) { label = t.label; } });
    tier.textContent = o.status === 'cancelled' ? 'Cancelled' : label;
    if (TIER_COL[o.tierId]) { tier.style.color = TIER_COL[o.tierId]; }
    var meta = document.createElement('span'); meta.className = 'pv-result-meta';
    meta.textContent = (o.mode === 'enchant' ? 'Rune Rings' : 'Unweave Threads') + ', score ' + Math.round(o.score * 100) + '%';
    top.appendChild(tier); top.appendChild(meta); out.appendChild(top);
    var flags = document.createElement('div'); flags.className = 'pv-flags'; flags.style.margin = '10px 0';
    [['perfect', o.perfect], ['lucky', o.lucky]].forEach(function (f) {
      var s2 = document.createElement('span'); s2.className = 'pv-flag' + (f[1] ? ' on' : '');
      s2.textContent = f[0] + ': ' + (f[1] ? 'yes' : 'no'); flags.appendChild(s2);
    });
    if (o.status === 'cancelled') {
      var c = document.createElement('span'); c.className = 'pv-flag bad'; c.textContent = 'status: cancelled'; flags.appendChild(c);
    }
    out.appendChild(flags);
    var pre = document.createElement('pre'); pre.className = 'pv-json'; pre.textContent = JSON.stringify(o, null, 2);
    out.appendChild(pre);
  };
  refreshMode();
})();
