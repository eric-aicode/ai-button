/*
  ==========================================================================
  🔀 全站雙開發板版本切換器（ESP8266 D1 mini V4 ⇄ ESP32-C3 Super Mini）
  - 支援網址參數鎖定：?board=d1mini 或 ?board=esp32c3（開課發連結直接指定！）
  - 自動記憶於 localStorage，跨頁瀏覽保持一致版本
  - 透過 html[data-board="..."] 與 [data-board-only="..."] 零閃爍切換內容
  - 切換時觸發 window "boardchange" 事件供互動工具（如咒語煉金爐）即時更新
  ==========================================================================
*/
(function () {
  var STORAGE_KEY = "ai_button_board_mode_v1";
  var VALID = { d1mini: true, esp32c3: true };

  function readInitialBoard() {
    try {
      var params = new URLSearchParams(window.location.search);
      var q = (params.get("board") || "").toLowerCase().trim();
      if (q === "esp32" || q === "c3" || q === "esp32-c3" || q === "supermini") q = "esp32c3";
      if (q === "d1" || q === "esp8266" || q === "d1_mini") q = "d1mini";
      if (VALID[q]) {
        try { localStorage.setItem(STORAGE_KEY, q); } catch (e) {}
        return q;
      }
    } catch (e) {}
    try {
      var saved = localStorage.getItem(STORAGE_KEY);
      if (VALID[saved]) return saved;
    } catch (e) {}
    return "d1mini";
  }

  var currentBoard = readInitialBoard();
  document.documentElement.setAttribute("data-board", currentBoard);

  // Inject CSS early so [data-board-only] switches cleanly with zero flicker
  var style = document.createElement("style");
  style.id = "board-switcher-style";
  style.textContent = [
    'html[data-board="d1mini"] [data-board-only="esp32c3"] { display: none !important; }',
    'html[data-board="esp32c3"] [data-board-only="d1mini"] { display: none !important; }',
    '.board-switch-pill {',
    '  display: inline-flex; align-items: center; gap: 3px; padding: 3px;',
    '  border-radius: 999px; background: #f1f5f9; border: 1.5px solid #cbd5e1;',
    '  box-shadow: 0 2px 6px rgba(15, 23, 42, 0.06); font-family: inherit;',
    '}',
    '.board-switch-pill.floating {',
    '  position: fixed; top: 12px; right: 16px; z-index: 999;',
    '  background: rgba(15, 23, 42, 0.88); border-color: rgba(148, 163, 184, 0.45);',
    '  backdrop-filter: blur(8px);',
    '}',
    '.bs-btn {',
    '  border: none; background: transparent; color: #475569; font-family: inherit;',
    '  font-size: 0.78rem; font-weight: 800; padding: 5px 10px; border-radius: 999px;',
    '  cursor: pointer; transition: all 0.16s ease; white-space: nowrap; line-height: 1.2;',
    '}',
    '.board-switch-pill.floating .bs-btn { color: #cbd5e1; }',
    '.bs-btn:hover { color: #0f172a; }',
    '.board-switch-pill.floating .bs-btn:hover { color: #ffffff; }',
    '.bs-btn.active[data-val="d1mini"] {',
    '  background: linear-gradient(135deg, #0284c7, #1d4ed8); color: #ffffff;',
    '  box-shadow: 0 2px 8px rgba(29, 78, 216, 0.28);',
    '}',
    '.bs-btn.active[data-val="esp32c3"] {',
    '  background: linear-gradient(135deg, #7c3aed, #db2777); color: #ffffff;',
    '  box-shadow: 0 2px 8px rgba(124, 58, 237, 0.32);',
    '}',
    '.bs-toast {',
    '  position: fixed; bottom: 22px; left: 50%; transform: translateX(-50%) translateY(14px);',
    '  background: #0f172a; color: #ffffff; font-size: 0.86rem; font-weight: 800;',
    '  padding: 9px 18px; border-radius: 999px; box-shadow: 0 10px 26px rgba(15,23,42,0.28);',
    '  border: 1.5px solid #38bdf8; opacity: 0; pointer-events: none; z-index: 9999;',
    '  transition: all 0.22s ease; white-space: nowrap;',
    '}',
    '.bs-toast.show { opacity: 1; transform: translateX(-50%) translateY(0); }',
    '@media print { .board-switch-pill, .bs-toast { display: none !important; } }'
  ].join("\n");
  (document.head || document.documentElement).appendChild(style);

  function showSwitchToast(board) {
    var toast = document.getElementById("boardSwitchToast");
    if (!toast) {
      toast = document.createElement("div");
      toast.id = "boardSwitchToast";
      toast.className = "bs-toast";
      document.body.appendChild(toast);
    }
    toast.textContent = board === "esp32c3"
      ? "🟣 已切換為：ESP32-C3 Super Mini 版本講義"
      : "🔵 已切換為：ESP8266 D1 mini (V4) 版本講義";
    toast.classList.add("show");
    clearTimeout(toast._t);
    toast._t = setTimeout(function () { toast.classList.remove("show"); }, 2200);
  }

  function updateButtonsUI() {
    document.querySelectorAll(".bs-btn[data-val]").forEach(function (btn) {
      var isActive = btn.getAttribute("data-val") === currentBoard;
      btn.classList.toggle("active", isActive);
      btn.setAttribute("aria-pressed", isActive ? "true" : "false");
    });
  }

  function setBoardMode(board, silent) {
    if (!VALID[board]) return;
    currentBoard = board;
    document.documentElement.setAttribute("data-board", currentBoard);
    try { localStorage.setItem(STORAGE_KEY, currentBoard); } catch (e) {}
    try {
      var url = new URL(window.location.href);
      if (currentBoard === "esp32c3") {
        url.searchParams.set("board", "esp32c3");
      } else {
        url.searchParams.delete("board");
      }
      window.history.replaceState({}, "", url.toString());
    } catch (e) {}
    updateButtonsUI();
    window.dispatchEvent(new CustomEvent("boardchange", { detail: { board: currentBoard } }));
    if (!silent) showSwitchToast(currentBoard);
  }

  function mountSwitcher() {
    if (document.getElementById("globalBoardSwitcher")) {
      updateButtonsUI();
      return;
    }
    var pill = document.createElement("div");
    pill.id = "globalBoardSwitcher";
    pill.className = "board-switch-pill";
    pill.setAttribute("role", "group");
    pill.setAttribute("aria-label", "切換開發板版本");
    pill.title = "切換全站開發板版本（可透過 ?board=esp32c3 鎖定網址）";

    var btnD1 = document.createElement("button");
    btnD1.type = "button";
    btnD1.className = "bs-btn";
    btnD1.setAttribute("data-val", "d1mini");
    btnD1.textContent = "🔵 D1 mini";
    btnD1.addEventListener("click", function () { setBoardMode("d1mini", false); });

    var btnC3 = document.createElement("button");
    btnC3.type = "button";
    btnC3.className = "bs-btn";
    btnC3.setAttribute("data-val", "esp32c3");
    btnC3.textContent = "🟣 ESP32-C3";
    btnC3.addEventListener("click", function () { setBoardMode("esp32c3", false); });

    pill.appendChild(btnD1);
    pill.appendChild(btnC3);

    var navLinks = document.querySelector(".topnav .nav-links");
    var topbarActions = document.querySelector(".topbar-actions, .slide-controls");
    if (navLinks) {
      navLinks.insertBefore(pill, navLinks.firstChild);
    } else if (topbarActions) {
      topbarActions.insertBefore(pill, topbarActions.firstChild);
    } else {
      pill.classList.add("floating");
      document.body.appendChild(pill);
    }
    updateButtonsUI();
    window.dispatchEvent(new CustomEvent("boardchange", { detail: { board: currentBoard } }));
  }

  window.getCurrentBoard = function () { return currentBoard; };
  window.setBoardMode = setBoardMode;

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", mountSwitcher);
  } else {
    mountSwitcher();
  }
})();
