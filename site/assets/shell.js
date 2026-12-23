/* ==========================================================================
   Lumice Shared Site Shell — Language, Theme, Navigation & Copy Helpers
   ========================================================================== */

import { DOC_BLOB_BASE, t } from "./i18n.js";

const LANG_KEY = "lumice-site-lang";
const THEME_KEY = "lumice-site-theme";

function normalizeLang(raw) {
  if (!raw) return null;
  const s = String(raw).trim().toLowerCase();
  if (s === "zh" || s.startsWith("zh-")) return "zh";
  if (s === "en" || s.startsWith("en-")) return "en";
  return null;
}

function normalizeTheme(raw) {
  if (raw === "dark" || raw === "light") return raw;
  return null;
}

export function getInitialLang() {
  try {
    const params = new URLSearchParams(window.location.search);
    const fromUrl = normalizeLang(params.get("lang"));
    if (fromUrl) return fromUrl;
  } catch {
    // ignore URL errors
  }
  try {
    const stored = normalizeLang(localStorage.getItem(LANG_KEY));
    if (stored) return stored;
  } catch {
    // ignore storage errors
  }
  const navLang = normalizeLang(navigator.language || "");
  return navLang || "en";
}

export function getInitialTheme() {
  try {
    const params = new URLSearchParams(window.location.search);
    const fromUrl = normalizeTheme(params.get("theme"));
    if (fromUrl) return fromUrl;
  } catch {
    // ignore URL errors
  }
  try {
    const stored = normalizeTheme(localStorage.getItem(THEME_KEY));
    if (stored) return stored;
  } catch {
    // ignore storage errors
  }
  if (window.matchMedia && window.matchMedia("(prefers-color-scheme: dark)").matches) {
    return "dark";
  }
  return "light";
}

const state = {
  lang: getInitialLang(),
  theme: getInitialTheme(),
  pageKey: "home",
};

export function getLang() {
  return state.lang;
}

export function getTheme() {
  return state.theme;
}

function updateThemeButton() {
  const btn = document.getElementById("theme-toggle");
  if (!btn) return;
  const isDark = state.theme === "dark";
  const label = t(state.lang, isDark ? "theme.toLight" : "theme.toDark");
  btn.setAttribute("aria-label", label);
  btn.setAttribute("title", label);
  btn.setAttribute("aria-pressed", String(isDark));
  const sun = btn.querySelector(".icon-sun");
  const moon = btn.querySelector(".icon-moon");
  if (sun) sun.style.display = isDark ? "block" : "none";
  if (moon) moon.style.display = isDark ? "none" : "block";
}

function updateLangButtons() {
  document.querySelectorAll("[data-lang-btn]").forEach((btn) => {
    const target = btn.getAttribute("data-lang-btn");
    btn.setAttribute("aria-pressed", String(target === state.lang));
  });
}

export function applyTranslations(root = document) {
  const lang = state.lang;
  document.documentElement.lang = lang === "zh" ? "zh-CN" : "en";

  const titleKey = `title.${state.pageKey}`;
  const translatedTitle = t(lang, titleKey);
  if (translatedTitle && translatedTitle !== titleKey) {
    document.title = translatedTitle;
  }

  root.querySelectorAll("[data-i18n]").forEach((el) => {
    const key = el.getAttribute("data-i18n");
    el.textContent = t(lang, key);
  });

  root.querySelectorAll("[data-i18n-alt]").forEach((el) => {
    el.setAttribute("alt", t(lang, el.getAttribute("data-i18n-alt")));
  });

  root.querySelectorAll("[data-i18n-aria]").forEach((el) => {
    const key = el.getAttribute("data-i18n-aria");
    el.setAttribute("aria-label", t(lang, key));
  });

  root.querySelectorAll("[data-doc-en]").forEach((link) => {
    const rel =
      lang === "zh" && link.getAttribute("data-doc-zh")
        ? link.getAttribute("data-doc-zh")
        : link.getAttribute("data-doc-en");
    if (rel) {
      link.setAttribute("href", `${DOC_BLOB_BASE}/${rel}`);
    }
  });

  updateLangButtons();
  updateThemeButton();
}

export function setLang(nextLang) {
  const normalized = normalizeLang(nextLang) || "en";
  if (normalized === state.lang) return;
  state.lang = normalized;
  try {
    localStorage.setItem(LANG_KEY, normalized);
  } catch {
    // ignore storage failures
  }
  try {
    const url = new URL(window.location.href);
    if (url.searchParams.has("lang")) {
      url.searchParams.set("lang", normalized);
      window.history.replaceState(null, "", url.toString());
    }
  } catch {
    // ignore history errors
  }
  applyTranslations();
  window.dispatchEvent(new CustomEvent("lumice:langchange", { detail: { lang: normalized } }));
}

export function setTheme(nextTheme) {
  const normalized = normalizeTheme(nextTheme) || "light";
  state.theme = normalized;
  document.documentElement.setAttribute("data-theme", normalized);
  try {
    localStorage.setItem(THEME_KEY, normalized);
  } catch {
    // ignore storage failures
  }
  updateThemeButton();
  window.dispatchEvent(new CustomEvent("lumice:themechange", { detail: { theme: normalized } }));
}

export function initCopyButtons() {
  document.querySelectorAll("[data-copy-target]").forEach((btn) => {
    btn.addEventListener("click", async () => {
      const targetId = btn.getAttribute("data-copy-target");
      const el = targetId ? document.getElementById(targetId) : null;
      if (!el) return;
      const text = el.textContent || "";
      let ok = false;
      try {
        if (navigator.clipboard && navigator.clipboard.writeText) {
          await navigator.clipboard.writeText(text);
          ok = true;
        }
      } catch {
        ok = false;
      }
      if (!ok) {
        const ta = document.createElement("textarea");
        ta.value = text;
        ta.setAttribute("readonly", "");
        ta.style.position = "fixed";
        ta.style.opacity = "0";
        document.body.appendChild(ta);
        ta.select();
        try {
          document.execCommand("copy");
          ok = true;
        } catch {
          ok = false;
        }
        ta.remove();
      }
      if (ok) {
        btn.textContent = t(state.lang, "copy.done");
        window.setTimeout(() => {
          btn.textContent = t(state.lang, "copy.idle");
        }, 1600);
      }
    });
  });
}

export function initShell(pageKey) {
  state.pageKey = pageKey || "home";
  document.documentElement.setAttribute("data-theme", state.theme);
  try {
    const params = new URLSearchParams(window.location.search);
    if (normalizeLang(params.get("lang"))) {
      localStorage.setItem(LANG_KEY, state.lang);
    }
    if (normalizeTheme(params.get("theme"))) {
      localStorage.setItem(THEME_KEY, state.theme);
    }
  } catch {
    // ignore storage/URL errors
  }

  document.querySelectorAll("[data-lang-btn]").forEach((btn) => {
    btn.addEventListener("click", () => {
      setLang(btn.getAttribute("data-lang-btn"));
    });
  });

  const themeBtn = document.getElementById("theme-toggle");
  if (themeBtn) {
    themeBtn.addEventListener("click", () => {
      setTheme(state.theme === "dark" ? "light" : "dark");
    });
  }

  applyTranslations();
  initCopyButtons();

  return {
    getLang,
    getTheme,
    setLang,
    setTheme,
  };
}
