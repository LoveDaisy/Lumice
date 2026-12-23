/* ==========================================================================
   Lumice Codebase LOC History Dashboard (/loc/)
   Consumes generated loc/data/loc_history.json (schema_version == 1).
   ========================================================================== */

import { captureFocus, readCssVar, renderStepChart, restoreFocus } from "./chart_kit.js";
import {
  DOC_BLOB_BASE,
  REPO_URL,
  formatBytes,
  formatInt,
  formatSignedDelta,
  formatUtcDateTime,
  t,
} from "./i18n.js";
import { getLang, initShell } from "./shell.js";

initShell("loc");

const SERIES_COLORS = {
  area: {
    matlab: "--series-4",
    src: "--series-0",
    test: "--series-1",
    build: "--series-2",
    bench: "--series-3",
    other: "--series-muted",
    thirdparty: "--series-vendored",
  },
  lang: {
    matlab: "--series-4",
    cpp: "--series-0",
    python: "--series-1",
    shell: "--series-2",
    config: "--series-5",
    thirdparty: "--series-vendored",
  },
  srcdir: {
    core: "--series-0",
    gui: "--series-1",
    analytic: "--series-2",
    presenter: "--series-3",
    server: "--series-5",
    raypath: "--series-retired",
    other: "--series-muted",
  },
};

function escapeHtml(str) {
  return String(str ?? "")
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;");
}

function parseIsoMs(isoDate) {
  if (!isoDate) return NaN;
  const s = String(isoDate);
  return Date.parse(s.includes("T") ? s : `${s}T00:00:00Z`);
}

let locData = null;
let loadError = null;

const ui = {
  rangeMode: "week", // "month" | "week" | "era2026" | "recent_day" | "last30"
  view: "area", // "area" | "lang" | "srcdir"
  measure: "sloc", // "sloc" | "lines"
  chartMode: "stacked", // "stacked" | "lines"
  includeVendored: false,
  hiddenKeysByView: {
    area: new Set(),
    lang: new Set(),
    srcdir: new Set(),
  },
  activeOffsetFromEnd: 0,
};

function seriesColor(view, key, fallbackIdx = 0) {
  const map = SERIES_COLORS[view] || {};
  const cssVar = map[key] || `--series-${fallbackIdx % 7}`;
  return readCssVar(cssVar) || "#2563eb";
}

function seriesDisplayName(view, spec, lang) {
  const k = `loc.series.${view}.${spec.key}`;
  const translated = t(lang, k);
  return translated === k ? spec.label || spec.key : translated;
}

function buildActiveSlice() {
  if (!locData || !locData.timelines) return null;
  const tlMap = locData.timelines;
  const eraSplit =
    (locData.timeline_config && locData.timeline_config.era_split_date) || "2026-02-20";

  let baseKey = "week";
  let filterStartMs = null;
  if (ui.rangeMode === "month") baseKey = "month";
  else if (ui.rangeMode === "week") baseKey = "week";
  else if (ui.rangeMode === "era2026") {
    baseKey = "week";
    filterStartMs = parseIsoMs(eraSplit);
  } else if (ui.rangeMode === "recent_day") {
    baseKey = "recent_day";
  } else if (ui.rangeMode === "last30") {
    baseKey = "recent_day";
    const lastDate =
      (tlMap.recent_day && tlMap.recent_day.window_end) ||
      (locData.provenance && locData.provenance.last_date);
    if (lastDate) {
      filterStartMs = parseIsoMs(lastDate) - 30 * 86400_000;
    }
  }

  const tl = tlMap[baseKey];
  if (!tl || !Array.isArray(tl.bucket_start)) return null;
  const viewData = tl.views && tl.views[ui.view];
  if (!viewData) return null;

  const totalN = tl.bucket_start.length;
  const indices = [];
  let precedingIdx = -1;
  for (let i = 0; i < totalN; i += 1) {
    const ms = parseIsoMs(tl.bucket_start[i]);
    if (filterStartMs !== null && ms < filterStartMs) {
      precedingIdx = i;
      continue;
    }
    indices.push(i);
  }

  // Determine optional left-edge anchor
  let anchor = null;
  const measureBlock = viewData[ui.measure] || {};
  if (ui.rangeMode === "recent_day" && tl.anchor && tl.anchor.views && tl.anchor.views[ui.view]) {
    const aView = tl.anchor.views[ui.view];
    const aSeries = aView[ui.measure] || {};
    anchor = {
      xMs: parseIsoMs(tl.window_start || tl.anchor.date),
      date: tl.anchor.date,
      valuesByKey: aSeries,
      ownTotal: aView[ui.measure === "sloc" ? "own_sloc" : "own_lines"],
    };
  } else if (precedingIdx >= 0 && filterStartMs !== null) {
    const valuesByKey = {};
    for (const [k, arr] of Object.entries(measureBlock)) {
      valuesByKey[k] = arr[precedingIdx] || 0;
    }
    anchor = {
      xMs: filterStartMs,
      date: tl.bucket_start[precedingIdx],
      valuesByKey,
      ownTotal: (viewData[ui.measure === "sloc" ? "own_sloc" : "own_lines"] || [])[precedingIdx],
    };
  }

  const specs = (locData.series && locData.series[ui.view]) || [];
  const hasVendored = specs.some((s) => !s.own);
  const eligibleSpecs = specs.filter((s) => s.own || (ui.includeVendored && hasVendored));

  const points = indices.map((origIdx) => ({
    origIdx,
    bucketStart: tl.bucket_start[origIdx],
    xMs: parseIsoMs(tl.bucket_start[origIdx]),
    commit: tl.commit[origIdx],
    commitShort: tl.commit_short[origIdx],
    commitAt: tl.commit_at[origIdx],
    commitCount: tl.commit_count[origIdx],
    ownTotal: (viewData[ui.measure === "sloc" ? "own_sloc" : "own_lines"] || [])[origIdx] || 0,
    peakVal: (viewData[ui.measure === "sloc" ? "peak_own_sloc" : "peak_own_lines"] || [])[origIdx] || 0,
    peakAt: (viewData[ui.measure === "sloc" ? "peak_own_sloc_at" : "peak_own_lines_at"] || [])[origIdx] || "",
    peakCommit:
      (viewData[ui.measure === "sloc" ? "peak_own_sloc_commit" : "peak_own_lines_commit"] || [])[origIdx] || "",
  }));

  const hidden = ui.hiddenKeysByView[ui.view] || new Set();
  const seriesAll = eligibleSpecs.map((spec, sIdx) => {
    const arr = measureBlock[spec.key] || [];
    const values = indices.map((origIdx) => Number(arr[origIdx] || 0));
    return {
      spec,
      key: spec.key,
      own: Boolean(spec.own),
      role: spec.role || "primary",
      dashed: spec.role === "vendored" || spec.role === "retired",
      color: seriesColor(ui.view, spec.key, sIdx),
      visible: !hidden.has(spec.key),
      values,
    };
  });

  return {
    tl,
    eraSplit,
    hasVendored,
    anchor,
    points,
    seriesAll,
    visibleSeries: seriesAll.filter((s) => s.visible),
  };
}

function activeIndexFor(points) {
  if (!points.length) return 0;
  return Math.max(0, Math.min(points.length - 1, points.length - 1 - ui.activeOffsetFromEnd));
}

function setActiveIndex(idx, totalLen) {
  const clamped = Math.max(0, Math.min(totalLen - 1, idx));
  ui.activeOffsetFromEnd = Math.max(0, totalLen - 1 - clamped);
  renderChartAndInspector();
}

function renderProvenance() {
  const el = document.getElementById("loc-provenance");
  if (!el) return;
  const lang = getLang();
  if (!locData || !locData.provenance) {
    el.innerHTML = "";
    return;
  }
  const p = locData.provenance;
  const commitUrl = `${REPO_URL}/commit/${p.tip_commit}`;
  el.innerHTML = `
    <span><strong>${escapeHtml(t(lang, "loc.meta.branch"))}:</strong> <span class="mono">${escapeHtml(p.ref)}</span></span>
    <span><strong>${escapeHtml(t(lang, "loc.meta.tip"))}:</strong> <a class="mono" href="${escapeHtml(commitUrl)}" target="_blank" rel="noopener noreferrer">${escapeHtml(p.tip_short)}</a> (${escapeHtml(p.last_date)})</span>
    <span><strong>${escapeHtml(t(lang, "loc.meta.commits"))}:</strong> <span class="mono">${escapeHtml(formatInt(p.first_parent_commits, lang))}</span> (${escapeHtml(t(lang, "loc.meta.merges", { n: formatInt(p.merge_commits, lang) }))})</span>
    <span><strong>${escapeHtml(t(lang, "loc.meta.ruler"))}:</strong> <span class="mono">${escapeHtml(p.ruler_version)} · ${escapeHtml(p.timezone || "UTC")}</span></span>
  `;
}

function renderScopeSection() {
  const el = document.getElementById("loc-scope");
  if (!el) return;
  const lang = getLang();
  const c1Items = t(lang, "loc.scope.c1.items");
  const c2Items = t(lang, "loc.scope.c2.items");
  const listHtml = (items) =>
    Array.isArray(items)
      ? `<ul>${items.map((item) => `<li>${escapeHtml(item)}</li>`).join("")}</ul>`
      : "";

  el.innerHTML = `
    <div class="scope-card">
      <h3>${escapeHtml(t(lang, "loc.scope.c1.title"))}</h3>
      ${listHtml(c1Items)}
    </div>
    <div class="scope-card">
      <h3>${escapeHtml(t(lang, "loc.scope.c2.title"))}</h3>
      ${listHtml(c2Items)}
      <p style="margin-top:0.6rem"><a href="${DOC_BLOB_BASE}/doc/interfaces/loc-history-web-data.md" target="_blank" rel="noopener noreferrer">${escapeHtml(t(lang, "loc.scope.specLink"))}</a></p>
    </div>
  `;
}

function renderKpis(lang) {
  const latest = locData.latest || {};
  const own = latest.own || { files: 0, lines: 0, sloc: 0 };
  const srcArea = (latest.by_area && latest.by_area.src) || { files: 0, sloc: 0, lines: 0 };
  const srcShare = own.sloc > 0 ? ((srcArea.sloc / own.sloc) * 100).toFixed(1) : "0.0";

  // End-of-2025 baseline
  const base2025 = locData.baselines && locData.baselines.end_of_2025;
  let kpi2025Val = "—";
  let kpi2025Sub = escapeHtml(t(lang, "loc.kpi.since2025NA"));
  if (base2025 && base2025.views && base2025.views.area) {
    const bVal = base2025.views.area[ui.measure === "sloc" ? "own_sloc" : "own_lines"];
    const curVal = ui.measure === "sloc" ? own.sloc : own.lines;
    const d = formatSignedDelta(curVal - bVal, bVal, "", lang);
    kpi2025Val = `<span class="${d.cls}">${escapeHtml(d.text.split(" ")[0])}</span>`;
    const ratio = bVal > 0 ? ` (${(curVal / bVal).toFixed(1)}×)` : "";
    kpi2025Sub = `${escapeHtml(
      t(lang, "loc.kpi.since2025Sub", { val: formatInt(bVal, lang), date: base2025.date })
    )}${escapeHtml(ratio)}`;
  }

  // Recent 180-day delta
  const recent = locData.timelines && locData.timelines.recent_day;
  const winDays = (recent && recent.window_days) || 180;
  let recentVal = "—";
  let recentSub = escapeHtml(t(lang, "loc.kpi.recentDeltaNA"));
  if (recent && recent.anchor && recent.anchor.views && recent.anchor.views.area) {
    const aVal = recent.anchor.views.area[ui.measure === "sloc" ? "own_sloc" : "own_lines"];
    const curVal = ui.measure === "sloc" ? own.sloc : own.lines;
    const d = formatSignedDelta(curVal - aVal, aVal, "", lang);
    recentVal = `<span class="${d.cls}">${escapeHtml(d.text.split(" ")[0])}</span>`;
    recentSub = escapeHtml(
      t(lang, "loc.kpi.recentDeltaSub", {
        date: recent.anchor.date,
        val: formatInt(aVal, lang),
      })
    );
  }

  return `
    <section class="kpi-grid" aria-label="LOC summary metrics">
      <div class="kpi-card">
        <div class="kpi-label">${escapeHtml(t(lang, "loc.kpi.ownSloc"))}</div>
        <div class="kpi-value">${escapeHtml(formatInt(own.sloc, lang))}</div>
        <div class="kpi-sub">${escapeHtml(
          t(lang, "loc.kpi.ownSlocSub", {
            files: formatInt(own.files, lang),
            lines: formatInt(own.lines, lang),
          })
        )}</div>
      </div>

      <div class="kpi-card">
        <div class="kpi-label">${escapeHtml(t(lang, "loc.kpi.srcSloc"))}</div>
        <div class="kpi-value">${escapeHtml(formatInt(srcArea.sloc, lang))}</div>
        <div class="kpi-sub">${escapeHtml(
          t(lang, "loc.kpi.srcSlocSub", {
            files: formatInt(srcArea.files, lang),
            share: srcShare,
          })
        )}</div>
      </div>

      <div class="kpi-card">
        <div class="kpi-label">${escapeHtml(t(lang, "loc.kpi.since2025"))}</div>
        <div class="kpi-value">${kpi2025Val}</div>
        <div class="kpi-sub">${kpi2025Sub}</div>
      </div>

      <div class="kpi-card">
        <div class="kpi-label">${escapeHtml(t(lang, "loc.kpi.recentDelta", { days: winDays }))}</div>
        <div class="kpi-value">${recentVal}</div>
        <div class="kpi-sub">${recentSub}</div>
      </div>
    </section>
  `;
}

function renderInspectorHtml(slice, idx, lang) {
  const pt = slice.points[idx];
  const prevIdx = idx > 0 ? idx - 1 : -1;
  const commitUrl = `${REPO_URL}/commit/${pt.commit}`;

  let selectedSum = 0;
  for (const s of slice.visibleSeries) {
    selectedSum += s.values[idx] || 0;
  }

  let peakHtml = "";
  if (pt.peakVal > pt.ownTotal && pt.peakCommit) {
    const pUrl = `${REPO_URL}/commit/${pt.peakCommit}`;
    peakHtml = `
      <p class="inspector-subject" style="margin-top:0.2rem">
        ${escapeHtml(
          t(lang, "loc.inspector.peak", {
            val: formatInt(pt.peakVal, lang),
            date: pt.peakAt ? pt.peakAt.slice(0, 10) : "",
          })
        )}
        (<a class="mono" href="${escapeHtml(pUrl)}" target="_blank" rel="noopener noreferrer">${escapeHtml(String(pt.peakCommit).slice(0, 9))}</a>)
      </p>
    `;
  }

  const cards = slice.visibleSeries.map((s) => {
    const val = s.values[idx] || 0;
    const prevVal = prevIdx >= 0 ? s.values[prevIdx] || 0 : null;
    const label = seriesDisplayName(ui.view, s.spec, lang);
    let subParts = [];
    if (s.own && pt.ownTotal > 0) {
      subParts.push(t(lang, "loc.inspector.share", { pct: ((val / pt.ownTotal) * 100).toFixed(1) }));
    } else if (!s.own) {
      subParts.push(t(lang, "loc.inspector.vendoredTag"));
    }
    if (s.role === "retired") {
      subParts.push(t(lang, "loc.inspector.retiredTag"));
    }
    let deltaHtml = "";
    if (prevVal !== null) {
      const d = formatSignedDelta(val - prevVal, prevVal, "", lang);
      deltaHtml = ` · <span class="${d.cls}">${escapeHtml(d.text.split(" ")[0])}</span>`;
    }
    return `
      <div class="inspector-row">
        <div class="inspector-row-top">
          <span class="legend-swatch ${s.dashed ? "is-dashed" : ""}" style="${s.dashed ? `color:${s.color}` : `background:${s.color}`}"></span>
          <span>${escapeHtml(label)}</span>
        </div>
        <div class="inspector-row-val">${escapeHtml(formatInt(val, lang))}</div>
        <div class="inspector-row-sub">${escapeHtml(subParts.join(" · "))}${deltaHtml}</div>
      </div>
    `;
  });

  return `
    <div class="inspector-box">
      <div class="inspector-head">
        <div>
          <strong>${escapeHtml(t(lang, "loc.inspector.period", { date: pt.bucketStart }))}</strong>
          · <span class="mono">${escapeHtml(formatUtcDateTime(pt.commitAt))}</span>
          · <a class="inspector-commit" href="${escapeHtml(commitUrl)}" target="_blank" rel="noopener noreferrer">${escapeHtml(pt.commitShort)}</a>
          · <span>${escapeHtml(t(lang, "loc.inspector.commits", { n: pt.commitCount }))}</span>
        </div>
        <div class="inspector-nav">
          <button type="button" class="btn btn-sm" data-loc-step="-1" ${idx <= 0 ? "disabled" : ""}>${escapeHtml(t(lang, "bench.inspector.prev"))}</button>
          <button type="button" class="btn btn-sm" data-loc-step="1" ${idx >= slice.points.length - 1 ? "disabled" : ""}>${escapeHtml(t(lang, "bench.inspector.next"))}</button>
        </div>
      </div>
      <p class="inspector-subject">
        <strong>${escapeHtml(t(lang, "loc.inspector.totalOwn"))}:</strong>
        <span class="mono">${escapeHtml(formatInt(pt.ownTotal, lang))}</span>
        ${
          selectedSum !== pt.ownTotal
            ? ` · <strong>${escapeHtml(t(lang, "loc.inspector.selectedSum"))}:</strong> <span class="mono">${escapeHtml(formatInt(selectedSum, lang))}</span>`
            : ""
        }
      </p>
      ${peakHtml}
      <div class="inspector-grid">${cards.join("")}</div>
    </div>
  `;
}

function renderTipBreakdown(lang) {
  const latest = locData.latest || {};
  const srcBuckets = latest.by_src_bucket || {};
  const entries = Object.entries(srcBuckets)
    .map(([dir, stats]) => ({
      dir,
      files: stats.files || 0,
      sloc: stats.sloc || 0,
      lines: stats.lines || 0,
    }))
    .sort((a, b) => b[ui.measure] - a[ui.measure]);

  const totalMeasure = entries.reduce((acc, e) => acc + e[ui.measure], 0) || 1;
  const maxVal = entries.length ? entries[0][ui.measure] || 1 : 1;

  const subdirToColorKey = (dir) => {
    const tail = dir.startsWith("src/") ? dir.slice(4) : "other";
    return SERIES_COLORS.srcdir[tail] ? tail : "other";
  };

  const barsHtml = entries
    .map((e) => {
      const pct = ((e[ui.measure] / totalMeasure) * 100).toFixed(1);
      const widthPct = Math.max(1.5, (e[ui.measure] / maxVal) * 100).toFixed(1);
      const color = seriesColor("srcdir", subdirToColorKey(e.dir));
      return `
        <div class="bar-row">
          <span class="mono" style="font-weight:600">${escapeHtml(e.dir)}</span>
          <div class="bar-track"><div class="bar-fill" style="width:${widthPct}%;background:${color}"></div></div>
          <span class="bar-val">${escapeHtml(formatInt(e[ui.measure], lang))} (${pct}%)</span>
        </div>
      `;
    })
    .join("");

  const tableRows = entries
    .map((e) => {
      const pct = ((e[ui.measure] / totalMeasure) * 100).toFixed(1);
      return `
        <tr>
          <td class="mono">${escapeHtml(e.dir)}</td>
          <td class="num">${escapeHtml(formatInt(e.files, lang))}</td>
          <td class="num">${escapeHtml(formatInt(e.sloc, lang))}</td>
          <td class="num">${escapeHtml(formatInt(e.lines, lang))}</td>
          <td class="num">${pct}%</td>
        </tr>
      `;
    })
    .join("");

  const nc = latest.non_code || {};
  const own = latest.own || {};
  const vend = latest.vendored || {};
  const unclass = Array.isArray(latest.unclassified_files) ? latest.unclassified_files : [];

  const nonCodeRows = [
    {
      label: t(lang, "loc.nonCode.comments"),
      files: own.files || 0,
      lines: own.comment || 0,
      bytes: null,
    },
    {
      label: t(lang, "loc.nonCode.blank"),
      files: own.files || 0,
      lines: own.blank || 0,
      bytes: null,
    },
    {
      label: t(lang, "loc.nonCode.doc"),
      files: (nc.doc && nc.doc.files) || 0,
      lines: (nc.doc && nc.doc.lines) || 0,
      bytes: (nc.doc && nc.doc.bytes) || 0,
    },
    {
      label: t(lang, "loc.nonCode.data"),
      files: (nc.data && nc.data.files) || 0,
      lines: (nc.data && nc.data.lines) || 0,
      bytes: (nc.data && nc.data.bytes) || 0,
    },
    {
      label: t(lang, "loc.nonCode.text"),
      files: (nc.text && nc.text.files) || 0,
      lines: (nc.text && nc.text.lines) || 0,
      bytes: (nc.text && nc.text.bytes) || 0,
    },
    {
      label: t(lang, "loc.nonCode.binary"),
      files: (nc.binary && nc.binary.files) || 0,
      lines: null,
      bytes: (nc.binary && nc.binary.bytes) || 0,
    },
    {
      label: t(lang, "loc.nonCode.vendored"),
      files: vend.files || 0,
      lines: vend.lines || 0,
      bytes: vend.bytes || 0,
    },
  ]
    .map(
      (r) => `
      <tr>
        <td>${escapeHtml(r.label)}</td>
        <td class="num">${escapeHtml(formatInt(r.files, lang))}</td>
        <td class="num">${r.lines !== null ? escapeHtml(formatInt(r.lines, lang)) : "—"}</td>
        <td class="num">${r.bytes !== null ? escapeHtml(formatBytes(r.bytes)) : "—"}</td>
      </tr>
    `
    )
    .join("");

  const unclassHtml = unclass.length
    ? `<div class="note-box" style="margin-top:0.85rem"><strong>${escapeHtml(
        t(lang, "loc.nonCode.unclassifiedWarn", { n: unclass.length })
      )}</strong> <span class="mono">${escapeHtml(
        unclass
          .slice(0, 8)
          .map((u) => (typeof u === "string" ? u : u.path))
          .join(", ")
      )}${unclass.length > 8 ? " …" : ""}</span></div>`
    : "";

  return `
    <section class="breakdown-grid">
      <div class="panel-card">
        <h2>${escapeHtml(t(lang, "loc.breakdown.srcTitle"))}</h2>
        <p style="margin:-0.35rem 0 0.85rem;font-size:0.83rem;color:var(--ink-muted)">${escapeHtml(t(lang, "loc.breakdown.srcNote"))}</p>
        <div style="margin-bottom:1rem">${barsHtml}</div>
        <div class="table-wrap">
          <table class="data-table">
            <thead>
              <tr>
                <th>${escapeHtml(t(lang, "loc.breakdown.thDir"))}</th>
                <th class="num">${escapeHtml(t(lang, "loc.breakdown.thFiles"))}</th>
                <th class="num">${escapeHtml(t(lang, "loc.breakdown.thSloc"))}</th>
                <th class="num">${escapeHtml(t(lang, "loc.breakdown.thLines"))}</th>
                <th class="num">${escapeHtml(t(lang, "loc.breakdown.thShare"))}</th>
              </tr>
            </thead>
            <tbody>${tableRows}</tbody>
          </table>
        </div>
      </div>

      <div class="panel-card">
        <h2>${escapeHtml(t(lang, "loc.breakdown.nonCodeTitle"))}</h2>
        <p style="margin:-0.35rem 0 0.85rem;font-size:0.83rem;color:var(--ink-muted)">${escapeHtml(t(lang, "loc.breakdown.nonCodeNote"))}</p>
        <div class="table-wrap">
          <table class="data-table">
            <thead>
              <tr>
                <th>${escapeHtml(t(lang, "loc.breakdown.thDir"))}</th>
                <th class="num">${escapeHtml(t(lang, "loc.breakdown.thFiles"))}</th>
                <th class="num">${escapeHtml(t(lang, "loc.breakdown.thLines"))}</th>
                <th class="num">${escapeHtml(t(lang, "loc.breakdown.thSize"))}</th>
              </tr>
            </thead>
            <tbody>${nonCodeRows}</tbody>
          </table>
        </div>
        ${unclassHtml}
      </div>
    </section>
  `;
}

let resizeObserver = null;

function renderChartAndInspector() {
  const lang = getLang();
  const chartEl = document.getElementById("loc-chart-viewport");
  const inspEl = document.getElementById("loc-inspector-wrap");
  if (!chartEl || !inspEl) return;
  const focusRoot = document.getElementById("loc-root");
  const focusToken = captureFocus(focusRoot);

  const slice = buildActiveSlice();
  if (!slice || !slice.points.length) {
    chartEl.innerHTML = `<div class="state-panel is-warning"><p>${escapeHtml(t(lang, "loc.empty.noPoints"))}</p></div>`;
    inspEl.innerHTML = "";
    return;
  }
  if (!slice.visibleSeries.length) {
    chartEl.innerHTML = `<div class="state-panel is-warning"><p>${escapeHtml(t(lang, "loc.empty.noSeries"))}</p></div>`;
    inspEl.innerHTML = "";
    return;
  }

  const idx = activeIndexFor(slice.points);
  const eraMs = parseIsoMs(slice.eraSplit);

  renderStepChart(chartEl, {
    points: slice.points.map((p) => ({
      xMs: p.xMs,
      label: p.bucketStart,
      shortLabel: p.bucketStart,
    })),
    anchor: slice.anchor,
    series: slice.visibleSeries.map((s) => ({
      key: s.key,
      label: seriesDisplayName(ui.view, s.spec, lang),
      color: s.color,
      values: s.values,
      dashed: s.dashed,
      role: s.role,
    })),
    mode: ui.chartMode,
    eraMarker: Number.isFinite(eraMs)
      ? { xMs: eraMs, label: t(lang, "loc.chart.eraMarker", { date: slice.eraSplit }) }
      : null,
    activeIndex: idx,
    height: 340,
    ariaLabel: `${t(lang, "loc.title")} (${ui.view}, ${ui.measure})`,
    onSelect: (nextIdx) => setActiveIndex(nextIdx, slice.points.length),
  });

  inspEl.innerHTML = renderInspectorHtml(slice, idx, lang);
  inspEl.querySelectorAll("[data-loc-step]").forEach((btn) => {
    btn.addEventListener("click", () => {
      const delta = Number(btn.getAttribute("data-loc-step"));
      setActiveIndex(idx + delta, slice.points.length);
    });
  });
  restoreFocus(focusRoot, focusToken);
}

function renderDashboard() {
  const root = document.getElementById("loc-root");
  if (!root) return;
  const lang = getLang();
  const focusToken = captureFocus(root);
  renderProvenance();
  renderScopeSection();

  if (loadError) {
    const msg =
      loadError.type === "badSchema"
        ? t(lang, "loc.empty.badSchema", { found: String(loadError.found) })
        : t(lang, "loc.empty.missing", { reason: loadError.reason });
    root.innerHTML = `
      <div class="state-panel is-error" role="alert">
        <h2>${escapeHtml(t(lang, "loc.empty.title"))}</h2>
        <p>${escapeHtml(msg)}</p>
      </div>
    `;
    return;
  }

  if (!locData) {
    root.innerHTML = `<div class="state-panel"><p class="mono">${escapeHtml(t(lang, "loc.loading"))}</p></div>`;
    return;
  }

  const slice = buildActiveSlice();
  const hasVendored = slice ? slice.hasVendored : false;

  const legendChips = slice
    ? slice.seriesAll
        .map((s) => {
          const label = seriesDisplayName(ui.view, s.spec, lang);
          return `
            <button type="button" class="legend-chip" data-loc-series="${escapeHtml(s.key)}" aria-pressed="${s.visible}" title="${escapeHtml(t(lang, "bench.legend.soloTip"))}">
              <span class="legend-swatch ${s.dashed ? "is-dashed" : ""}" style="${s.dashed ? `color:${s.color}` : `background:${s.color}`}"></span>
              <span>${escapeHtml(label)}</span>
            </button>
          `;
        })
        .join("")
    : "";

  const viewTitle =
    ui.view === "area"
      ? t(lang, "loc.ctrl.viewArea")
      : ui.view === "lang"
      ? t(lang, "loc.ctrl.viewLang")
      : t(lang, "loc.ctrl.viewSrcdir");
  const measureTitle =
    ui.measure === "sloc" ? t(lang, "loc.ctrl.sloc") : t(lang, "loc.ctrl.lines");

  root.innerHTML = `
    ${renderKpis(lang)}

    <section class="controls-panel" aria-label="LOC chart controls">
      <div class="control-group">
        <span class="control-label">${escapeHtml(t(lang, "loc.ctrl.timeline"))}</span>
        <div class="btn-group">
          <button type="button" class="ctrl-btn" data-loc-range="month" aria-pressed="${ui.rangeMode === "month"}">${escapeHtml(t(lang, "loc.ctrl.month"))}</button>
          <button type="button" class="ctrl-btn" data-loc-range="week" aria-pressed="${ui.rangeMode === "week"}">${escapeHtml(t(lang, "loc.ctrl.week"))}</button>
          <button type="button" class="ctrl-btn" data-loc-range="era2026" aria-pressed="${ui.rangeMode === "era2026"}">${escapeHtml(t(lang, "loc.ctrl.era2026"))}</button>
          <button type="button" class="ctrl-btn" data-loc-range="recent_day" aria-pressed="${ui.rangeMode === "recent_day"}">${escapeHtml(t(lang, "loc.ctrl.recentDay"))}</button>
          <button type="button" class="ctrl-btn" data-loc-range="last30" aria-pressed="${ui.rangeMode === "last30"}">${escapeHtml(t(lang, "loc.ctrl.last30"))}</button>
        </div>
      </div>

      <div class="control-group">
        <span class="control-label">${escapeHtml(t(lang, "loc.ctrl.breakdown"))}</span>
        <div class="btn-group">
          <button type="button" class="ctrl-btn" data-loc-view="area" aria-pressed="${ui.view === "area"}">${escapeHtml(t(lang, "loc.ctrl.viewArea"))}</button>
          <button type="button" class="ctrl-btn" data-loc-view="lang" aria-pressed="${ui.view === "lang"}">${escapeHtml(t(lang, "loc.ctrl.viewLang"))}</button>
          <button type="button" class="ctrl-btn" data-loc-view="srcdir" aria-pressed="${ui.view === "srcdir"}">${escapeHtml(t(lang, "loc.ctrl.viewSrcdir"))}</button>
        </div>
      </div>

      <div class="control-group">
        <span class="control-label">${escapeHtml(t(lang, "loc.ctrl.measure"))}</span>
        <div class="btn-group">
          <button type="button" class="ctrl-btn" data-loc-measure="sloc" aria-pressed="${ui.measure === "sloc"}">${escapeHtml(t(lang, "loc.ctrl.sloc"))}</button>
          <button type="button" class="ctrl-btn" data-loc-measure="lines" aria-pressed="${ui.measure === "lines"}">${escapeHtml(t(lang, "loc.ctrl.lines"))}</button>
        </div>
      </div>

      <div class="control-group">
        <span class="control-label">${escapeHtml(t(lang, "loc.ctrl.mode"))}</span>
        <div class="btn-group">
          <button type="button" class="ctrl-btn" data-loc-mode="stacked" aria-pressed="${ui.chartMode === "stacked"}">${escapeHtml(t(lang, "loc.ctrl.stacked"))}</button>
          <button type="button" class="ctrl-btn" data-loc-mode="lines" aria-pressed="${ui.chartMode === "lines"}">${escapeHtml(t(lang, "loc.ctrl.compare"))}</button>
        </div>
      </div>

      ${
        hasVendored
          ? `
        <div class="control-group">
          <span class="control-label">&nbsp;</span>
          <label class="ctrl-toggle">
            <input type="checkbox" id="loc-vendored-toggle" ${ui.includeVendored ? "checked" : ""}>
            <span>${escapeHtml(t(lang, "loc.ctrl.vendored"))}</span>
          </label>
        </div>
      `
          : ""
      }
    </section>

    <div class="legend-bar" role="group" aria-label="Series filter">
      ${legendChips}
      <div class="legend-util">
        <button type="button" class="btn btn-sm" id="loc-series-all">${escapeHtml(t(lang, "bench.legend.showAll"))}</button>
      </div>
    </div>

    <section class="chart-card">
      <div class="chart-card-head">
        <h2 class="chart-card-title">${escapeHtml(viewTitle)} · ${escapeHtml(measureTitle)}</h2>
        <span class="chart-card-meta">${slice ? t(lang, `loc.period.${slice.tl.granularity}${slice.points.length === 1 ? ".one" : ""}`, { n: slice.points.length }) : ""}</span>
      </div>
      <div class="chart-viewport" id="loc-chart-viewport" tabindex="0"></div>
      <div class="chart-hint">
        <span>${escapeHtml(t(lang, "loc.chart.hint"))}</span>
      </div>
      <div id="loc-inspector-wrap"></div>
    </section>

    ${renderTipBreakdown(lang)}
  `;

  root.querySelectorAll("[data-loc-range]").forEach((btn) => {
    btn.addEventListener("click", () => {
      ui.rangeMode = btn.getAttribute("data-loc-range");
      ui.activeOffsetFromEnd = 0;
      renderDashboard();
    });
  });

  root.querySelectorAll("[data-loc-view]").forEach((btn) => {
    btn.addEventListener("click", () => {
      ui.view = btn.getAttribute("data-loc-view");
      renderDashboard();
    });
  });

  root.querySelectorAll("[data-loc-measure]").forEach((btn) => {
    btn.addEventListener("click", () => {
      ui.measure = btn.getAttribute("data-loc-measure");
      renderDashboard();
    });
  });

  root.querySelectorAll("[data-loc-mode]").forEach((btn) => {
    btn.addEventListener("click", () => {
      ui.chartMode = btn.getAttribute("data-loc-mode");
      renderDashboard();
    });
  });

  const vendToggle = document.getElementById("loc-vendored-toggle");
  if (vendToggle) {
    vendToggle.addEventListener("change", () => {
      ui.includeVendored = vendToggle.checked;
      renderDashboard();
    });
  }

  root.querySelectorAll("[data-loc-series]").forEach((btn) => {
    const key = btn.getAttribute("data-loc-series");
    btn.addEventListener("click", () => {
      const hidden = ui.hiddenKeysByView[ui.view];
      if (hidden.has(key)) hidden.delete(key);
      else hidden.add(key);
      renderDashboard();
    });
    btn.addEventListener("dblclick", () => {
      const hidden = ui.hiddenKeysByView[ui.view];
      hidden.clear();
      if (slice) {
        for (const s of slice.seriesAll) {
          if (s.key !== key) hidden.add(s.key);
        }
      }
      renderDashboard();
    });
  });

  const allBtn = document.getElementById("loc-series-all");
  if (allBtn) {
    allBtn.addEventListener("click", () => {
      ui.hiddenKeysByView[ui.view].clear();
      renderDashboard();
    });
  }

  renderChartAndInspector();
  restoreFocus(root, focusToken);

  if (resizeObserver) resizeObserver.disconnect();
  if (typeof ResizeObserver === "function") {
    let lastW = root.clientWidth;
    resizeObserver = new ResizeObserver(() => {
      if (Math.abs(root.clientWidth - lastW) > 6) {
        lastW = root.clientWidth;
        renderChartAndInspector();
      }
    });
    resizeObserver.observe(root);
  }
}

async function bootstrap() {
  renderDashboard();
  try {
    const res = await fetch("./data/loc_history.json", { cache: "no-store" });
    if (!res.ok) {
      loadError = { type: "missing", reason: `HTTP ${res.status}` };
      renderDashboard();
      return;
    }
    const payload = await res.json();
    if (!payload || typeof payload !== "object" || payload.schema_version !== 1) {
      loadError = {
        type: "badSchema",
        found: payload && typeof payload === "object" ? payload.schema_version : "invalid",
      };
      renderDashboard();
      return;
    }
    if (!payload.provenance || !payload.timelines || !payload.series || !payload.latest) {
      loadError = { type: "missing", reason: "incomplete payload" };
      renderDashboard();
      return;
    }
    locData = payload;
    loadError = null;
    renderDashboard();
  } catch (err) {
    loadError = {
      type: "missing",
      reason: err && err.message ? err.message : "network error",
    };
    renderDashboard();
  }
}

window.addEventListener("lumice:langchange", renderDashboard);
window.addEventListener("lumice:themechange", renderDashboard);

bootstrap();
