/* ============================================================
   PHAS · Heat Protection — User App JavaScript
   Extracted from firmware PROGMEM for standalone development.

   🔧 API Configuration
   ─────────────────────────────────────────────────────────
   Development  →  open web/index.html via VSCode Live Server
                   (e.g. http://127.0.0.1:5500/index.html)
                   This file fetches sensor data from API_BASE below.

   Production   →  device reachable at http://phas.local
                   thanks to ESP32 mDNS (MDNS.begin("phas"))

   To switch targets, change API_BASE only. No firmware rebuild needed.
   ============================================================ */

// ── API 端点配置 ──────────────────────────────────────────────
// AP-FIRST 模式：ESP32 始终广播热点 PHAS-Device，固定 IP 192.168.4.1
// 开发时：连接手机/电脑到 PHAS-Device WiFi，再用 Live Server 打开 index.html
const API_BASE = "http://192.168.4.1";
// ─────────────────────────────────────────────────────────────

// ── Toast 通知系统 ─────────────────────────────────────────────
let toastTimer;

function triggerToast(action) {
  const toast = document.getElementById('globalToast');
  clearTimeout(toastTimer);

  if (action === 'rest') {
    toast.style.background = '#f0fdf4';
    toast.style.color      = '#15803d';
    toast.style.border     = '1px solid #bbf7d0';
    toast.textContent      = 'Rest recorded. PHAS is monitoring passively while you recover.';
  } else if (action === 'route') {
    toast.style.background = '#ecfdf5';
    toast.style.color      = '#065f46';
    toast.style.border     = '1px solid #a7f3d0';
    toast.textContent      = 'Street heat map opened. Shaded routes highlighted in green.';
  } else if (action === 'help') {
    toast.style.background = '#fef2f2';
    toast.style.color      = '#b91c1c';
    toast.style.border     = '1px solid #fecaca';
    toast.textContent      = '🆘 Alert sent. ZHANG Qiang (300m away) and your daughter Li Mei have been notified. Stay where you are.';
  }

  toast.style.display = 'block';
  toastTimer = setTimeout(() => { toast.style.display = 'none'; }, 6000);
}

// ── 底部导航 tab 切换 ──────────────────────────────────────────
function setActiveTab(el) {
  document.querySelectorAll('.nav-tab').forEach(t => t.classList.remove('active-tab'));
  el.classList.add('active-tab');
}

// ── PHAS 等级配置映射 ──────────────────────────────────────────
// 每个等级映射到：标题 / 行动指令 / 路线指令 / 社区状态 / 紧急程度标签
const LEVEL_CONFIG = {
  1: {
    tag:                 "LEVEL 1 · SAFE",
    title:               "You're safe to walk",
    action:              "Route looks good. Continue your walk as planned.",
    routeAction:         "Current route: Shaded community path — 3°C cooler than main road.",
    routeClass:          "",
    exposure:            "Shaded path",
    exposureClass:       "cool",
    communityTitle:      "Yantian Community",
    communityStatus:     "All clear — no action needed.",
    communityClass:      "available",
    neighbourHeader:     "Nearby Volunteers",
    neighbourHeaderClass:"",
    zqBadge:             "Available",
    zqBadgeClass:        "",
    lmBadge:             "On standby",
    lmBadgeClass:        "",
    helpBtnText:         "🆘 Request Help Now",
    bgColor:             "#16a34a",
    urgency:             false
  },
  2: {
    tag:                 "LEVEL 2 · CAUTION",
    title:               "Heat building — adjust now",
    action:              "Slow your pace now. Drink water. Move to the shaded side of the street.",
    routeAction:         "Turn left at next junction — Commercial St is shaded and 3°C cooler. Return home by 1:00 PM.",
    routeClass:          "level-2",
    exposure:            "Mild exposure",
    exposureClass:       "",
    communityTitle:      "Yantian Community",
    communityStatus:     "2 volunteers nearby — available if needed.",
    communityClass:      "available",
    neighbourHeader:     "Nearby Volunteers",
    neighbourHeaderClass:"",
    zqBadge:             "Available",
    zqBadgeClass:        "",
    lmBadge:             "On standby",
    lmBadgeClass:        "",
    helpBtnText:         "🆘 Request Help Now",
    bgColor:             "#d97706",
    urgency:             false
  },
  3: {
    tag:                 "URGENT · LEVEL 3",
    title:               "Stop and find shade",
    action:              "Stop walking. Find a shaded seat or building entrance and sit for 5 minutes. Do not continue in direct sun.",
    routeAction:         "Do not continue on this road. Nearest cool space: Community Hall B — 80m ahead on left. Go there now.",
    routeClass:          "level-3",
    exposure:            "High exposure",
    exposureClass:       "hot",
    communityTitle:      "Aug 15 · Heat Wave Level 3 Active",
    communityStatus:     "Neighbour ZHANG Qiang notified — 300m away.",
    communityClass:      "standby",
    neighbourHeader:     "NEIGHBOUR RESPONSE",
    neighbourHeaderClass:"urgent",
    zqBadge:             "Responding",
    zqBadgeClass:        "responding",
    lmBadge:             "Notified",
    lmBadgeClass:        "responding",
    helpBtnText:         "🆘 Request Escort Home",
    bgColor:             "#ea580c",
    urgency:             true
  },
  4: {
    tag:                 "URGENT · LEVEL 4 — DANGER",
    title:               "Body temperature rising — act now",
    action:              "Stop now. Stay where you are. Help is being notified — do not continue walking alone.",
    routeAction:         "Stay here. Nearest cool space: Farmer's Market (indoor) — 50m. Wait for ZHANG Qiang to escort you.",
    routeClass:          "level-4",
    exposure:            "Extreme exposure",
    exposureClass:       "hot",
    communityTitle:      "EMERGENCY ACTIVE",
    communityStatus:     "ZHANG Qiang responding · Li Mei notified.",
    communityClass:      "urgent",
    neighbourHeader:     "EMERGENCY RESPONSE",
    neighbourHeaderClass:"urgent",
    zqBadge:             "En route",
    zqBadgeClass:        "urgent",
    lmBadge:             "Calling now",
    lmBadgeClass:        "urgent",
    helpBtnText:         "📞 Call for Help Now",
    bgColor:             "#dc2626",
    urgency:             true
  }
};

// ── 应用等级配置到 DOM ─────────────────────────────────────────
function applyLevel(level) {
  const cfg = LEVEL_CONFIG[level] || LEVEL_CONFIG[1];

  // 主状态卡
  document.getElementById('statusCard').style.backgroundColor = cfg.bgColor;
  document.getElementById('urgencyTag').textContent            = cfg.tag;
  document.getElementById('levelTitle').textContent            = cfg.title;
  document.getElementById('actionInstruction').textContent     = cfg.action;

  // 路线指令块
  const routeBlock = document.getElementById('routeActionBlock');
  routeBlock.className = 'route-action-block ' + cfg.routeClass;
  document.getElementById('routeActionText').textContent = cfg.routeAction;

  const expEl = document.getElementById('exposureValue');
  expEl.textContent = cfg.exposure;
  expEl.className   = 'route-info-value ' + cfg.exposureClass;

  // 社区状态块
  document.getElementById('communityTitle').textContent = cfg.communityTitle;
  const csEl = document.getElementById('communityStatusText');
  csEl.textContent = cfg.communityStatus;
  csEl.className   = 'stat-value ' + cfg.communityClass;

  const nhEl = document.getElementById('neighbourHeader');
  nhEl.textContent = cfg.neighbourHeader;
  nhEl.className   = 'neighbour-header ' + cfg.neighbourHeaderClass;

  const zqEl = document.getElementById('zqBadge');
  zqEl.textContent = cfg.zqBadge;
  zqEl.className   = 'neighbour-badge ' + cfg.zqBadgeClass;

  const lmEl = document.getElementById('lmBadge');
  lmEl.textContent = cfg.lmBadge;
  lmEl.className   = 'neighbour-badge ' + cfg.lmBadgeClass;

  document.getElementById('helpBtn').textContent = cfg.helpBtnText;
}

// ── 数据拉取（每秒轮询 /data） ────────────────────────────────
async function fetchData() {
  try {
    const res = await fetch(`${API_BASE}/data`);
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const data = await res.json();

    document.getElementById('errorBanner').style.display = 'none';

    // 温湿度数值
    const tempVal = (Number.isFinite(data.temp) && !isNaN(data.temp))
      ? data.temp.toFixed(1) : '-';
    const humVal  = (Number.isFinite(data.humidity) && !isNaN(data.humidity))
      ? data.humidity.toFixed(0) : '-';

    document.getElementById('temp').textContent = tempVal;
    document.getElementById('hum').textContent  = humVal;

    // 温度副标签
    const tempNum   = parseFloat(tempVal);
    const tempSubEl = document.getElementById('tempSub');
    if (tempNum >= 34) {
      tempSubEl.className   = 'metric-sub elevated';
      tempSubEl.textContent = 'Very high';
    } else if (tempNum >= 31) {
      tempSubEl.className   = 'metric-sub elevated';
      tempSubEl.textContent = 'Elevated';
    } else {
      tempSubEl.className   = 'metric-sub normal';
      tempSubEl.textContent = 'Normal range';
    }

    // 湿度副标签
    const humNum   = parseFloat(humVal);
    const humSubEl = document.getElementById('humSub');
    if (humNum >= 80) {
      humSubEl.className   = 'metric-sub elevated';
      humSubEl.textContent = 'High humidity';
    } else {
      humSubEl.className   = 'metric-sub normal';
      humSubEl.textContent = 'Normal range';
    }

    // 运动数据
    const aMag = (Number.isFinite(data.accelMag) && !isNaN(data.accelMag))
      ? data.accelMag.toFixed(2) : '-';
    const gMag = (Number.isFinite(data.gyroMag) && !isNaN(data.gyroMag))
      ? data.gyroMag.toFixed(2)  : '-';
    document.getElementById('motionText').textContent =
      `Accel: ${aMag} m/s²  ·  Gyro: ${gMag} rad/s`;

    // 行为指令层：根据 PHAS 等级更新全部 UI
    applyLevel(data.level || 1);

  } catch (err) {
    console.error('[PHAS] Fetch error:', err);
    document.getElementById('errorBanner').style.display = 'block';
  }
}

// ── 启动 ──────────────────────────────────────────────────────
fetchData();
setInterval(fetchData, 1000);
