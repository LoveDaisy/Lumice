/* ==========================================================================
   Lumice Precision SVG Scientific Chart Kit
   Responsive, zero-dependency vector charts with mouse, touch, and keyboard
   point scrubbing, explicit gap breaking, and step-post stacked areas.
   ========================================================================== */

import { formatAxisTick } from "./i18n.js";

const SVG_NS = "http://www.w3.org/2000/svg";

function svgEl(tag, attrs = {}, text = null) {
  const el = document.createElementNS(SVG_NS, tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (v !== null && v !== undefined) {
      el.setAttribute(k, String(v));
    }
  }
  if (text !== null) {
    el.textContent = text;
  }
  return el;
}

export function readCssVar(name) {
  return getComputedStyle(document.documentElement).getPropertyValue(name).trim();
}

export function computeNiceTicks(minVal, maxVal, targetCount = 5) {
  if (!Number.isFinite(minVal) || !Number.isFinite(maxVal)) {
    return { min: 0, max: 1, ticks: [0, 1] };
  }
  if (minVal === maxVal) {
    const pad = minVal === 0 ? 1 : Math.abs(minVal) * 0.12;
    minVal = minVal === 0 ? 0 : Math.max(0, minVal - pad);
    maxVal = maxVal + pad;
  }
  const range = maxVal - minVal;
  const roughStep = range / Math.max(1, targetCount - 1);
  const mag = Math.pow(10, Math.floor(Math.log10(roughStep)));
  const norm = roughStep / mag;
  let niceNorm = 1;
  if (norm <= 1.2) niceNorm = 1;
  else if (norm <= 2.2) niceNorm = 2;
  else if (norm <= 5.2) niceNorm = 5;
  else niceNorm = 10;

  const step = niceNorm * mag;
  const niceMin = Math.floor(minVal / step) * step;
  const niceMax = Math.ceil(maxVal / step) * step;
  const ticks = [];
  for (let v = niceMin; v <= niceMax + step * 0.25; v += step) {
    // Eliminate float rounding artifacts
    ticks.push(Math.round(v * 1e9) / 1e9);
    if (ticks.length > 14) break;
  }
  return { min: ticks[0], max: ticks[ticks.length - 1], ticks };
}

function attachScrubInteraction(container, { xPositions, activeIndex, onSelect, count }) {
  if (!container || count <= 0) return;

  function findNearestIndex(clientX) {
    const svg = container.querySelector("svg");
    if (!svg) return activeIndex;
    const rect = svg.getBoundingClientRect();
    const vb = svg.viewBox.baseVal;
    if (!rect.width || !vb.width) return activeIndex;
    const xSvg = ((clientX - rect.left) / rect.width) * vb.width;
    let best = 0;
    let bestDist = Infinity;
    for (let i = 0; i < xPositions.length; i += 1) {
      const d = Math.abs(xPositions[i] - xSvg);
      if (d < bestDist) {
        bestDist = d;
        best = i;
      }
    }
    return best;
  }

  // Clean previous handlers by replacing the controller reference.
  if (container._lumiceAbort) {
    container._lumiceAbort.abort();
  }
  const ac = new AbortController();
  container._lumiceAbort = ac;
  const sig = { signal: ac.signal };

  container.addEventListener(
    "pointermove",
    (ev) => {
      if (ev.pointerType === "touch") return;
      const idx = findNearestIndex(ev.clientX);
      if (idx !== activeIndex) {
        onSelect(idx);
      }
    },
    sig
  );

  container.addEventListener(
    "pointerdown",
    (ev) => {
      if (ev.pointerType === "touch") return;
      const idx = findNearestIndex(ev.clientX);
      onSelect(idx);
    },
    sig
  );

  // Touch scrubbing: discriminate horizontal scrub vs vertical scroll. Selecting a point
  // redraws the chart synchronously and re-attaches these handlers, so the gesture state
  // lives on the (persistent) container, not in this call's closure. Chart descendants are
  // pointer-events:none (see dashboard.css), so touch events keep targeting the container
  // even though the SVG under the finger is replaced on every redraw.
  const gesture = container._lumiceGesture || (container._lumiceGesture = { x: 0, y: 0, scrubbing: false });

  container.addEventListener(
    "touchstart",
    (ev) => {
      if (ev.touches.length !== 1) return;
      gesture.x = ev.touches[0].clientX;
      gesture.y = ev.touches[0].clientY;
      gesture.scrubbing = false;
      onSelect(findNearestIndex(gesture.x));
    },
    { passive: true, signal: ac.signal }
  );

  container.addEventListener(
    "touchmove",
    (ev) => {
      if (ev.touches.length !== 1) return;
      const dx = Math.abs(ev.touches[0].clientX - gesture.x);
      const dy = Math.abs(ev.touches[0].clientY - gesture.y);
      if (!gesture.scrubbing && dx > 8 && dx > dy * 1.2) {
        gesture.scrubbing = true;
      }
      if (gesture.scrubbing) {
        if (ev.cancelable) ev.preventDefault();
        const idx = findNearestIndex(ev.touches[0].clientX);
        if (idx !== activeIndex) onSelect(idx);
      }
    },
    { passive: false, signal: ac.signal }
  );

  const endGesture = () => {
    gesture.scrubbing = false;
  };
  container.addEventListener("touchend", endGesture, { passive: true, signal: ac.signal });
  container.addEventListener("touchcancel", endGesture, { passive: true, signal: ac.signal });

  container.addEventListener(
    "keydown",
    (ev) => {
      const step = ev.shiftKey ? 5 : 1;
      if (ev.key === "ArrowLeft") {
        ev.preventDefault();
        onSelect(Math.max(0, activeIndex - step));
      } else if (ev.key === "ArrowRight") {
        ev.preventDefault();
        onSelect(Math.min(count - 1, activeIndex + step));
      } else if (ev.key === "Home") {
        ev.preventDefault();
        onSelect(0);
      } else if (ev.key === "End") {
        ev.preventDefault();
        onSelect(count - 1);
      }
    },
    sig
  );
}

function identSelector(el) {
  if (el.id) return `#${CSS.escape(el.id)}`;
  for (const attr of el.attributes) {
    if (attr.name.startsWith("data-")) return `[${attr.name}="${CSS.escape(attr.value)}"]`;
  }
  return null;
}

/**
 * Remember which control inside `root` has keyboard focus, identified by id or its first
 * data-* attribute (plus the enclosing inspector wrapper, if any), so it can be refocused
 * after the dashboard replaces that markup.
 */
export function captureFocus(root) {
  const el = document.activeElement;
  if (!root || !el || el === document.body || !root.contains(el)) return null;
  const sel = identSelector(el);
  if (!sel) return null;
  const scopeEl = el.parentElement ? el.parentElement.closest("[data-insp-wrap]") : null;
  return { sel, scope: scopeEl ? identSelector(scopeEl) : null };
}

export function restoreFocus(root, token) {
  if (!root || !token) return;
  const base = token.scope ? root.querySelector(token.scope) : root;
  const el = base ? base.querySelector(token.sel) : null;
  if (el && !el.disabled && typeof el.focus === "function") {
    el.focus({ preventScroll: true });
  }
}

/**
 * Render a gap-aware multi-series line chart (used by /bench/).
 */
export function renderLineChart(container, config) {
  const {
    points, // [{ xValue, xLabel, shortLabel }]
    series, // [{ key, label, color, values: (number|null)[], dashed?: bool }]
    unit = "",
    yMode = "auto", // "auto" | "zero"
    xMode = "sequence", // "sequence" | "time"
    activeIndex = 0,
    referenceLine = null, // { value: number, label: string }
    height = 290,
    ariaLabel = "Chart",
    onSelect = () => {},
  } = config;

  const width = Math.max(300, Math.round(container.clientWidth || 720));
  const compact = width < 480;
  const pad = {
    top: 16,
    right: compact ? 14 : 20,
    bottom: 34,
    left: compact ? 48 : 60,
  };
  const plotW = Math.max(80, width - pad.left - pad.right);
  const plotH = Math.max(120, height - pad.top - pad.bottom);

  // Collect finite Y values across visible series.
  let minY = Infinity;
  let maxY = -Infinity;
  for (const s of series) {
    for (const v of s.values) {
      if (v !== null && v !== undefined && Number.isFinite(v)) {
        if (v < minY) minY = v;
        if (v > maxY) maxY = v;
      }
    }
  }
  if (!Number.isFinite(minY)) {
    minY = 0;
    maxY = 1;
  }
  if (referenceLine && Number.isFinite(referenceLine.value)) {
    if (yMode === "zero") {
      maxY = Math.max(maxY, referenceLine.value);
    }
  }
  if (yMode === "zero") {
    minY = Math.min(0, minY);
  } else {
    const span = maxY - minY || Math.max(1, Math.abs(maxY) * 0.1);
    minY = Math.max(0, minY - span * 0.08);
    maxY = maxY + span * 0.08;
  }
  const yScale = computeNiceTicks(minY, maxY, compact ? 4 : 5);
  const yToPx = (v) =>
    pad.top + plotH - ((v - yScale.min) / (yScale.max - yScale.min || 1)) * plotH;

  // Compute X coordinates
  const n = points.length;
  let xPositions = [];
  if (n === 1) {
    xPositions = [pad.left + plotW / 2];
  } else if (xMode === "time") {
    const tMin = points[0].xValue;
    const tMax = points[n - 1].xValue;
    const tSpan = tMax - tMin || 1;
    xPositions = points.map((p) => pad.left + ((p.xValue - tMin) / tSpan) * plotW);
  } else {
    xPositions = points.map((_, i) => pad.left + (i / (n - 1)) * plotW);
  }

  const svg = svgEl("svg", {
    class: "chart-svg",
    viewBox: `0 0 ${width} ${height}`,
    role: "img",
    "aria-label": ariaLabel,
  });

  // Grid & Y ticks
  for (const tick of yScale.ticks) {
    const y = yToPx(tick);
    svg.appendChild(
      svgEl("line", {
        class: "chart-grid-line",
        x1: pad.left,
        x2: pad.left + plotW,
        y1: y,
        y2: y,
      })
    );
    svg.appendChild(
      svgEl(
        "text",
        {
          class: "chart-tick-label",
          x: pad.left - 8,
          y: y + 4,
          "text-anchor": "end",
        },
        formatAxisTick(tick, unit)
      )
    );
  }

  // Baseline axis
  svg.appendChild(
    svgEl("line", {
      class: "chart-axis-line",
      x1: pad.left,
      x2: pad.left + plotW,
      y1: pad.top + plotH,
      y2: pad.top + plotH,
    })
  );

  // Reference line (e.g., 100% ideal scaling)
  if (
    referenceLine &&
    Number.isFinite(referenceLine.value) &&
    referenceLine.value >= yScale.min &&
    referenceLine.value <= yScale.max
  ) {
    const ry = yToPx(referenceLine.value);
    svg.appendChild(
      svgEl("line", {
        class: "chart-era-line",
        x1: pad.left,
        x2: pad.left + plotW,
        y1: ry,
        y2: ry,
      })
    );
    if (referenceLine.label) {
      svg.appendChild(
        svgEl(
          "text",
          {
            class: "chart-era-label",
            x: pad.left + plotW - 4,
            y: Math.max(pad.top + 10, ry - 4),
            "text-anchor": "end",
          },
          referenceLine.label
        )
      );
    }
  }

  // X ticks (even spacing without collision)
  const maxXTicks = compact ? 3 : Math.min(6, Math.max(2, Math.floor(plotW / 110)));
  const xTickIndices = [];
  if (n <= maxXTicks) {
    for (let i = 0; i < n; i += 1) xTickIndices.push(i);
  } else {
    for (let k = 0; k < maxXTicks; k += 1) {
      const idx = Math.round((k * (n - 1)) / (maxXTicks - 1));
      if (!xTickIndices.includes(idx)) xTickIndices.push(idx);
    }
  }
  let lastLabelRight = -Infinity;
  for (const idx of xTickIndices) {
    const x = xPositions[idx];
    const label = points[idx].shortLabel || points[idx].xLabel;
    const anchor = idx === 0 ? "start" : idx === n - 1 ? "end" : "middle";
    const approxHalf = (label.length * 6.5) / 2;
    const leftEdge = anchor === "start" ? x : anchor === "end" ? x - approxHalf * 2 : x - approxHalf;
    if (leftEdge < lastLabelRight + 8 && idx !== n - 1) continue;
    svg.appendChild(
      svgEl("line", {
        class: "chart-axis-line",
        x1: x,
        x2: x,
        y1: pad.top + plotH,
        y2: pad.top + plotH + 4,
      })
    );
    svg.appendChild(
      svgEl(
        "text",
        {
          class: "chart-tick-label",
          x,
          y: pad.top + plotH + 18,
          "text-anchor": anchor,
        },
        label
      )
    );
    lastLabelRight = anchor === "start" ? x + approxHalf * 2 : anchor === "end" ? x : x + approxHalf;
  }

  // Series paths (explicitly breaking on null/missing values!)
  for (const s of series) {
    let seg = [];
    const segments = [];
    for (let i = 0; i < n; i += 1) {
      const v = s.values[i];
      if (v !== null && v !== undefined && Number.isFinite(v)) {
        seg.push([xPositions[i], yToPx(v), i]);
      } else if (seg.length > 0) {
        segments.push(seg);
        seg = [];
      }
    }
    if (seg.length > 0) segments.push(seg);

    for (const part of segments) {
      if (part.length >= 2) {
        const d = part
          .map(([px, py], idx) => `${idx === 0 ? "M" : "L"}${px.toFixed(1)},${py.toFixed(1)}`)
          .join(" ");
        svg.appendChild(
          svgEl("path", {
            d,
            fill: "none",
            stroke: s.color,
            "stroke-width": 2,
            "stroke-linejoin": "round",
            "stroke-linecap": "round",
            "stroke-dasharray": s.dashed ? "5 4" : null,
          })
        );
      }
      // Show explicit dot for isolated points or when dataset is very sparse (<= 16 runs)
      if (part.length === 1 || n <= 16) {
        for (const [px, py] of part) {
          svg.appendChild(
            svgEl("circle", {
              cx: px.toFixed(1),
              cy: py.toFixed(1),
              r: part.length === 1 ? 4 : 2.8,
              fill: s.color,
            })
          );
        }
      }
    }
  }

  // Active crosshair & point markers
  const safeIdx = Math.max(0, Math.min(n - 1, activeIndex));
  if (n > 0) {
    const cx = xPositions[safeIdx];
    svg.appendChild(
      svgEl("line", {
        class: "chart-crosshair",
        x1: cx,
        x2: cx,
        y1: pad.top,
        y2: pad.top + plotH,
      })
    );
    const surfaceBg = readCssVar("--surface") || "#ffffff";
    for (const s of series) {
      const v = s.values[safeIdx];
      if (v !== null && v !== undefined && Number.isFinite(v)) {
        svg.appendChild(
          svgEl("circle", {
            cx: cx.toFixed(1),
            cy: yToPx(v).toFixed(1),
            r: 4.8,
            fill: s.color,
            stroke: surfaceBg,
            "stroke-width": 2,
          })
        );
      }
    }
  }

  container.innerHTML = "";
  container.appendChild(svg);
  attachScrubInteraction(container, {
    xPositions,
    activeIndex: safeIdx,
    onSelect,
    count: n,
  });
}

/**
 * Render a step-post stacked area or step-post comparison line chart (used by /loc/).
 */
export function renderStepChart(container, config) {
  const {
    points, // [{ xMs, label, shortLabel }]
    anchor = null, // optional { xMs, valuesByKey: { [key]: number } }
    series, // [{ key, label, color, values: number[], dashed?: bool, role?: string }]
    mode = "stacked", // "stacked" | "lines"
    eraMarker = null, // optional { xMs, label }
    activeIndex = 0,
    height = 330,
    ariaLabel = "LOC history chart",
    onSelect = () => {},
  } = config;

  const width = Math.max(300, Math.round(container.clientWidth || 760));
  const compact = width < 480;
  const pad = {
    top: 22,
    right: compact ? 14 : 22,
    bottom: 34,
    left: compact ? 48 : 62,
  };
  const plotW = Math.max(80, width - pad.left - pad.right);
  const plotH = Math.max(140, height - pad.top - pad.bottom);

  const n = points.length;
  if (n === 0) {
    container.innerHTML = "";
    return;
  }

  // Time domain
  const startMs = anchor && Number.isFinite(anchor.xMs) ? Math.min(anchor.xMs, points[0].xMs) : points[0].xMs;
  const endMs = points[n - 1].xMs;
  const spanMs = Math.max(1, endMs - startMs);
  const xToPx = (ms) => {
    if (n === 1 && !anchor) return pad.left + plotW / 2;
    return pad.left + ((ms - startMs) / spanMs) * plotW;
  };
  const xPositions = points.map((p) => xToPx(p.xMs));

  // Build stacked or unstacked geometry
  let maxY = 0;
  const stackedTops = [];
  const stackedBots = [];

  if (mode === "stacked") {
    const running = new Array(n).fill(0);
    let anchorRunning = 0;
    for (const s of series) {
      const bots = [];
      const tops = [];
      const aBot = anchorRunning;
      const aVal = anchor ? Number(anchor.valuesByKey[s.key] || 0) : 0;
      const aTop = aBot + aVal;
      anchorRunning = aTop;

      for (let i = 0; i < n; i += 1) {
        const v = Math.max(0, Number(s.values[i] || 0));
        bots.push(running[i]);
        running[i] += v;
        tops.push(running[i]);
        if (running[i] > maxY) maxY = running[i];
      }
      if (anchor && aTop > maxY) maxY = aTop;
      stackedBots.push({ anchorVal: aBot, vals: bots });
      stackedTops.push({ anchorVal: aTop, vals: tops });
    }
  } else {
    for (const s of series) {
      if (anchor) {
        const av = Number(anchor.valuesByKey[s.key] || 0);
        if (av > maxY) maxY = av;
      }
      for (let i = 0; i < n; i += 1) {
        const v = Number(s.values[i] || 0);
        if (v > maxY) maxY = v;
      }
    }
  }

  const yScale = computeNiceTicks(0, maxY || 10, compact ? 4 : 5);
  const yToPx = (v) =>
    pad.top + plotH - ((v - yScale.min) / (yScale.max - yScale.min || 1)) * plotH;

  const svg = svgEl("svg", {
    class: "chart-svg",
    viewBox: `0 0 ${width} ${height}`,
    role: "img",
    "aria-label": ariaLabel,
  });

  // Grid & Y ticks
  for (const tick of yScale.ticks) {
    const y = yToPx(tick);
    svg.appendChild(
      svgEl("line", {
        class: "chart-grid-line",
        x1: pad.left,
        x2: pad.left + plotW,
        y1: y,
        y2: y,
      })
    );
    svg.appendChild(
      svgEl(
        "text",
        {
          class: "chart-tick-label",
          x: pad.left - 8,
          y: y + 4,
          "text-anchor": "end",
        },
        formatAxisTick(tick)
      )
    );
  }

  // Baseline axis
  svg.appendChild(
    svgEl("line", {
      class: "chart-axis-line",
      x1: pad.left,
      x2: pad.left + plotW,
      y1: pad.top + plotH,
      y2: pad.top + plotH,
    })
  );

  // Build step-post path helper (values hold horizontally until next active period)
  function buildStepPoints(vals, anchorVal) {
    const coords = [];
    if (anchor) {
      coords.push([xToPx(anchor.xMs), yToPx(anchorVal)]);
    }
    for (let i = 0; i < n; i += 1) {
      const px = xPositions[i];
      const py = yToPx(vals[i]);
      if (coords.length > 0) {
        // Horizontal hold from previous Y to current X, then vertical step to current Y
        coords.push([px, coords[coords.length - 1][1]]);
      }
      coords.push([px, py]);
    }
    return coords;
  }

  if (mode === "stacked") {
    for (let si = 0; si < series.length; si += 1) {
      const s = series[si];
      const topCoords = buildStepPoints(stackedTops[si].vals, stackedTops[si].anchorVal);
      const botCoords = buildStepPoints(stackedBots[si].vals, stackedBots[si].anchorVal);
      if (topCoords.length >= 2) {
        const poly = [
          ...topCoords,
          ...botCoords.slice().reverse(),
        ]
          .map(([px, py], idx) => `${idx === 0 ? "M" : "L"}${px.toFixed(1)},${py.toFixed(1)}`)
          .join(" ") + " Z";
        svg.appendChild(
          svgEl("path", {
            d: poly,
            fill: s.color,
            "fill-opacity": s.role === "vendored" ? 0.25 : 0.78,
            stroke: s.color,
            "stroke-width": s.role === "vendored" ? 1.4 : 0.8,
            "stroke-dasharray": s.dashed ? "5 4" : null,
          })
        );
      } else if (topCoords.length === 1) {
        // Single point fallback bar
        const [px, pyTop] = topCoords[0];
        const [, pyBot] = botCoords[0];
        svg.appendChild(
          svgEl("rect", {
            x: (px - 14).toFixed(1),
            y: pyTop.toFixed(1),
            width: 28,
            height: Math.max(1, pyBot - pyTop).toFixed(1),
            fill: s.color,
            "fill-opacity": 0.82,
          })
        );
      }
    }
  } else {
    for (const s of series) {
      const aVal = anchor ? Number(anchor.valuesByKey[s.key] || 0) : 0;
      const coords = buildStepPoints(s.values, aVal);
      if (coords.length >= 2) {
        const d = coords
          .map(([px, py], idx) => `${idx === 0 ? "M" : "L"}${px.toFixed(1)},${py.toFixed(1)}`)
          .join(" ");
        svg.appendChild(
          svgEl("path", {
            d,
            fill: "none",
            stroke: s.color,
            "stroke-width": 2.1,
            "stroke-linejoin": "round",
            "stroke-dasharray": s.dashed ? "5 4" : null,
          })
        );
      } else if (coords.length === 1) {
        svg.appendChild(
          svgEl("circle", {
            cx: coords[0][0].toFixed(1),
            cy: coords[0][1].toFixed(1),
            r: 4.5,
            fill: s.color,
          })
        );
      }
    }
  }

  // Optional Era Split vertical reference line
  if (eraMarker && eraMarker.xMs >= startMs && eraMarker.xMs <= endMs) {
    const ex = xToPx(eraMarker.xMs);
    svg.appendChild(
      svgEl("line", {
        class: "chart-era-line",
        x1: ex,
        x2: ex,
        y1: pad.top,
        y2: pad.top + plotH,
      })
    );
    const alignEnd = ex > pad.left + plotW * 0.62;
    svg.appendChild(
      svgEl(
        "text",
        {
          class: "chart-era-label",
          x: alignEnd ? ex - 6 : ex + 6,
          y: pad.top + 11,
          "text-anchor": alignEnd ? "end" : "start",
        },
        eraMarker.label
      )
    );
  }

  // X-axis ticks (time-proportional without overlapping labels)
  const tickCount = compact ? 3 : Math.min(6, Math.max(2, Math.floor(plotW / 120)));
  let lastRight = -Infinity;
  for (let k = 0; k < tickCount; k += 1) {
    const frac = tickCount === 1 ? 0.5 : k / (tickCount - 1);
    const targetMs = startMs + frac * spanMs;
    const x = pad.left + frac * plotW;
    const d = new Date(targetMs);
    const label =
      spanMs > 400 * 86400_000
        ? d.toISOString().slice(0, 7)
        : d.toISOString().slice(0, 10);
    const anchorAlign = k === 0 ? "start" : k === tickCount - 1 ? "end" : "middle";
    const approxW = label.length * 6.5;
    const leftEdge =
      anchorAlign === "start" ? x : anchorAlign === "end" ? x - approxW : x - approxW / 2;
    if (leftEdge < lastRight + 8 && k !== tickCount - 1) continue;

    svg.appendChild(
      svgEl("line", {
        class: "chart-axis-line",
        x1: x,
        x2: x,
        y1: pad.top + plotH,
        y2: pad.top + plotH + 4,
      })
    );
    svg.appendChild(
      svgEl(
        "text",
        {
          class: "chart-tick-label",
          x,
          y: pad.top + plotH + 18,
          "text-anchor": anchorAlign,
        },
        label
      )
    );
    lastRight =
      anchorAlign === "start" ? x + approxW : anchorAlign === "end" ? x : x + approxW / 2;
  }

  // Active crosshair & point markers
  const safeIdx = Math.max(0, Math.min(n - 1, activeIndex));
  const cx = xPositions[safeIdx];
  svg.appendChild(
    svgEl("line", {
      class: "chart-crosshair",
      x1: cx,
      x2: cx,
      y1: pad.top,
      y2: pad.top + plotH,
    })
  );

  const surfaceBg = readCssVar("--surface") || "#ffffff";
  if (mode === "stacked") {
    if (stackedTops.length > 0) {
      const topTotal = stackedTops[stackedTops.length - 1].vals[safeIdx];
      svg.appendChild(
        svgEl("circle", {
          cx: cx.toFixed(1),
          cy: yToPx(topTotal).toFixed(1),
          r: 4.8,
          fill: readCssVar("--accent") || "#2563eb",
          stroke: surfaceBg,
          "stroke-width": 2,
        })
      );
    }
  } else {
    for (const s of series) {
      const v = Number(s.values[safeIdx] || 0);
      svg.appendChild(
        svgEl("circle", {
          cx: cx.toFixed(1),
          cy: yToPx(v).toFixed(1),
          r: 4.5,
          fill: s.color,
          stroke: surfaceBg,
          "stroke-width": 2,
        })
      );
    }
  }

  container.innerHTML = "";
  container.appendChild(svg);
  attachScrubInteraction(container, {
    xPositions,
    activeIndex: safeIdx,
    onSelect,
    count: n,
  });
}
