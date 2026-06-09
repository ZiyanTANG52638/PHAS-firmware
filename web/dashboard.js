/* ============================================================
   PHAS · Engineering Dashboard — JavaScript
   Extracted from firmware PROGMEM for standalone development.

   🔧 API Configuration
   ─────────────────────────────────────────────────────────
   Same API_BASE as app.js — change to match your device IP
   or use mDNS hostname: http://phas.local
   ============================================================ */

// ── API 端点配置 ──────────────────────────────────────────────
// AP-FIRST 模式：ESP32 始终广播热点 PHAS-Device，固定 IP 192.168.4.1
const API_BASE = "http://192.168.4.1";
// ─────────────────────────────────────────────────────────────

// ── Canvas 折线图渲染函数 ──────────────────────────────────────
function drawLineChart(canvasId, datasets, minY, maxY) {
  const canvas = document.getElementById(canvasId);
  if (!canvas) return;
  const ctx = canvas.getContext('2d');
  const w   = canvas.width;
  const h   = canvas.height;
  const pad = 30;

  ctx.clearRect(0, 0, w, h);

  // 背景
  ctx.fillStyle = '#ffffff';
  ctx.fillRect(0, 0, w, h);

  // 网格线（横向5条）
  ctx.strokeStyle = '#f3f4f6';
  ctx.lineWidth   = 1;
  for (let i = 0; i <= 4; i++) {
    const y = pad + (h - 2 * pad) * i / 4;
    ctx.beginPath();
    ctx.moveTo(pad, y);
    ctx.lineTo(w - pad, y);
    ctx.stroke();
  }

  // 坐标轴
  ctx.strokeStyle = '#9ca3af';
  ctx.beginPath();
  ctx.moveTo(pad, pad);
  ctx.lineTo(pad, h - pad);
  ctx.lineTo(w - pad, h - pad);
  ctx.stroke();

  // 各数据系列
  datasets.forEach(ds => {
    const arr = ds.data || [];
    if (arr.length < 2) return;

    ctx.strokeStyle = ds.color;
    ctx.lineWidth   = 2.5;
    ctx.beginPath();

    for (let i = 0; i < arr.length; i++) {
      const x = pad + (w - 2 * pad) * i / Math.max(1, arr.length - 1);
      const y = h - pad - ((arr[i] - minY) / Math.max(0.1, maxY - minY)) * (h - 2 * pad);
      if (i === 0) ctx.moveTo(x, y);
      else         ctx.lineTo(x, y);
    }
    ctx.stroke();
  });
}

// ── 数据拉取（每秒轮询 /data） ────────────────────────────────
async function fetchData() {
  try {
    const res = await fetch(`${API_BASE}/data`);
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const data = await res.json();

    document.getElementById('errorBanner').style.display = 'none';

    // 传感器数值卡
    document.getElementById('temp').textContent =
      (Number.isFinite(data.temp)     && !isNaN(data.temp))     ? data.temp.toFixed(2)     : '-';
    document.getElementById('hum').textContent =
      (Number.isFinite(data.humidity) && !isNaN(data.humidity)) ? data.humidity.toFixed(2) : '-';
    document.getElementById('accelMag').textContent =
      (Number.isFinite(data.accelMag) && !isNaN(data.accelMag)) ? data.accelMag.toFixed(2) : '-';
    document.getElementById('gyroMag').textContent =
      (Number.isFinite(data.gyroMag)  && !isNaN(data.gyroMag))  ? data.gyroMag.toFixed(2)  : '-';

    // 状态面板
    document.getElementById('levelText').textContent =
      `PHAS LEVEL ${data.level} [${data.levelText}]`;
    document.getElementById('advice').textContent     = data.advice;
    document.getElementById('statusText').textContent = data.status;
    document.getElementById('ipText').textContent     = data.ip;
    document.getElementById('lastUpdate').textContent = `${data.lastUpdateSec} s`;
    document.getElementById('statusPanel').style.background = data.color;

    // 历史数组
    const tempHist  = data.tempHistory  || [];
    const humHist   = data.humHistory   || [];
    const levelHist = data.levelHistory || [];

    // 温湿度图表 Y 轴范围自适应
    let thMin = 0, thMax = 100;
    const merged = tempHist.concat(humHist).filter(v => !isNaN(v) && v !== null);
    if (merged.length > 0) {
      thMin = Math.min(...merged) - 2;
      thMax = Math.max(...merged) + 2;
      if (thMax - thMin < 10) thMax = thMin + 10;
    }

    drawLineChart(
      'thChart',
      [
        { data: tempHist,  color: '#dc2626' },
        { data: humHist,   color: '#2563eb' }
      ],
      thMin, thMax
    );

    drawLineChart(
      'phasChart',
      [{ data: levelHist, color: '#7c3aed' }],
      1, 4
    );

  } catch (err) {
    console.error('[PHAS Dashboard] Fetch error:', err);
    document.getElementById('errorBanner').style.display = 'block';
  }
}

// ── 启动 ──────────────────────────────────────────────────────
fetchData();
setInterval(fetchData, 1000);
