/* ==========================================================================
   Lumice Continuous CI Benchmarks Dashboard (/bench/)
   Directly reads external adjacent bench/data.js (window.BENCHMARK_DATA).
   ========================================================================== */

import { captureFocus, readCssVar, renderLineChart, restoreFocus } from "./chart_kit.js";
import {
  REPO_URL,
  formatMetricValue,
  formatSignedDelta,
  formatUtcDate,
  formatUtcDateTime,
  t,
} from "./i18n.js";
import { getLang, initShell } from "./shell.js";

initShell("bench");

const PREFERRED_METRICS = [
  "Single-worker Throughput",
  "Multi-worker Throughput",
  "Parallel Efficiency",
];

const PREFERRED_PLATFORMS = [
  "macOS ARM64",
  "Ubuntu ARM64",
  "Ubuntu x86_64",
  "Windows MSVC x86_64",
];

const SERIES_VARS = [
  "--series-0",
  "--series-1",
  "--series-2",
  "--series-3",
  "--series-4",
  "--series-5",
  "--series-6",
];

function escapeHtml(str) {
  return String(str ?? "")
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;");
}

function firstLine(msg) {
  if (!msg) return "";
  return String(msg).split(/\r?\n/)[0].trim();
}

function parseExtra(extra) {
  if (!extra) return "";
  // The published runner metadata stores line breaks as a literal backslash-n pair
  // (double-escaped upstream); treat both forms as separators for display only.
  return String(extra)
    .split(/\r?\n|\\n/)
    .map((line) => line.replace(/\s+/g, " ").trim())
    .filter(Boolean)
    .join(" · ");
}

function buildModel(raw) {
  if (!raw || typeof raw !== "object" || !raw.entries || typeof raw.entries !== "object") {
    return null;
  }
  const entryKeys = Object.keys(raw.entries);
  const metricKeys = [
    ...PREFERRED_METRICS.filter((k) => entryKeys.includes(k)),
    ...entryKeys.filter((k) => !PREFERRED_METRICS.includes(k)).sort(),
  ];

  const platformSet = new Set();
  const metrics = {};

  for (const mk of metricKeys) {
    const rawRuns = Array.isArray(raw.entries[mk]) ? raw.entries[mk] : [];
    let unit = "";
    const runs = rawRuns.map((r, idx) => {
      const byPlatform = new Map();
      const benches = Array.isArray(r.benches) ? r.benches : [];
      for (const b of benches) {
        if (!b || !b.name) continue;
        platformSet.add(b.name);
        if (!unit && b.unit) unit = b.unit;
        byPlatform.set(b.name, {
          value: Number.isFinite(Number(b.value)) ? Number(b.value) : null,
          unit: b.unit || unit,
          extra: b.extra ? parseExtra(b.extra) : "",
        });
      }
      return {
        rawIndex: idx,
        date: Number(r.date),
        commit: r.commit || {},
        tool: r.tool || "",
        byPlatform,
      };
    });
    metrics[mk] = {
      key: mk,
      unit: unit || (mk === "Parallel Efficiency" ? "%" : "rays/sec"),
      runs,
    };
  }

  const platforms = [
    ...PREFERRED_PLATFORMS.filter((p) => platformSet.has(p)),
    ...[...platformSet].filter((p) => !PREFERRED_PLATFORMS.includes(p)).sort(),
  ];

  return {
    lastUpdate: raw.lastUpdate || null,
    repoUrl: raw.repoUrl || REPO_URL,
    metricKeys,
    platforms,
    metrics,
  };
}

const rawData = window.__LUMICE_BENCH_LOAD_ERROR__ ? null : window.BENCHMARK_DATA;
const model = buildModel(rawData);

const ui = {
  metricView: "all", // "all" | metricKey
  xMode: "sequence", // "sequence" | "time"
  windowSize: 0, // 0 = all, else 10 | 30 | 50
  yMode: "auto", // "auto" | "zero"
  visiblePlatforms: new Set(model ? model.platforms : []),
  activeRunOffsetFromEnd: 0, // 0 = latest run in current window
  compareEnabled: false,
  compareMetric: model && model.metricKeys[0] ? model.metricKeys[0] : "",
  compareBaseIdx: 0,
  compareTargetIdx: 0,
  tableExpanded: false,
};

function platformColor(platformName) {
  if (!model) return "#2563eb";
  const idx = model.platforms.indexOf(platformName);
  const v = SERIES_VARS[(idx >= 0 ? idx : 0) % SERIES_VARS.length];
  return readCssVar(v) || "#2563eb";
}

function metricDisplayName(mk, lang) {
  const key = `bench.metric.${mk}`;
  const val = t(lang, key);
  return val === key ? mk : val;
}

function metricDescription(mk, lang) {
  const key = `bench.metricDesc.${mk}`;
  const val = t(lang, key);
  return val === key ? "" : val;
}

function getWindowRuns(metric) {
  const runs = metric.runs;
  if (!runs.length) return [];
  if (ui.windowSize > 0 && runs.length > ui.windowSize) {
    return runs.slice(runs.length - ui.windowSize);
  }
  return runs;
}

function getPrimaryMetric() {
  if (!model || !model.metricKeys.length) return null;
  if (ui.metricView !== "all" && model.metrics[ui.metricView]) {
    return model.metrics[ui.metricView];
  }
  return model.metrics[model.metricKeys[0]];
}

function activeIndexFor(runs) {
  if (!runs.length) return 0;
  const idx = runs.length - 1 - ui.activeRunOffsetFromEnd;
  return Math.max(0, Math.min(runs.length - 1, idx));
}

function setActiveIndex(idx, totalLen) {
  const clamped = Math.max(0, Math.min(totalLen - 1, idx));
  ui.activeRunOffsetFromEnd = Math.max(0, totalLen - 1 - clamped);
  renderChartsAndInspectors();
}

function setupDownloadButton() {
  const btn = document.getElementById("bench-download-btn");
  if (!btn || !rawData) return;
  btn.hidden = false;
  btn.addEventListener("click", () => {
    const blob = new Blob([JSON.stringify(rawData, null, 2)], { type: "application/json" });
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = "lumice_benchmark_data.json";
    document.body.appendChild(a);
    a.click();
    a.remove();
    window.setTimeout(() => URL.revokeObjectURL(url), 1000);
  });
}

function renderProvenance() {
  const el = document.getElementById("bench-provenance");
  if (!el) return;
  const lang = getLang();
  if (!model || !model.metricKeys.length) {
    el.innerHTML = "";
    return;
  }
  const primary = model.metrics[model.metricKeys[0]];
  const runs = primary.runs;
  const parts = [];
  if (model.lastUpdate) {
    parts.push(
      `<span><strong>${escapeHtml(t(lang, "bench.meta.updated"))}:</strong> <span class="mono">${escapeHtml(formatUtcDateTime(model.lastUpdate))}</span></span>`
    );
  }
  parts.push(
    `<span><strong>${escapeHtml(t(lang, "bench.meta.runs"))}:</strong> <span class="mono">${runs.length}</span></span>`
  );
  if (runs.length > 0) {
    const firstD = formatUtcDate(runs[0].date);
    const lastD = formatUtcDate(runs[runs.length - 1].date);
    parts.push(
      `<span><strong>${escapeHtml(t(lang, "bench.meta.span"))}:</strong> <span class="mono">${escapeHtml(firstD)} → ${escapeHtml(lastD)}</span></span>`
    );
    const latestCommit = runs[runs.length - 1].commit || {};
    if (latestCommit.id) {
      const sha = String(latestCommit.id).slice(0, 9);
      const url = latestCommit.url || `${model.repoUrl}/commit/${latestCommit.id}`;
      parts.push(
        `<span><strong>${escapeHtml(t(lang, "bench.meta.latestCommit"))}:</strong> <a class="mono" href="${escapeHtml(url)}" target="_blank" rel="noopener noreferrer">${escapeHtml(sha)}</a></span>`
      );
    }
  }
  el.innerHTML = parts.join("");
}

function renderInspectorHtml(metric, runs, idx, lang) {
  if (!runs.length) {
    return `<div class="state-panel"><p>${escapeHtml(t(lang, "bench.empty.noRuns"))}</p></div>`;
  }
  const run = runs[idx];
  const prevRun = idx > 0 ? runs[idx - 1] : null;
  const commit = run.commit || {};
  const sha = commit.id ? String(commit.id).slice(0, 9) : "—";
  const commitUrl = commit.url || (commit.id ? `${model.repoUrl}/commit/${commit.id}` : "");
  const subject = firstLine(commit.message);
  const gapDays =
    prevRun && Number.isFinite(run.date) && Number.isFinite(prevRun.date)
      ? (run.date - prevRun.date) / 86400_000
      : null;

  const visiblePlatforms = model.platforms.filter((p) => ui.visiblePlatforms.has(p));
  const cards = visiblePlatforms.map((plat) => {
    const rec = run.byPlatform.get(plat);
    const prevRec = prevRun ? prevRun.byPlatform.get(plat) : null;
    const color = platformColor(plat);
    if (!rec || rec.value === null) {
      return `
        <div class="inspector-row">
          <div class="inspector-row-top">
            <span class="legend-swatch" style="background:${color}"></span>
            <span>${escapeHtml(plat)}</span>
          </div>
          <div class="inspector-row-val">—</div>
          <div class="inspector-row-sub">${escapeHtml(t(lang, "bench.inspector.missing"))}</div>
        </div>
      `;
    }
    let deltaHtml = `<span class="delta-flat">${escapeHtml(t(lang, "bench.inspector.noPrev"))}</span>`;
    if (prevRec && prevRec.value !== null) {
      const d = formatSignedDelta(rec.value - prevRec.value, prevRec.value, metric.unit, lang);
      deltaHtml = `${escapeHtml(t(lang, "bench.inspector.vsPrev"))}: <span class="${d.cls}">${escapeHtml(d.text)}</span>`;
    }
    const extraLine = rec.extra ? `<div class="inspector-row-sub">${escapeHtml(rec.extra)}</div>` : "";
    return `
      <div class="inspector-row">
        <div class="inspector-row-top">
          <span class="legend-swatch" style="background:${color}"></span>
          <span>${escapeHtml(plat)}</span>
        </div>
        <div class="inspector-row-val">${escapeHtml(formatMetricValue(rec.value, metric.unit, lang))}</div>
        <div class="inspector-row-sub">${deltaHtml}</div>
        ${extraLine}
      </div>
    `;
  });

  const gapHtml =
    gapDays !== null && gapDays >= 1.0
      ? `<span class="mono" style="color:var(--ink-muted)">${escapeHtml(t(lang, "bench.inspector.gapNote", { days: gapDays.toFixed(1) }))}</span>`
      : "";

  return `
    <div class="inspector-box" data-inspector-metric="${escapeHtml(metric.key)}">
      <div class="inspector-head">
        <div>
          <strong>${escapeHtml(t(lang, "bench.inspector.run", { i: idx + 1, n: runs.length }))}</strong>
          · <span class="mono">${escapeHtml(formatUtcDateTime(run.date))}</span>
          ${commitUrl ? ` · <a class="inspector-commit" href="${escapeHtml(commitUrl)}" target="_blank" rel="noopener noreferrer">${escapeHtml(sha)}</a>` : ""}
          ${gapHtml ? ` · ${gapHtml}` : ""}
        </div>
        <div class="inspector-nav">
          <button type="button" class="btn btn-sm" data-step-run="-1" ${idx <= 0 ? "disabled" : ""}>${escapeHtml(t(lang, "bench.inspector.prev"))}</button>
          <button type="button" class="btn btn-sm" data-step-run="1" ${idx >= runs.length - 1 ? "disabled" : ""}>${escapeHtml(t(lang, "bench.inspector.next"))}</button>
        </div>
      </div>
      ${subject ? `<p class="inspector-subject">${escapeHtml(subject)}</p>` : ""}
      <div class="inspector-grid">${cards.join("")}</div>
    </div>
  `;
}

function renderCompareSection(lang) {
  const primary = model.metrics[ui.compareMetric] || getPrimaryMetric();
  if (!primary || primary.runs.length < 2) return "";
  const runs = getWindowRuns(primary);
  if (runs.length < 2) return "";

  const baseIdx = Math.max(0, Math.min(runs.length - 1, ui.compareBaseIdx));
  const targetIdx = Math.max(0, Math.min(runs.length - 1, ui.compareTargetIdx));
  const baseRun = runs[baseIdx];
  const targetRun = runs[targetIdx];

  const optionsHtml = (selectedIdx) =>
    runs
      .map((r, i) => {
        const sha = r.commit && r.commit.id ? String(r.commit.id).slice(0, 8) : `#${i + 1}`;
        const label = `#${i + 1} · ${formatUtcDate(r.date)} · ${sha}`;
        return `<option value="${i}" ${i === selectedIdx ? "selected" : ""}>${escapeHtml(label)}</option>`;
      })
      .join("");

  const metricOpts = model.metricKeys
    .map(
      (mk) =>
        `<option value="${escapeHtml(mk)}" ${mk === primary.key ? "selected" : ""}>${escapeHtml(metricDisplayName(mk, lang))}</option>`
    )
    .join("");

  let tableHtml = "";
  if (ui.compareEnabled) {
    const rows = model.platforms
      .filter((p) => ui.visiblePlatforms.has(p))
      .map((plat) => {
        const b = baseRun.byPlatform.get(plat);
        const cur = targetRun.byPlatform.get(plat);
        const bStr = b && b.value !== null ? formatMetricValue(b.value, primary.unit, lang) : "—";
        const tStr = cur && cur.value !== null ? formatMetricValue(cur.value, primary.unit, lang) : "—";
        let deltaCell = `<span class="delta-flat">—</span>`;
        if (b && b.value !== null && cur && cur.value !== null) {
          const d = formatSignedDelta(cur.value - b.value, b.value, primary.unit, lang);
          deltaCell = `<span class="${d.cls}">${escapeHtml(d.text)}</span>`;
        }
        return `
          <tr>
            <td><span class="legend-swatch" style="display:inline-block;vertical-align:middle;margin-right:0.45rem;background:${platformColor(plat)}"></span>${escapeHtml(plat)}</td>
            <td class="num">${escapeHtml(bStr)}</td>
            <td class="num">${escapeHtml(tStr)}</td>
            <td class="num">${deltaCell}</td>
          </tr>
        `;
      })
      .join("");

    tableHtml = `
      <div class="table-wrap" style="margin-top:0.75rem">
        <table class="data-table">
          <thead>
            <tr>
              <th>${escapeHtml(t(lang, "bench.compare.thPlatform"))}</th>
              <th class="num">${escapeHtml(t(lang, "bench.compare.thBase"))} (#${baseIdx + 1})</th>
              <th class="num">${escapeHtml(t(lang, "bench.compare.thTarget"))} (#${targetIdx + 1})</th>
              <th class="num">${escapeHtml(t(lang, "bench.compare.thDelta"))}</th>
            </tr>
          </thead>
          <tbody>${rows}</tbody>
        </table>
      </div>
    `;
  }

  return `
    <div class="chart-card">
      <div class="compare-strip" style="margin-bottom:0">
        <label class="ctrl-toggle">
          <input type="checkbox" id="bench-compare-toggle" ${ui.compareEnabled ? "checked" : ""}>
          <span>${escapeHtml(t(lang, "bench.compare.title"))}</span>
        </label>
        ${
          ui.compareEnabled
            ? `
          <label>${escapeHtml(t(lang, "bench.compare.metric"))}:
            <select id="bench-compare-metric">${metricOpts}</select>
          </label>
          <label>${escapeHtml(t(lang, "bench.compare.base"))}:
            <select id="bench-compare-base">${optionsHtml(baseIdx)}</select>
          </label>
          <label>${escapeHtml(t(lang, "bench.compare.target"))}:
            <select id="bench-compare-target">${optionsHtml(targetIdx)}</select>
          </label>
        `
            : ""
        }
      </div>
      ${tableHtml}
    </div>
  `;
}

function renderRunTable(lang) {
  const primary = getPrimaryMetric();
  if (!primary || !primary.runs.length) return "";
  const runs = getWindowRuns(primary);
  const activeIdx = activeIndexFor(runs);
  const total = runs.length;
  const sliceStart = ui.tableExpanded ? 0 : Math.max(0, total - 15);
  const visiblePlatforms = model.platforms.filter((p) => ui.visiblePlatforms.has(p));

  const rows = [];
  for (let i = total - 1; i >= sliceStart; i -= 1) {
    const r = runs[i];
    const sha = r.commit && r.commit.id ? String(r.commit.id).slice(0, 8) : "—";
    const subject = firstLine(r.commit && r.commit.message);
    const selectedStyle =
      i === activeIdx ? ' style="background:var(--accent-soft)"' : "";
    const cells = visiblePlatforms
      .map((p) => {
        const rec = r.byPlatform.get(p);
        const val =
          rec && rec.value !== null
            ? formatMetricValue(rec.value, primary.unit, lang)
            : "—";
        return `<td class="num">${escapeHtml(val)}</td>`;
      })
      .join("");
    rows.push(`
      <tr data-table-run-idx="${i}" tabindex="0" style="cursor:pointer"${selectedStyle}>
        <td class="num">#${i + 1}</td>
        <td class="mono" style="white-space:nowrap">${escapeHtml(formatUtcDate(r.date))}</td>
        <td><span class="mono">${escapeHtml(sha)}</span> ${escapeHtml(subject.slice(0, 64))}${subject.length > 64 ? "…" : ""}</td>
        ${cells}
      </tr>
    `);
  }

  const toggleBtn =
    total > 15
      ? `<button type="button" class="btn btn-sm" id="bench-table-toggle">${escapeHtml(
          ui.tableExpanded
            ? t(lang, "bench.table.showLess")
            : t(lang, "bench.table.showMore", { n: total })
        )}</button>`
      : "";

  return `
    <section class="panel-card" style="margin-top:1.25rem">
      <div class="chart-card-head">
        <div>
          <h2 class="chart-card-title">${escapeHtml(t(lang, "bench.table.title"))} — ${escapeHtml(metricDisplayName(primary.key, lang))}</h2>
          <p style="margin:0.2rem 0 0;font-size:0.82rem;color:var(--ink-muted)">${escapeHtml(t(lang, "bench.table.subtitle"))}</p>
        </div>
        ${toggleBtn}
      </div>
      <div class="table-wrap">
        <table class="data-table">
          <thead>
            <tr>
              <th class="num">#</th>
              <th>${escapeHtml(t(lang, "bench.table.date"))}</th>
              <th>${escapeHtml(t(lang, "bench.table.commit"))}</th>
              ${visiblePlatforms.map((p) => `<th class="num">${escapeHtml(p)}</th>`).join("")}
            </tr>
          </thead>
          <tbody>${rows.join("")}</tbody>
        </table>
      </div>
    </section>
  `;
}

let resizeObserver = null;

function renderChartsAndInspectors() {
  const lang = getLang();
  const rootEl = document.getElementById("bench-root");
  const focusToken = captureFocus(rootEl);
  const visibleMetrics =
    ui.metricView === "all"
      ? model.metricKeys
      : model.metricKeys.filter((k) => k === ui.metricView);

  for (const mk of visibleMetrics) {
    const metric = model.metrics[mk];
    const runs = getWindowRuns(metric);
    const chartEl = document.querySelector(`[data-chart-metric="${CSS.escape(mk)}"]`);
    const inspWrap = document.querySelector(`[data-insp-wrap="${CSS.escape(mk)}"]`);
    if (!chartEl || !inspWrap) continue;

    const visiblePlatforms = model.platforms.filter((p) => ui.visiblePlatforms.has(p));
    if (!runs.length) {
      chartEl.innerHTML = `<div class="state-panel"><p>${escapeHtml(t(lang, "bench.empty.noRuns"))}</p></div>`;
      inspWrap.innerHTML = "";
      continue;
    }
    if (!visiblePlatforms.length) {
      chartEl.innerHTML = `<div class="state-panel is-warning"><p>${escapeHtml(t(lang, "bench.empty.noSeries"))}</p></div>`;
      inspWrap.innerHTML = "";
      continue;
    }

    const idx = activeIndexFor(runs);
    const points = runs.map((r, i) => ({
      xValue: r.date,
      xLabel: formatUtcDate(r.date),
      shortLabel:
        ui.xMode === "time"
          ? formatUtcDate(r.date).slice(5)
          : `#${i + 1} ${formatUtcDate(r.date).slice(5)}`,
    }));

    const series = visiblePlatforms.map((plat) => ({
      key: plat,
      label: plat,
      color: platformColor(plat),
      values: runs.map((r) => {
        const rec = r.byPlatform.get(plat);
        return rec ? rec.value : null;
      }),
    }));

    renderLineChart(chartEl, {
      points,
      series,
      unit: metric.unit,
      yMode: ui.yMode,
      xMode: ui.xMode,
      activeIndex: idx,
      referenceLine:
        metric.unit === "%" ? { value: 100, label: "100%" } : null,
      height: ui.metricView === "all" ? 260 : 330,
      ariaLabel: `${metricDisplayName(mk, lang)} chart`,
      onSelect: (nextIdx) => setActiveIndex(nextIdx, runs.length),
    });

    inspWrap.innerHTML = renderInspectorHtml(metric, runs, idx, lang);
    inspWrap.querySelectorAll("[data-step-run]").forEach((btn) => {
      btn.addEventListener("click", () => {
        const delta = Number(btn.getAttribute("data-step-run"));
        setActiveIndex(idx + delta, runs.length);
      });
    });
  }

  // Highlight active row in run table
  const primary = getPrimaryMetric();
  if (primary) {
    const activeIdx = activeIndexFor(getWindowRuns(primary));
    document.querySelectorAll("[data-table-run-idx]").forEach((tr) => {
      const i = Number(tr.getAttribute("data-table-run-idx"));
      tr.style.background = i === activeIdx ? "var(--accent-soft)" : "";
    });
  }
  restoreFocus(rootEl, focusToken);
}

function renderDashboard() {
  const root = document.getElementById("bench-root");
  if (!root) return;
  const lang = getLang();
  const focusToken = captureFocus(root);
  renderProvenance();

  if (!model) {
    root.innerHTML = `
      <div class="state-panel is-error" role="alert">
        <h2>${escapeHtml(t(lang, "bench.empty.title"))}</h2>
        <p>${escapeHtml(t(lang, "bench.empty.missing"))}</p>
      </div>
    `;
    return;
  }

  if (!model.metricKeys.length) {
    root.innerHTML = `
      <div class="state-panel is-warning" role="status">
        <h2>${escapeHtml(t(lang, "bench.empty.title"))}</h2>
        <p>${escapeHtml(t(lang, "bench.empty.noEntries"))}</p>
      </div>
    `;
    return;
  }

  const primary = getPrimaryMetric();
  const maxRuns = primary ? primary.runs.length : 0;
  const winOptions = [10, 30, 50].filter((n) => n < maxRuns);

  // Latest KPI summary cards (one per platform on the active primary metric)
  const latestRun = primary && primary.runs.length ? primary.runs[primary.runs.length - 1] : null;
  const prevRun = primary && primary.runs.length > 1 ? primary.runs[primary.runs.length - 2] : null;
  const kpiCards = model.platforms
    .map((plat) => {
      const rec = latestRun ? latestRun.byPlatform.get(plat) : null;
      const prev = prevRun ? prevRun.byPlatform.get(plat) : null;
      const valText =
        rec && rec.value !== null ? formatMetricValue(rec.value, primary.unit, lang) : "—";
      let subHtml = escapeHtml(metricDisplayName(primary.key, lang));
      if (rec && rec.value !== null && prev && prev.value !== null) {
        const d = formatSignedDelta(rec.value - prev.value, prev.value, primary.unit, lang);
        subHtml = `${escapeHtml(t(lang, "bench.inspector.vsPrev"))}: <span class="${d.cls}">${escapeHtml(d.text)}</span>`;
      }
      const cpuLine = rec && rec.extra ? `<div class="kpi-sub">${escapeHtml(rec.extra)}</div>` : "";
      return `
        <div class="kpi-card">
          <div class="kpi-label">
            <span class="legend-swatch" style="display:inline-block;vertical-align:middle;margin-right:0.4rem;background:${platformColor(plat)}"></span>
            ${escapeHtml(plat)}
          </div>
          <div class="kpi-value">${escapeHtml(valText)}</div>
          <div class="kpi-sub">${subHtml}</div>
          ${cpuLine}
        </div>
      `;
    })
    .join("");

  // Metric tabs
  const metricBtns = [
    `<button type="button" class="ctrl-btn" data-metric-view="all" aria-pressed="${ui.metricView === "all"}">${escapeHtml(t(lang, "bench.ctrl.all3"))}</button>`,
    ...model.metricKeys.map(
      (mk) =>
        `<button type="button" class="ctrl-btn" data-metric-view="${escapeHtml(mk)}" aria-pressed="${ui.metricView === mk}">${escapeHtml(metricDisplayName(mk, lang))}</button>`
    ),
  ].join("");

  // Window buttons
  const winBtns = [
    ...winOptions.map(
      (n) =>
        `<button type="button" class="ctrl-btn" data-win-size="${n}" aria-pressed="${ui.windowSize === n}">${escapeHtml(t(lang, "bench.ctrl.winLast", { n }))}</button>`
    ),
    `<button type="button" class="ctrl-btn" data-win-size="0" aria-pressed="${ui.windowSize === 0}">${escapeHtml(t(lang, "bench.ctrl.winAll", { n: maxRuns }))}</button>`,
  ].join("");

  // Platform legend chips
  const legendChips = model.platforms
    .map((plat) => {
      const active = ui.visiblePlatforms.has(plat);
      return `
        <button type="button" class="legend-chip" data-platform-toggle="${escapeHtml(plat)}" aria-pressed="${active}" title="${escapeHtml(t(lang, "bench.legend.soloTip"))}">
          <span class="legend-swatch" style="background:${platformColor(plat)}"></span>
          <span>${escapeHtml(plat)}</span>
        </button>
      `;
    })
    .join("");

  const visibleMetrics =
    ui.metricView === "all"
      ? model.metricKeys
      : model.metricKeys.filter((k) => k === ui.metricView);

  const chartCards = visibleMetrics
    .map((mk) => {
      const metric = model.metrics[mk];
      const desc = metricDescription(mk, lang);
      return `
        <section class="chart-card">
          <div class="chart-card-head">
            <div>
              <h2 class="chart-card-title">${escapeHtml(metricDisplayName(mk, lang))}</h2>
              ${desc ? `<p style="margin:0.2rem 0 0;font-size:0.82rem;color:var(--ink-muted)">${escapeHtml(desc)}</p>` : ""}
            </div>
            <span class="chart-card-meta">${escapeHtml(metric.unit)}</span>
          </div>
          <div class="chart-viewport" tabindex="0" data-chart-metric="${escapeHtml(mk)}"></div>
          <div class="chart-hint">
            <span>${escapeHtml(t(lang, "bench.hint"))}</span>
          </div>
          <div data-insp-wrap="${escapeHtml(mk)}"></div>
        </section>
      `;
    })
    .join("");

  // Ensure compare defaults are valid
  const cmpRuns = getWindowRuns(model.metrics[ui.compareMetric] || primary);
  if (cmpRuns.length >= 2 && ui.compareTargetIdx === 0 && ui.compareBaseIdx === 0) {
    ui.compareBaseIdx = 0;
    ui.compareTargetIdx = cmpRuns.length - 1;
  }

  root.innerHTML = `
    <section class="kpi-grid" aria-label="Latest platform readings">${kpiCards}</section>

    <section class="controls-panel" aria-label="Benchmark chart controls">
      <div class="control-group">
        <span class="control-label">${escapeHtml(t(lang, "bench.ctrl.metric"))}</span>
        <div class="btn-group">${metricBtns}</div>
      </div>

      <div class="control-group">
        <span class="control-label">${escapeHtml(t(lang, "bench.ctrl.window"))}</span>
        <div class="btn-group">${winBtns}</div>
      </div>

      <div class="control-group">
        <span class="control-label">${escapeHtml(t(lang, "bench.ctrl.xaxis"))}</span>
        <div class="btn-group">
          <button type="button" class="ctrl-btn" data-x-mode="sequence" aria-pressed="${ui.xMode === "sequence"}">${escapeHtml(t(lang, "bench.ctrl.xSeq"))}</button>
          <button type="button" class="ctrl-btn" data-x-mode="time" aria-pressed="${ui.xMode === "time"}">${escapeHtml(t(lang, "bench.ctrl.xTime"))}</button>
        </div>
      </div>

      <div class="control-group">
        <span class="control-label">${escapeHtml(t(lang, "bench.ctrl.yscale"))}</span>
        <div class="btn-group">
          <button type="button" class="ctrl-btn" data-y-mode="auto" aria-pressed="${ui.yMode === "auto"}">${escapeHtml(t(lang, "bench.ctrl.yAuto"))}</button>
          <button type="button" class="ctrl-btn" data-y-mode="zero" aria-pressed="${ui.yMode === "zero"}">${escapeHtml(t(lang, "bench.ctrl.yZero"))}</button>
        </div>
      </div>
    </section>

    <div class="legend-bar" role="group" aria-label="${escapeHtml(t(lang, "bench.ctrl.platforms"))}">
      ${legendChips}
      <div class="legend-util">
        <button type="button" class="btn btn-sm" id="bench-platforms-all">${escapeHtml(t(lang, "bench.legend.showAll"))}</button>
      </div>
    </div>

    ${chartCards}
    ${renderCompareSection(lang)}
    ${renderRunTable(lang)}
  `;

  // Wire controls
  root.querySelectorAll("[data-metric-view]").forEach((btn) => {
    btn.addEventListener("click", () => {
      ui.metricView = btn.getAttribute("data-metric-view");
      renderDashboard();
    });
  });

  root.querySelectorAll("[data-win-size]").forEach((btn) => {
    btn.addEventListener("click", () => {
      ui.windowSize = Number(btn.getAttribute("data-win-size"));
      ui.activeRunOffsetFromEnd = 0;
      const r = getWindowRuns(model.metrics[ui.compareMetric] || getPrimaryMetric());
      ui.compareBaseIdx = 0;
      ui.compareTargetIdx = Math.max(0, r.length - 1);
      renderDashboard();
    });
  });

  root.querySelectorAll("[data-x-mode]").forEach((btn) => {
    btn.addEventListener("click", () => {
      ui.xMode = btn.getAttribute("data-x-mode");
      renderDashboard();
    });
  });

  root.querySelectorAll("[data-y-mode]").forEach((btn) => {
    btn.addEventListener("click", () => {
      ui.yMode = btn.getAttribute("data-y-mode");
      renderDashboard();
    });
  });

  root.querySelectorAll("[data-platform-toggle]").forEach((btn) => {
    const plat = btn.getAttribute("data-platform-toggle");
    btn.addEventListener("click", () => {
      if (ui.visiblePlatforms.has(plat)) ui.visiblePlatforms.delete(plat);
      else ui.visiblePlatforms.add(plat);
      renderDashboard();
    });
    btn.addEventListener("dblclick", () => {
      ui.visiblePlatforms = new Set([plat]);
      renderDashboard();
    });
  });

  const allBtn = document.getElementById("bench-platforms-all");
  if (allBtn) {
    allBtn.addEventListener("click", () => {
      ui.visiblePlatforms = new Set(model.platforms);
      renderDashboard();
    });
  }

  const cmpToggle = document.getElementById("bench-compare-toggle");
  if (cmpToggle) {
    cmpToggle.addEventListener("change", () => {
      ui.compareEnabled = cmpToggle.checked;
      renderDashboard();
    });
  }
  const cmpMetric = document.getElementById("bench-compare-metric");
  if (cmpMetric) {
    cmpMetric.addEventListener("change", () => {
      ui.compareMetric = cmpMetric.value;
      renderDashboard();
    });
  }
  const cmpBase = document.getElementById("bench-compare-base");
  if (cmpBase) {
    cmpBase.addEventListener("change", () => {
      ui.compareBaseIdx = Number(cmpBase.value);
      renderDashboard();
    });
  }
  const cmpTarget = document.getElementById("bench-compare-target");
  if (cmpTarget) {
    cmpTarget.addEventListener("change", () => {
      ui.compareTargetIdx = Number(cmpTarget.value);
      renderDashboard();
    });
  }

  const tableToggle = document.getElementById("bench-table-toggle");
  if (tableToggle) {
    tableToggle.addEventListener("click", () => {
      ui.tableExpanded = !ui.tableExpanded;
      renderDashboard();
    });
  }

  root.querySelectorAll("[data-table-run-idx]").forEach((tr) => {
    const selectRow = () => {
      const idx = Number(tr.getAttribute("data-table-run-idx"));
      const r = getWindowRuns(getPrimaryMetric());
      setActiveIndex(idx, r.length);
    };
    tr.addEventListener("click", selectRow);
    tr.addEventListener("keydown", (ev) => {
      if (ev.key === "Enter" || ev.key === " ") {
        ev.preventDefault();
        selectRow();
      }
    });
  });

  renderChartsAndInspectors();
  restoreFocus(root, focusToken);

  if (resizeObserver) resizeObserver.disconnect();
  if (typeof ResizeObserver === "function") {
    let lastW = root.clientWidth;
    resizeObserver = new ResizeObserver(() => {
      if (Math.abs(root.clientWidth - lastW) > 6) {
        lastW = root.clientWidth;
        renderChartsAndInspectors();
      }
    });
    resizeObserver.observe(root);
  }
}

setupDownloadButton();
renderDashboard();

window.addEventListener("lumice:langchange", renderDashboard);
window.addEventListener("lumice:themechange", renderDashboard);
