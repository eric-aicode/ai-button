/*
  ==========================================================================
  📱 純前端離線 QR Code 投影產生器 (ISO/IEC 18004, Byte Mode, EC Level L)
  支援 Version 1 ~ 12（最長 367 UTF-8 bytes，含中文百分比編碼網址完全無壓力！）
  零外部 API 依賴，教室斷網也能秒開全螢幕大 QR Code 給台下掃描！
  ==========================================================================
*/
(function () {
  // GF(256) log/exp tables with primitive polynomial 0x11d
  const EXP = new Uint8Array(512);
  const LOG = new Uint8Array(256);
  (function initGF() {
    let x = 1;
    for (let i = 0; i < 255; i++) {
      EXP[i] = x;
      LOG[x] = i;
      x <<= 1;
      if (x & 256) x ^= 0x11d;
    }
    for (let i = 255; i < 512; i++) EXP[i] = EXP[i - 255];
  })();

  function gfMul(a, b) {
    return a === 0 || b === 0 ? 0 : EXP[LOG[a] + LOG[b]];
  }

  function rsGeneratorPoly(ecLen) {
    let poly = [1];
    for (let i = 0; i < ecLen; i++) {
      const next = new Array(poly.length + 1).fill(0);
      const factor = EXP[i];
      for (let j = 0; j < poly.length; j++) {
        next[j] ^= poly[j];
        next[j + 1] ^= gfMul(poly[j], factor);
      }
      poly = next;
    }
    return poly;
  }

  function rsCompute(data, ecLen) {
    const gen = rsGeneratorPoly(ecLen);
    const res = new Uint8Array(ecLen);
    for (let i = 0; i < data.length; i++) {
      const factor = data[i] ^ res[0];
      for (let j = 0; j < ecLen - 1; j++) res[j] = res[j + 1];
      res[ecLen - 1] = 0;
      if (factor !== 0) {
        for (let j = 0; j < ecLen; j++) {
          res[j] ^= gfMul(gen[j + 1], factor);
        }
      }
    }
    return res;
  }

  // Version 1..12 EC Level L specs: [totalDataBytes, ecPerBlock, blocksG1, dataG1, blocksG2, dataG2, alignCoords]
  const SPECS_L = [
    null,
    [19, 7, 1, 19, 0, 0, []],
    [34, 10, 1, 34, 0, 0, [6, 18]],
    [55, 15, 1, 55, 0, 0, [6, 22]],
    [80, 20, 1, 80, 0, 0, [6, 26]],
    [108, 26, 1, 108, 0, 0, [6, 30]],
    [136, 18, 2, 68, 0, 0, [6, 34]],
    [156, 20, 2, 78, 0, 0, [6, 22, 38]],
    [194, 24, 2, 97, 0, 0, [6, 24, 42]],
    [232, 30, 2, 116, 0, 0, [6, 26, 46]],
    [274, 18, 2, 68, 2, 69, [6, 28, 50]],
    [324, 20, 4, 81, 0, 0, [6, 30, 54]],
    [370, 24, 2, 92, 2, 93, [6, 32, 58]]
  ];

  // Precomputed 18-bit version info for Version 7..12
  const VERSION_INFO = {
    7: 0x07c94, 8: 0x085bc, 9: 0x09a99, 10: 0x0a4d3, 11: 0x0bbf6, 12: 0x0c762
  };

  // Format info for EC Level L (01) and Mask 0..7 (already XORed with 0x5412)
  const FORMAT_L = [
    0x77c4, 0x72f3, 0x7daa, 0x789d, 0x662f, 0x6318, 0x6c41, 0x6976
  ];

  function toUtf8Bytes(str) {
    if (typeof TextEncoder !== "undefined") {
      return Array.from(new TextEncoder().encode(str));
    }
    const utf8 = unescape(encodeURIComponent(str));
    const arr = [];
    for (let i = 0; i < utf8.length; i++) arr.push(utf8.charCodeAt(i));
    return arr;
  }

  function makeQRMatrix(text) {
    const bytes = toUtf8Bytes(text);
    let ver = 1;
    while (ver <= 12) {
      const lenBits = ver <= 9 ? 8 : 16;
      const capBits = SPECS_L[ver][0] * 8;
      if (4 + lenBits + bytes.length * 8 <= capBits) break;
      ver++;
    }
    if (ver > 12) throw new Error("URL too long for QR");

    const spec = SPECS_L[ver];
    const totalData = spec[0], ecPerBlock = spec[1];
    const g1Cnt = spec[2], g1Len = spec[3], g2Cnt = spec[4], g2Len = spec[5];
    const align = spec[6];
    const size = ver * 4 + 17;

    // 1. Build bit stream (Mode 0100 Byte + length + data + terminator + pad)
    const bits = [];
    function pushBits(val, count) {
      for (let i = count - 1; i >= 0; i--) bits.push((val >> i) & 1);
    }
    pushBits(0b0100, 4);
    pushBits(bytes.length, ver <= 9 ? 8 : 16);
    for (let i = 0; i < bytes.length; i++) pushBits(bytes[i], 8);
    const maxBits = totalData * 8;
    for (let i = 0; i < 4 && bits.length < maxBits; i++) bits.push(0);
    while (bits.length % 8 !== 0) bits.push(0);
    const dataBytes = [];
    for (let i = 0; i < bits.length; i += 8) {
      let b = 0;
      for (let j = 0; j < 8; j++) b = (b << 1) | bits[i + j];
      dataBytes.push(b);
    }
    let padToggle = true;
    while (dataBytes.length < totalData) {
      dataBytes.push(padToggle ? 0xec : 0x11);
      padToggle = !padToggle;
    }

    // 2. Split into RS blocks & interleave
    const dataBlocks = [], ecBlocks = [];
    let offset = 0;
    for (let i = 0; i < g1Cnt; i++) {
      const blk = dataBytes.slice(offset, offset + g1Len);
      offset += g1Len;
      dataBlocks.push(blk);
      ecBlocks.push(rsCompute(blk, ecPerBlock));
    }
    for (let i = 0; i < g2Cnt; i++) {
      const blk = dataBytes.slice(offset, offset + g2Len);
      offset += g2Len;
      dataBlocks.push(blk);
      ecBlocks.push(rsCompute(blk, ecPerBlock));
    }

    const finalBytes = [];
    const maxBlkLen = Math.max(g1Len, g2Len);
    for (let i = 0; i < maxBlkLen; i++) {
      for (let b = 0; b < dataBlocks.length; b++) {
        if (i < dataBlocks[b].length) finalBytes.push(dataBlocks[b][i]);
      }
    }
    for (let i = 0; i < ecPerBlock; i++) {
      for (let b = 0; b < ecBlocks.length; b++) finalBytes.push(ecBlocks[b][i]);
    }

    // 3. Create matrix & function module mask
    const grid = Array.from({ length: size }, function () { return new Uint8Array(size); });
    const isFunc = Array.from({ length: size }, function () { return new Uint8Array(size); });

    function setFunc(r, c, val) {
      if (r >= 0 && r < size && c >= 0 && c < size) {
        grid[r][c] = val ? 1 : 0;
        isFunc[r][c] = 1;
      }
    }

    // Finder patterns + separators
    function drawFinder(top, left) {
      for (let r = -1; r <= 7; r++) {
        for (let c = -1; c <= 7; c++) {
          const dist = Math.max(Math.abs(r - 3), Math.abs(c - 3));
          const dark = (r >= 0 && r <= 6 && c >= 0 && c <= 6) && (dist !== 2);
          setFunc(top + r, left + c, dark);
        }
      }
    }
    drawFinder(0, 0);
    drawFinder(0, size - 7);
    drawFinder(size - 7, 0);

    // Alignment patterns
    for (let i = 0; i < align.length; i++) {
      for (let j = 0; j < align.length; j++) {
        const cr = align[i], cc = align[j];
        if (isFunc[cr][cc]) continue;
        for (let r = -2; r <= 2; r++) {
          for (let c = -2; c <= 2; c++) {
            const d = Math.max(Math.abs(r), Math.abs(c));
            setFunc(cr + r, cc + c, d !== 1);
          }
        }
      }
    }

    // Timing patterns
    for (let i = 8; i < size - 8; i++) {
      setFunc(6, i, i % 2 === 0);
      setFunc(i, 6, i % 2 === 0);
    }

    // Dark module & reserve format areas
    setFunc(size - 8, 8, 1);
    for (let i = 0; i < 9; i++) {
      if (!isFunc[8][i]) setFunc(8, i, 0);
      if (!isFunc[i][8]) setFunc(i, 8, 0);
    }
    for (let i = size - 8; i < size; i++) {
      setFunc(8, i, 0);
      setFunc(i, 8, 0);
    }

    // Version info for ver >= 7
    if (ver >= 7) {
      const vBits = VERSION_INFO[ver];
      for (let i = 0; i < 18; i++) {
        const bit = (vBits >> i) & 1;
        const r = Math.floor(i / 3);
        const c = size - 11 + (i % 3);
        setFunc(r, c, bit);
        setFunc(c, r, bit);
      }
    }

    // 4. Place data bits in zigzag
    const finalBits = [];
    for (let i = 0; i < finalBytes.length; i++) {
      for (let b = 7; b >= 0; b--) finalBits.push((finalBytes[i] >> b) & 1);
    }
    let bitIdx = 0;
    let upward = true;
    for (let right = size - 1; right >= 1; right -= 2) {
      if (right === 6) right = 5;
      for (let step = 0; step < size; step++) {
        const r = upward ? (size - 1 - step) : step;
        for (let dx = 0; dx < 2; dx++) {
          const c = right - dx;
          if (!isFunc[r][c]) {
            grid[r][c] = bitIdx < finalBits.length ? finalBits[bitIdx++] : 0;
          }
        }
      }
      upward = !upward;
    }

    // 5. Apply Mask 0 ((r + c) % 2 === 0) & write Format Info
    const maskId = 0;
    for (let r = 0; r < size; r++) {
      for (let c = 0; c < size; c++) {
        if (!isFunc[r][c] && ((r + c) % 2 === 0)) {
          grid[r][c] ^= 1;
        }
      }
    }

    const fmt = FORMAT_L[maskId];
    for (let i = 0; i <= 5; i++) grid[8][i] = (fmt >> (14 - i)) & 1;
    grid[8][7] = (fmt >> 8) & 1;
    grid[8][8] = (fmt >> 7) & 1;
    grid[7][8] = (fmt >> 6) & 1;
    for (let i = 0; i <= 5; i++) grid[5 - i][8] = (fmt >> (5 - i)) & 1;
    for (let i = 0; i <= 7; i++) grid[8][size - 1 - i] = (fmt >> i) & 1;
    for (let i = 0; i <= 6; i++) grid[size - 7 + i][8] = (fmt >> (14 - i)) & 1;

    return grid;
  }

  function renderQRSvg(text, px) {
    const grid = makeQRMatrix(text);
    const n = grid.length;
    const quiet = 4;
    const total = n + quiet * 2;
    let path = "";
    for (let r = 0; r < n; r++) {
      for (let c = 0; c < n; c++) {
        if (grid[r][c]) {
          path += "M" + (c + quiet) + "," + (r + quiet) + "h1v1h-1z";
        }
      }
    }
    const sz = px || 280;
    return (
      '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ' + total + ' ' + total + '" width="' + sz + '" height="' + sz + '" shape-rendering="crispEdges">' +
      '<rect width="100%" height="100%" fill="#ffffff" rx="1"/>' +
      '<path d="' + path + '" fill="#0f172a"/>' +
      '</svg>'
    );
  }

  // Build shared fullscreen QR projection modal + floating button
  function appendBoardParam(u) {
    try {
      if (window.getCurrentBoard && window.getCurrentBoard() === "esp32c3" && u.indexOf("board=") === -1) {
        return u + (u.indexOf("?") === -1 ? "?board=esp32c3" : "&board=esp32c3");
      }
    } catch (e) {}
    return u;
  }

  function getShareUrl() {
    if (window.location.protocol === "file:") {
      const file = decodeURIComponent(window.location.pathname.split("/").pop() || "index.html");
      return appendBoardParam("https://eric-aicode.github.io/ai-button/" + (file === "index.html" ? "" : file));
    }
    return appendBoardParam(window.location.href);
  }

  function openQrModal(customUrl, customTitle) {
    const url = appendBoardParam(customUrl || getShareUrl());
    const title = customTitle || document.title.split("｜")[0];
    let overlay = document.getElementById("globalQrOverlay");
    if (!overlay) {
      overlay = document.createElement("div");
      overlay.id = "globalQrOverlay";
      overlay.style.cssText =
        "position:fixed;inset:0;z-index:9999;background:rgba(15,23,42,0.82);backdrop-filter:blur(8px);display:flex;align-items:center;justify-content:center;padding:20px;";
      overlay.onclick = function (e) {
        if (e.target === overlay) overlay.style.display = "none";
      };
      overlay.innerHTML =
        '<div style="background:#ffffff;color:#0f172a;border-radius:24px;padding:28px 32px;max-width:460px;width:100%;text-align:center;box-shadow:0 24px 60px rgba(0,0,0,0.45);border:4px solid #38bdf8;font-family:\'Noto Sans TC\',sans-serif;">' +
        '<div style="display:inline-block;background:#eff6ff;color:#1d4ed8;font-size:0.8rem;font-weight:900;padding:4px 12px;border-radius:999px;margin-bottom:8px;">📱 手機掃碼立刻開啟本頁</div>' +
        '<h2 id="qrModalTitle" style="margin:0 0 14px;font-size:1.3rem;font-weight:900;color:#0f172a;"></h2>' +
        '<div id="qrModalSvg" style="display:inline-block;padding:12px;background:#fff;border:2px solid #e2e8f0;border-radius:18px;margin-bottom:12px;"></div>' +
        '<div id="qrModalUrl" style="font-size:0.78rem;font-weight:700;color:#475569;word-break:break-all;background:#f8fafc;padding:8px 10px;border-radius:10px;border:1px solid #e2e8f0;margin-bottom:14px;"></div>' +
        '<div style="display:flex;gap:8px;justify-content:center;">' +
        '<button type="button" id="qrCopyUrlBtn" style="border:none;background:#1d4ed8;color:#fff;font-family:inherit;font-size:0.88rem;font-weight:900;padding:9px 16px;border-radius:11px;cursor:pointer;">📋 複製網址</button>' +
        '<button type="button" id="qrCloseBtn" style="border:1.5px solid #cbd5e1;background:#fff;color:#0f172a;font-family:inherit;font-size:0.88rem;font-weight:900;padding:9px 16px;border-radius:11px;cursor:pointer;">✖ 關閉投影</button>' +
        '</div></div>';
      document.body.appendChild(overlay);
      document.getElementById("qrCloseBtn").onclick = function () {
        overlay.style.display = "none";
      };
    }

    document.getElementById("qrModalTitle").textContent = title;
    document.getElementById("qrModalUrl").textContent = decodeURI(url);
    document.getElementById("qrModalSvg").innerHTML = renderQRSvg(encodeURI(decodeURI(url)), 270);
    document.getElementById("qrCopyUrlBtn").onclick = function () {
      const btn = this;
      if (navigator.clipboard && navigator.clipboard.writeText) {
        navigator.clipboard.writeText(url).then(function () {
          btn.textContent = "✅ 已複製網址！";
          setTimeout(function () { btn.textContent = "📋 複製網址"; }, 1800);
        });
      }
    };
    overlay.style.display = "flex";
  }

  // Auto-inject sleek QR trigger button into topnav if present
  function injectQrButton() {
    const nav = document.querySelector(".nav-links, .toolbar-actions");
    if (!nav || document.getElementById("autoQrNavBtn")) return;
    const btn = document.createElement("button");
    btn.id = "autoQrNavBtn";
    btn.type = "button";
    btn.className = nav.classList.contains("toolbar-actions") ? "btn" : "nav-btn";
    btn.textContent = "📱 QR 投影";
    btn.title = "全螢幕顯示本頁 QR Code 給台下老師掃描";
    btn.onclick = function () { openQrModal(); };
    nav.appendChild(btn);
  }

  window.ButtonCityQR = {
    renderSvg: renderQRSvg,
    open: openQrModal
  };

  if (typeof document !== "undefined") {
    if (document.readyState === "loading") {
      document.addEventListener("DOMContentLoaded", injectQrButton);
    } else {
      injectQrButton();
    }
  }
})();
