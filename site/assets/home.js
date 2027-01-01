/* ==========================================================================
   Lumice Homepage Interactive Module
   - Bilingual GUI screenshot switcher (current application captures)
   - Keyboard-accessible tablists (GUI detail & First Run)
   - Full-scale scientific plate lightbox
   ========================================================================== */

import { t } from "./i18n.js";
import { getLang, initShell } from "./shell.js";

initShell("home");

const GUI_VIEWS = {
  annotated: {
    srcEn: "figs/gui_screenshot_example_06.jpg",
    srcZh: "figs/gui_screenshot_example_07.jpg",
    w: 3200,
    h: 1960,
    capKey: "home.gui.cap.annotated",
    tabKey: "home.gui.tab.annotated",
  },
  live: {
    srcEn: "figs/gui_screenshot_example_01.jpg",
    srcZh: "figs/gui_screenshot_example_01.jpg",
    w: 3200,
    h: 1960,
    capKey: "home.gui.cap.live",
    tabKey: "home.gui.tab.live",
  },
  editor: {
    srcEn: "figs/gui_edit_modal_combined.jpg",
    srcZh: "figs/gui_edit_modal_combined.jpg",
    w: 1644,
    h: 1420,
    capKey: "home.gui.cap.editor",
    tabKey: "home.gui.tab.editor",
  },
  styles: {
    srcEn: "figs/gui_crystal_styles_combined.jpg",
    srcZh: "figs/gui_crystal_styles_combined.jpg",
    w: 1644,
    h: 1420,
    capKey: "home.gui.cap.styles",
    tabKey: "home.gui.tab.styles",
  },
};

let activeGuiTab = "annotated";
let activeStartTab = "release";

function renderGuiStage() {
  const stage = document.querySelector(".gui-stage");
  const img = document.getElementById("gui-stage-img");
  const cap = document.getElementById("gui-stage-caption");
  const trigger = document.getElementById("gui-stage-trigger");
  if (!stage || !img || !cap || !trigger) return;

  const prefix = stage.getAttribute("data-asset-prefix") || "./assets";
  const view = GUI_VIEWS[activeGuiTab] || GUI_VIEWS.annotated;
  const lang = getLang();
  const rel = lang === "zh" ? view.srcZh : view.srcEn;
  const fullSrc = `${prefix}/${rel}`;

  img.src = fullSrc;
  img.width = view.w;
  img.height = view.h;
  const captionText = t(lang, view.capKey);
  img.alt = captionText;
  cap.textContent = captionText;

  trigger.dataset.lightboxSrc = fullSrc;
  trigger.dataset.lightboxId = view.tabKey;
  trigger.dataset.lightboxCap = view.capKey;

  document.querySelectorAll("[data-gui-tab]").forEach((btn) => {
    const selected = btn.getAttribute("data-gui-tab") === activeGuiTab;
    btn.setAttribute("aria-selected", String(selected));
    btn.tabIndex = selected ? 0 : -1;
  });
}

function renderStartTabs() {
  document.querySelectorAll("[data-start-tab]").forEach((btn) => {
    const selected = btn.getAttribute("data-start-tab") === activeStartTab;
    btn.setAttribute("aria-selected", String(selected));
    btn.tabIndex = selected ? 0 : -1;
  });
  document.querySelectorAll("[data-start-panel]").forEach((panel) => {
    const match = panel.getAttribute("data-start-panel") === activeStartTab;
    panel.hidden = !match;
  });
}

function wireTablist(selector, attrName, onChange) {
  const buttons = Array.from(document.querySelectorAll(selector));
  buttons.forEach((btn, idx) => {
    btn.addEventListener("click", () => {
      onChange(btn.getAttribute(attrName));
    });
    btn.addEventListener("keydown", (ev) => {
      let nextIdx = null;
      if (ev.key === "ArrowRight") nextIdx = (idx + 1) % buttons.length;
      else if (ev.key === "ArrowLeft") nextIdx = (idx - 1 + buttons.length) % buttons.length;
      else if (ev.key === "Home") nextIdx = 0;
      else if (ev.key === "End") nextIdx = buttons.length - 1;
      if (nextIdx !== null) {
        ev.preventDefault();
        const target = buttons[nextIdx];
        onChange(target.getAttribute(attrName));
        target.focus();
      }
    });
  });
}

// Lightbox
const lightbox = document.getElementById("plate-lightbox");
const lbImg = document.getElementById("lightbox-img");
const lbTitle = document.getElementById("lightbox-title");
const lbCaption = document.getElementById("lightbox-caption");
const lbClose = document.getElementById("lightbox-close");
let lastFocusEl = null;

function openLightbox(triggerEl) {
  if (!lightbox || !lbImg || !lbTitle || !lbCaption) return;
  const src = triggerEl.dataset.lightboxSrc;
  if (!src) return;
  const lang = getLang();
  const titleKey = triggerEl.dataset.lightboxId;
  const capKey = triggerEl.dataset.lightboxCap;
  const titleText = titleKey ? t(lang, titleKey) : "Lumice";
  const capText = capKey ? t(lang, capKey) : "";

  lbImg.src = src;
  lbImg.alt = capText || titleText;
  lbTitle.textContent = titleText;
  lbCaption.textContent = capText;
  lastFocusEl = triggerEl;
  lightbox.hidden = false;
  document.body.style.overflow = "hidden";
  if (lbClose) lbClose.focus();
}

function closeLightbox() {
  if (!lightbox || lightbox.hidden) return;
  lightbox.hidden = true;
  if (lbImg) lbImg.removeAttribute("src");
  document.body.style.overflow = "";
  if (lastFocusEl && typeof lastFocusEl.focus === "function") {
    lastFocusEl.focus();
  }
  lastFocusEl = null;
}

document.querySelectorAll(".plate-trigger").forEach((el) => {
  el.addEventListener("click", () => openLightbox(el));
});

if (lbClose) {
  lbClose.addEventListener("click", closeLightbox);
}

if (lightbox) {
  lightbox.addEventListener("click", (ev) => {
    if (ev.target === lightbox) closeLightbox();
  });
}

document.addEventListener("keydown", (ev) => {
  if (ev.key === "Tab" && lightbox && !lightbox.hidden) {
    ev.preventDefault();
    if (lbClose) lbClose.focus();
  }
  if (ev.key === "Escape" && lightbox && !lightbox.hidden) {
    ev.preventDefault();
    closeLightbox();
  }
});

wireTablist("[data-gui-tab]", "data-gui-tab", (tab) => {
  activeGuiTab = tab;
  renderGuiStage();
});

wireTablist("[data-start-tab]", "data-start-tab", (tab) => {
  activeStartTab = tab;
  renderStartTabs();
});

window.addEventListener("lumice:langchange", () => {
  renderGuiStage();
});

renderGuiStage();
renderStartTabs();
