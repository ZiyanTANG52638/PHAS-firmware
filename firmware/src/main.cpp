// ============================================================
//  PHAS - Personalised Heat Alert System
//  Firmware: ESP32-C3 (PlatformIO / Arduino framework)
//
//  Network strategy: AP-FIRST (stable outdoor demo mode)
//    SSID: PHAS-Device  |  Password: 12345678
//    Fixed device IP: http://192.168.4.1
//
//  HTTP endpoints (CORS enabled):
//    GET /           -> Full PHAS user app (inlined HTML/CSS/JS)
//    GET /simple     -> Same user app (alias)
//    GET /dashboard  -> Engineering dashboard
//    GET /health     -> JSON health check
//    GET /data       -> JSON sensor telemetry
//
//  Sensors:
//    SHT31   - temperature + humidity (I2C 0x44)
//    MPU6050 - accelerometer + gyroscope (I2C 0x68)
// ============================================================

#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include "tcpip_adapter.h"
#include <Adafruit_SHT31.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <math.h>

// ========================
// Network config
// ========================
const char* AP_SSID   = "PHAS-Device";
const char* AP_PASS   = "12345678";

// ========================
// I2C pins
// ========================
static const uint8_t I2C_SDA_PIN = 8;
static const uint8_t I2C_SCL_PIN = 9;

// ========================
// Sensor objects
// ========================
Adafruit_SHT31   sht31 = Adafruit_SHT31();
Adafruit_MPU6050 mpu;
WebServer        server(80);
DNSServer        dnsServer;

// =========================================================================
// Embedded HTML — User App  (/ and /simple)
// Source: phas_heat_protection_app.html (new design)
// Adaptations: Google Fonts removed (offline AP), /dashboard link, real /data fetch
// =========================================================================
static const char USER_APP_HTML[] PROGMEM = R"rawphas(<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
  <title>PHAS · Heat Protection</title>
  <!-- Google Fonts omitted — offline AP mode. System fonts used. -->
  <style>
    :root {
      --font-family: -apple-system, BlinkMacSystemFont, "SF Pro Text", "Segoe UI", Roboto, Helvetica, Arial, sans-serif;
      --bg-gradient-safe: linear-gradient(135deg, #072e27 0%, #0d4a3e 50%, #051d18 100%);
      --bg-gradient-caution: linear-gradient(135deg, #2e2407 0%, #4a390d 50%, #1d1505 100%);
      --bg-gradient-warning: linear-gradient(135deg, #381a04 0%, #5c2b06 50%, #241103 100%);
      --bg-gradient-danger: linear-gradient(135deg, #300609 0%, #4c0e12 50%, #1e0304 100%);
      --bg-gradient-extreme: linear-gradient(135deg, #2a0307 0%, #450a0a 50%, #1c0002 100%);
      --safe: #22c55e;
      --safe-bg: rgba(34,197,94,0.15);
      --safe-border: rgba(34,197,94,0.3);
      --caution: #eab308;
      --caution-bg: rgba(234,179,8,0.15);
      --caution-border: rgba(234,179,8,0.3);
      --danger: #ef4444;
      --danger-bg: rgba(239,68,68,0.15);
      --danger-border: rgba(239,68,68,0.3);
      --text-dark: #0f172a;
      --text-muted: #64748b;
      --text-white: #ffffff;
      --text-white-muted: rgba(255,255,255,0.7);
      --shadow-sm: 0 4px 12px rgba(0,0,0,0.05);
      --shadow-md: 0 12px 24px rgba(0,0,0,0.12);
      --shadow-lg: 0 20px 40px rgba(0,0,0,0.18), inset 0 1px 1px rgba(255,255,255,0.5);
      --transition-base: all 0.4s cubic-bezier(0.16,1,0.3,1);
    }
    *{box-sizing:border-box;margin:0;padding:0;-webkit-font-smoothing:antialiased;-moz-osx-font-smoothing:grayscale;}
    body{font-family:var(--font-family);color:var(--text-dark);background:var(--bg-gradient-safe);min-height:100vh;display:flex;justify-content:center;transition:background 0.8s ease;overflow-x:hidden;}
    ::-webkit-scrollbar{width:6px;}
    ::-webkit-scrollbar-track{background:rgba(0,0,0,0.1);}
    ::-webkit-scrollbar-thumb{background:rgba(255,255,255,0.15);border-radius:4px;}
    .app-container{width:100%;max-width:440px;min-height:100vh;padding:24px 20px 110px 20px;position:relative;display:flex;flex-direction:column;gap:20px;}
    .demo-bar{background:rgba(15,23,42,0.4);backdrop-filter:blur(16px);-webkit-backdrop-filter:blur(16px);border:1px solid rgba(255,255,255,0.1);border-radius:16px;padding:10px 14px;margin-bottom:8px;z-index:100;overflow:hidden;max-height:200px;opacity:1;transition:max-height 0.3s ease,opacity 0.3s ease,padding 0.3s ease,margin 0.3s ease;}
    .demo-bar.hidden{max-height:0;opacity:0;padding-top:0;padding-bottom:0;margin-bottom:0;border-color:transparent;}
    .demo-bar-title{font-size:10px;font-weight:700;text-transform:uppercase;letter-spacing:1px;color:var(--text-white-muted);margin-bottom:8px;text-align:center;}
    .demo-buttons{display:flex;flex-wrap:wrap;gap:6px;}
    .demo-btn{flex:1;min-width:70px;padding:8px 4px;font-size:11px;font-weight:600;border-radius:10px;border:none;background:rgba(255,255,255,0.1);color:var(--text-white);cursor:pointer;transition:var(--transition-base);}
    .demo-btn:hover{background:rgba(255,255,255,0.2);}
    .demo-btn.active{background:#ffffff;color:#0f172a;box-shadow:var(--shadow-sm);}
    @keyframes slideUp{from{opacity:0;transform:translateY(24px);}to{opacity:1;transform:translateY(0);}}
    section{animation:slideUp 0.6s cubic-bezier(0.16,1,0.3,1) both;}
    section:nth-of-type(1){animation-delay:0.05s;}
    section:nth-of-type(2){animation-delay:0.15s;}
    section:nth-of-type(3){animation-delay:0.25s;}
    .error-banner{background:rgba(239,68,68,0.95);backdrop-filter:blur(12px);-webkit-backdrop-filter:blur(12px);color:var(--text-white);padding:14px 18px;border-radius:16px;font-size:12px;line-height:1.5;text-align:center;border:1px solid rgba(255,255,255,0.2);box-shadow:var(--shadow-md);display:none;animation:slideUp 0.4s ease;}
    .app-header{display:flex;justify-content:space-between;align-items:center;padding:10px 4px;color:var(--text-white);}
    .header-left h1{font-size:26px;font-weight:800;letter-spacing:-0.5px;line-height:1.2;}
    .header-left p{font-size:14px;font-weight:500;color:var(--text-white-muted);margin-top:4px;}
    .header-bell{width:44px;height:44px;border-radius:50%;background:rgba(255,255,255,0.12);border:1px solid rgba(255,255,255,0.15);display:flex;align-items:center;justify-content:center;font-size:18px;cursor:pointer;transition:var(--transition-base);}
    .header-bell:active{transform:scale(0.92);background:rgba(255,255,255,0.2);}
    .section-card{background:rgba(255,252,249,0.94);backdrop-filter:blur(20px) saturate(190%);-webkit-backdrop-filter:blur(20px) saturate(190%);border-radius:24px;border:1px solid rgba(255,255,255,0.45);box-shadow:var(--shadow-lg);padding:24px;display:flex;flex-direction:column;gap:16px;transition:var(--transition-base);}
    .status-card{border-radius:24px;padding:28px 24px;color:var(--text-white);transition:var(--transition-base);box-shadow:var(--shadow-lg);border:1px solid rgba(255,255,255,0.2);position:relative;overflow:hidden;margin-bottom:20px;}
    .status-card::before{content:'';position:absolute;top:-50%;left:-50%;width:200%;height:200%;background:radial-gradient(circle,rgba(255,255,255,0.15) 0%,rgba(255,255,255,0) 70%);pointer-events:none;}
    .status-urgency-tag{display:inline-block;font-size:11px;font-weight:800;text-transform:uppercase;letter-spacing:1.2px;padding:6px 12px;border-radius:30px;background:rgba(255,255,255,0.2);border:1px solid rgba(255,255,255,0.3);margin-bottom:16px;}
    .status-title{font-size:28px;font-weight:800;line-height:1.25;letter-spacing:-0.5px;margin-bottom:8px;}
    .status-action{font-size:14px;line-height:1.5;opacity:0.95;font-weight:500;}
    .metrics-row{display:grid;grid-template-columns:1fr 1fr;gap:16px;margin-bottom:16px;}
    .metric-card{background:rgba(255,252,249,0.94);backdrop-filter:blur(20px) saturate(180%);-webkit-backdrop-filter:blur(20px) saturate(180%);border-radius:20px;padding:20px;border:1px solid rgba(255,255,255,0.45);box-shadow:var(--shadow-md);transition:var(--transition-base);}
    .metric-card:active{transform:scale(0.97);}
    .metric-label{font-size:11px;font-weight:700;text-transform:uppercase;letter-spacing:1px;color:var(--text-muted);margin-bottom:8px;}
    .metric-value{font-size:38px;font-weight:300;color:var(--text-dark);line-height:1.1;font-variant-numeric:tabular-nums;display:flex;align-items:baseline;}
    .metric-unit{font-size:18px;font-weight:600;margin-left:2px;color:var(--text-muted);}
    .metric-sub{font-size:12px;font-weight:600;margin-top:8px;display:flex;align-items:center;gap:4px;}
    .metric-sub.normal{color:#16a34a;}
    .metric-sub.alert{color:#dc2626;}
    .motion-card{background:rgba(255,252,249,0.94);backdrop-filter:blur(20px) saturate(180%);-webkit-backdrop-filter:blur(20px) saturate(180%);border-radius:20px;padding:18px 20px;border:1px solid rgba(255,255,255,0.45);box-shadow:var(--shadow-md);margin-bottom:16px;}
    .motion-value{font-size:15px;font-weight:700;color:var(--text-dark);margin-top:6px;display:flex;align-items:center;gap:8px;}
    .pulse-dot{width:8px;height:8px;border-radius:50%;background:var(--safe);box-shadow:0 0 0 4px rgba(34,197,94,0.2);animation:pulse 1.8s infinite;}
    @keyframes pulse{0%{transform:scale(0.9);box-shadow:0 0 0 0px rgba(34,197,94,0.4);}70%{transform:scale(1.1);box-shadow:0 0 0 8px rgba(34,197,94,0);}100%{transform:scale(0.9);box-shadow:0 0 0 0px rgba(34,197,94,0);}}
    .section-label{font-size:11px;font-weight:800;text-transform:uppercase;letter-spacing:1.5px;color:var(--text-muted);}
    .section-title{font-size:20px;font-weight:800;color:var(--text-dark);letter-spacing:-0.3px;line-height:1.2;}
    .route-action-block{background:rgba(13,148,136,0.08);border:1px solid rgba(13,148,136,0.18);border-radius:16px;padding:16px;margin:4px 0;transition:var(--transition-base);}
    .route-action-label{font-size:11px;font-weight:800;text-transform:uppercase;letter-spacing:0.8px;color:#0d9488;margin-bottom:6px;}
    .route-action-text{font-size:14px;font-weight:600;color:#0f172a;line-height:1.4;}
    .route-info-row{display:flex;justify-content:space-between;align-items:center;padding:12px 0;border-bottom:1px solid rgba(0,0,0,0.05);font-size:14px;}
    .route-info-row:last-of-type{border-bottom:none;}
    .route-info-label{font-weight:500;color:var(--text-muted);}
    .route-info-value{font-weight:700;color:var(--text-dark);}
    .route-info-value.cool{color:#0d9488;background:rgba(13,148,136,0.08);padding:4px 10px;border-radius:30px;font-size:13px;}
    .neighbour-block{display:flex;flex-direction:column;gap:12px;background:rgba(0,0,0,0.02);padding:16px;border-radius:18px;border:1px solid rgba(0,0,0,0.04);}
    .neighbour-header{font-size:11px;font-weight:800;text-transform:uppercase;letter-spacing:1px;color:var(--text-muted);margin-bottom:4px;}
    .neighbour-row{display:flex;justify-content:space-between;align-items:center;padding:8px 0;}
    .neighbour-info{display:flex;align-items:center;gap:12px;}
    .neighbour-avatar{width:38px;height:38px;border-radius:50%;color:#ffffff;font-size:13px;font-weight:600;display:flex;align-items:center;justify-content:center;box-shadow:0 2px 8px rgba(0,0,0,0.1);transition:var(--transition-base);}
    .neighbour-avatar.style-1{background:linear-gradient(135deg,#90A4AE 0%,#78909C 100%);}
    .neighbour-avatar.style-2{background:linear-gradient(135deg,#B39DDB 0%,#9575CD 100%);}
    .neighbour-name{font-size:14px;font-weight:700;color:var(--text-dark);}
    .neighbour-dist{font-size:12px;color:var(--text-muted);margin-top:2px;}
    .status-badge{font-size:11px;font-weight:700;padding:5px 12px;border-radius:30px;border:1.5px solid;background:rgba(255,255,255,0.9);transition:all 0.3s ease;}
    body.level-safe .status-badge{border-color:#4CAF50;color:#2E7D32;background:rgba(76,175,80,0.15);}
    body.level-caution .status-badge{border-color:#FF9800;color:#E65100;background:rgba(255,152,0,0.15);}
    body.level-warning .status-badge{border-color:#FF5722;color:#D84315;background:rgba(255,87,34,0.15);}
    body.level-danger .status-badge{border-color:#F44336;color:#C62828;background:rgba(244,67,54,0.15);}
    body.level-extreme .status-badge{border-color:#B71C1C;color:#7f0000;background:rgba(183,28,28,0.15);}
    .community-stat-row{display:flex;justify-content:space-between;align-items:center;padding:10px 0;font-size:14px;}
    .stat-label{font-weight:500;color:var(--text-muted);}
    .stat-value{font-weight:700;color:var(--text-dark);}
    .support-status-text{font-weight:700;transition:color 0.3s ease;}
    body.level-safe .support-status-text{color:#4CAF50;}
    body.level-caution .support-status-text{color:#FF9800;}
    body.level-warning .support-status-text{color:#FF5722;}
    body.level-danger .support-status-text{color:#F44336;}
    body.level-extreme .support-status-text{color:#B71C1C;}
    .cool-room-status{font-weight:700;transition:color 0.3s ease;}
    body.level-safe .cool-room-status{color:#4CAF50;}
    body.level-caution .cool-room-status{color:#FF9800;}
    body.level-warning .cool-room-status{color:#FF5722;}
    body.level-danger .cool-room-status{color:#F44336;}
    body.level-extreme .cool-room-status{color:#B71C1C;}
    .checkin-block{background:rgba(0,0,0,0.02);border-radius:18px;border:1px solid rgba(0,0,0,0.04);padding:16px;}
    .checkin-header{font-size:12px;font-weight:800;color:var(--text-dark);margin-bottom:12px;}
    .checkin-row{display:flex;justify-content:space-between;align-items:center;padding:8px 0;font-size:13px;}
    .checkin-name{font-weight:600;display:flex;align-items:center;gap:8px;color:var(--text-dark);}
    .checkin-dot{width:8px;height:8px;border-radius:50%;transition:background 0.3s ease;}
    body.level-safe .checkin-dot.ok{background:#4CAF50;box-shadow:0 0 0 3px rgba(76,175,80,0.2);}
    body.level-caution .checkin-dot.ok{background:#66BB6A;box-shadow:0 0 0 3px rgba(102,187,106,0.2);}
    body.level-warning .checkin-dot.ok{background:#9CCC65;box-shadow:0 0 0 3px rgba(156,204,101,0.2);}
    body.level-danger .checkin-dot.ok{background:#AED581;box-shadow:0 0 0 3px rgba(174,213,129,0.2);}
    body.level-extreme .checkin-dot.ok{background:#C5E1A5;box-shadow:0 0 0 3px rgba(197,225,165,0.2);}
    body.level-safe .checkin-dot.noreply{background:#FFC107;box-shadow:0 0 0 3px rgba(255,193,7,0.2);}
    body.level-caution .checkin-dot.noreply{background:#FF9800;box-shadow:0 0 0 3px rgba(255,152,0,0.2);}
    body.level-warning .checkin-dot.noreply{background:#FF6F00;box-shadow:0 0 0 3px rgba(255,111,0,0.2);}
    body.level-danger .checkin-dot.noreply{background:#E65100;box-shadow:0 0 0 3px rgba(230,81,0,0.2);}
    body.level-extreme .checkin-dot.noreply{background:#B71C1C;box-shadow:0 0 0 3px rgba(183,28,28,0.2);}
    .checkin-time{font-weight:500;color:var(--text-muted);}
    .btn{width:100%;min-height:48px;border-radius:16px;border:none;font-family:var(--font-family);font-size:15px;font-weight:700;cursor:pointer;display:flex;align-items:center;justify-content:center;gap:8px;transition:var(--transition-base);}
    .btn:active{transform:scale(0.96);}
    .btn-secondary{background:rgba(15,23,42,0.06);color:var(--text-dark);border:1px solid rgba(0,0,0,0.05);}
    .btn-secondary:hover{background:rgba(15,23,42,0.1);}
    .btn-outline{background:transparent;border:1.5px solid rgba(15,23,42,0.15);color:var(--text-dark);}
    .btn-outline:hover{background:rgba(15,23,42,0.04);border-color:rgba(15,23,42,0.3);}
    .btn-help{background:#ef4444;color:white;box-shadow:0 4px 16px rgba(239,68,68,0.3);}
    .btn-help:hover{background:#dc2626;box-shadow:0 6px 20px rgba(239,68,68,0.4);}
    .rest-button{background:rgba(255,255,255,0.95);backdrop-filter:blur(10px);-webkit-backdrop-filter:blur(10px);border:2px solid rgba(255,255,255,0.4);border-radius:12px;padding:16px 24px;width:100%;font-family:var(--font-family);font-size:15px;font-weight:600;color:#1a1a1a;box-shadow:0 4px 16px rgba(0,0,0,0.15),0 2px 4px rgba(0,0,0,0.08);cursor:pointer;display:flex;align-items:center;justify-content:center;transition:all 0.2s ease;}
    .rest-button:hover{background:rgba(255,255,255,1);transform:translateY(-2px);box-shadow:0 6px 20px rgba(0,0,0,0.2);}
    .rest-button:active{transform:translateY(0);}
    .footnote{font-size:11px;color:var(--text-muted);text-align:center;line-height:1.4;margin-top:-4px;}
    .engineering-link{text-align:center;padding:10px 0;}
    .engineering-link a{color:var(--text-white-muted);text-decoration:none;font-size:13px;font-weight:600;transition:var(--transition-base);display:inline-block;padding:4px 8px;}
    .engineering-link a:hover{color:var(--text-white);transform:translateY(-1px);}
    .toast-alert{position:fixed;bottom:100px;left:50%;transform:translateX(-50%) translateY(100px);background:rgba(15,23,42,0.95);backdrop-filter:blur(12px);-webkit-backdrop-filter:blur(12px);border:1px solid rgba(255,255,255,0.15);color:white;padding:14px 24px;border-radius:30px;font-size:13px;font-weight:600;box-shadow:var(--shadow-lg);z-index:1000;opacity:0;transition:all 0.4s cubic-bezier(0.175,0.885,0.32,1.275);pointer-events:none;white-space:nowrap;}
    .toast-alert.show{opacity:1;transform:translateX(-50%) translateY(0);}
    .app-bottom-nav{position:fixed;bottom:20px;left:50%;transform:translateX(-50%);width:calc(100% - 32px);max-width:408px;background:rgba(255,255,255,0.85);backdrop-filter:blur(20px) saturate(190%);-webkit-backdrop-filter:blur(20px) saturate(190%);border:1px solid rgba(255,255,255,0.4);border-radius:28px;box-shadow:var(--shadow-lg);display:flex;justify-content:space-around;padding:8px;z-index:999;}
    .nav-tab{flex:1;text-decoration:none;color:var(--text-muted);display:flex;flex-direction:column;align-items:center;gap:4px;padding:10px 0;border-radius:20px;transition:var(--transition-base);}
    .nav-icon{font-size:20px;transition:var(--transition-base);}
    .nav-tab div:last-child{font-size:10px;font-weight:700;text-transform:uppercase;letter-spacing:0.5px;}
    .nav-tab:active{transform:scale(0.9);}
    .nav-tab.active-tab{color:#0f172a;background:rgba(0,0,0,0.04);}
    .nav-tab.active-tab .nav-icon{transform:scale(1.15);}
  </style>
</head>
<body class="level-safe">

  <div class="app-container">

    <div id="demoBar" class="demo-bar hidden">
      <div class="demo-bar-title">Prototype Level Controller</div>
      <div class="demo-buttons">
        <button class="demo-btn active" onclick="setPhasLevel(1)">Lv.1 Safe</button>
        <button class="demo-btn" onclick="setPhasLevel(2)">Lv.2 Caution</button>
        <button class="demo-btn" onclick="setPhasLevel(3)">Lv.3 Warning</button>
        <button class="demo-btn" onclick="setPhasLevel(4)">Lv.4 Danger</button>
        <button class="demo-btn" onclick="setPhasLevel(5)">Lv.5 Extreme</button>
      </div>
    </div>

    <div id="errorBanner" class="error-banner">&#9888;&#65039; Device connection lost &#8212; Connect to <strong>PHAS-Device</strong> WiFi, then open <strong>http://192.168.4.1</strong></div>

    <div class="app-header">
      <div class="header-left">
        <h1>Hello, WANG Fang</h1>
        <p>Here's your heat status today</p>
      </div>
      <div style="display:flex;align-items:center;gap:8px;">
        <div class="header-bell" onclick="triggerToast('Notifications up to date')">&#128276;</div>
        <div class="header-bell" id="demoToggle" onclick="toggleDemoBar()" title="Prototype controls">&#9881;&#65039;</div>
      </div>
    </div>

    <section id="monitor">
      <div id="statusCard" class="status-card" style="background:#16a34a;">
        <span id="urgencyTag" class="status-urgency-tag">Current Heat Status</span>
        <div id="levelTitle" class="status-title">You're safe to walk</div>
        <div id="actionInstruction" class="status-action">Route looks good. Continue your walk as planned.</div>
      </div>

      <div class="metrics-row">
        <div class="metric-card" onclick="triggerToast('Street Temperature Sensor')">
          <div class="metric-label">Street Temp</div>
          <div class="metric-value">
            <span id="temp">-</span>
            <span class="metric-unit">&#176;C</span>
          </div>
          <div id="tempSub" class="metric-sub normal">
            <span class="pulse-dot" style="background:#22c55e;"></span> Sensor reading
          </div>
        </div>
        <div class="metric-card" onclick="triggerToast('Humidity Sensor')">
          <div class="metric-label">Humidity</div>
          <div class="metric-value">
            <span id="hum">-</span>
            <span class="metric-unit">%</span>
          </div>
          <div id="humSub" class="metric-sub normal">
            <span class="pulse-dot" style="background:#22c55e;"></span> Sensor reading
          </div>
        </div>
      </div>

      <div class="motion-card">
        <div class="metric-label">Body Movement</div>
        <div id="motionText" class="motion-value">
          <span class="pulse-dot"></span> Awaiting telemetry...
        </div>
      </div>

      <button class="rest-button" onclick="triggerToast('Rest registered with community dispatch')">I am resting</button>
    </section>

    <section id="route" class="section-card">
      <div class="section-label">Route Guidance</div>
      <div class="section-title">Your Street Right Now</div>
      <div id="routeActionBlock" class="route-action-block">
        <div class="route-action-label">What to do &#8594;</div>
        <div id="routeActionText" class="route-action-text">Current route is shaded &#8212; 3&#176;C cooler than main road.</div>
      </div>
      <div class="route-info-row">
        <span class="route-info-label">Current exposure</span>
        <span id="exposureValue" class="route-info-value cool">Shaded path</span>
      </div>
      <div class="route-info-row">
        <span class="route-info-label">Nearest cool space</span>
        <span class="route-info-value cool" style="background:rgba(13,148,136,0.08);color:#0d9488;">Community Hall B &#183; 80m</span>
      </div>
      <div class="route-info-row">
        <span class="route-info-label">Temp difference</span>
        <span class="route-info-value">3&#176;C cooler on shaded path</span>
      </div>
      <button class="btn btn-outline" onclick="triggerToast('Opening detailed safe navigation map...')">View on Map</button>
      <p class="footnote">Route guidance is simulated for prototype demonstration.</p>
    </section>

    <section id="community" class="section-card">
      <div class="section-label">Community Support</div>
      <div class="section-title" id="communityTitle">Yantian Community</div>
      <div id="neighbourBlock" class="neighbour-block">
        <div id="neighbourHeader" class="neighbour-header">Nearby Volunteers</div>
        <div class="neighbour-row">
          <div class="neighbour-info">
            <div class="neighbour-avatar style-1">ZQ</div>
            <div>
              <div class="neighbour-name">ZHANG Qiang</div>
              <div class="neighbour-dist">300m away &#183; Farmer's Market</div>
            </div>
          </div>
          <div id="zqBadge" class="status-badge">Available</div>
        </div>
        <div class="neighbour-row">
          <div class="neighbour-info">
            <div class="neighbour-avatar style-2">LM</div>
            <div>
              <div class="neighbour-name">LI Mei (Daughter)</div>
              <div class="neighbour-dist">Family contact</div>
            </div>
          </div>
          <div id="lmBadge" class="status-badge">On standby</div>
        </div>
      </div>
      <div class="community-stat-row">
        <span class="stat-label">Support status</span>
        <span id="communityStatusText" class="stat-value support-status-text">All clear &#8212; no action needed.</span>
      </div>
      <div class="community-stat-row">
        <span class="stat-label">Volunteers active</span>
        <span class="stat-value">22 in area</span>
      </div>
      <div class="community-stat-row">
        <span class="stat-label">Cool room open</span>
        <span class="stat-value cool-room-status">Community Hall B &#183; till 6PM</span>
      </div>
      <div class="checkin-block">
        <div class="checkin-header">&#9728;&#65039; Morning Check-In &#183; 3 Neighbours</div>
        <div class="checkin-row">
          <div class="checkin-name"><span class="checkin-dot ok"></span>CHEN Lao (76)</div>
          <div class="checkin-time">7:42 AM</div>
        </div>
        <div class="checkin-row">
          <div class="checkin-name"><span class="checkin-dot ok"></span>ZHANG Wei (68)</div>
          <div class="checkin-time">8:05 AM</div>
        </div>
        <div class="checkin-row">
          <div class="checkin-name"><span class="checkin-dot noreply"></span>LIU Auntie (81)</div>
          <div class="checkin-time" style="color:#eab308;">No reply</div>
        </div>
      </div>
      <button id="helpBtn" class="btn btn-help" onclick="triggerToast('Emergency assistance notified!')">
        &#128682; Request Help Now
      </button>
      <p class="footnote">Community response is simulated in this prototype.</p>
    </section>

    <div class="engineering-link">
      <a href="/dashboard">View engineering dashboard &#8594;</a>
    </div>

  </div>

  <div id="globalToast" class="toast-alert"></div>

  <nav class="app-bottom-nav">
    <a href="#monitor" class="nav-tab active-tab" onclick="setActiveTab(this)">
      <div class="nav-icon">&#127777;&#65039;</div><div>Monitor</div>
    </a>
    <a href="#route" class="nav-tab" onclick="setActiveTab(this)">
      <div class="nav-icon">&#128506;&#65039;</div><div>Alerts</div>
    </a>
    <a href="#community" class="nav-tab" onclick="setActiveTab(this)">
      <div class="nav-icon">&#129309;</div><div>Community</div>
    </a>
    <a href="#profile" class="nav-tab" onclick="setActiveTab(this)">
      <div class="nav-icon">&#128100;</div><div>Profile</div>
    </a>
  </nav>

  <script>
    const API_BASE = "";
    let currentPhasLevel = 1;

    function triggerToast(message) {
      const toast = document.getElementById('globalToast');
      toast.innerText = message;
      toast.classList.add('show');
      setTimeout(() => { toast.classList.remove('show'); }, 2500);
    }

    function setActiveTab(el) {
      document.querySelectorAll('.nav-tab').forEach(tab => tab.classList.remove('active-tab'));
      el.classList.add('active-tab');
    }

    function animateValueChange(id, targetVal) {
      const element = document.getElementById(id);
      let currentVal = parseFloat(element.innerText) || 0;
      const steps = 10;
      const increment = (targetVal - currentVal) / steps;
      let counter = 0;
      const interval = setInterval(() => {
        currentVal += increment;
        element.innerText = currentVal.toFixed(1).replace('.0', '');
        counter++;
        if (counter >= steps) {
          clearInterval(interval);
          element.innerText = targetVal;
        }
      }, 30);
    }

    function setPhasLevel(level) {
      currentPhasLevel = level;
      const demoBtns = document.querySelectorAll('.demo-btn');
      demoBtns.forEach((btn, i) => {
        if (i + 1 === level) btn.classList.add('active');
        else btn.classList.remove('active');
      });
      document.body.className = '';
      const statusCard = document.getElementById('statusCard');
      const levelTitle = document.getElementById('levelTitle');
      const actionInstruction = document.getElementById('actionInstruction');
      const routeActionText = document.getElementById('routeActionText');
      const exposureValue = document.getElementById('exposureValue');
      const communityStatusText = document.getElementById('communityStatusText');
      const zqBadge = document.getElementById('zqBadge');
      const lmBadge = document.getElementById('lmBadge');

      if (level === 1) {
        document.body.classList.add('level-safe');
        document.body.style.background = 'var(--bg-gradient-safe)';
        statusCard.style.backgroundColor = '#16a34a';
        levelTitle.innerText = "You're safe to walk";
        actionInstruction.innerText = "Route looks good. Continue your walk as planned.";
        routeActionText.innerText = "Current route is shaded — 3°C cooler than main road.";
        exposureValue.innerText = "Shaded path";
        exposureValue.className = "route-info-value cool";
        communityStatusText.innerText = "All clear — no action needed.";
        zqBadge.innerText = "Available";
        lmBadge.innerText = "On standby";
      } else if (level === 2) {
        document.body.classList.add('level-caution');
        document.body.style.background = 'var(--bg-gradient-caution)';
        statusCard.style.backgroundColor = '#eab308';
        levelTitle.innerText = "Caution: Warm Conditions";
        actionInstruction.innerText = "Stay in shaded areas and carry water.";
        routeActionText.innerText = "Shaded corridor recommended. Avoid open concrete paths.";
        exposureValue.innerText = "Partially Shaded";
        exposureValue.className = "route-info-value";
        exposureValue.style.color = '#eab308';
        communityStatusText.innerText = "Advisory active — stay alert.";
        zqBadge.innerText = "On alert";
        lmBadge.innerText = "On standby";
      } else if (level === 3) {
        document.body.classList.add('level-warning');
        document.body.style.background = 'var(--bg-gradient-warning)';
        statusCard.style.backgroundColor = '#f97316';
        levelTitle.innerText = "Warning: High Heat Risk";
        actionInstruction.innerText = "Reduce speed. Rest in shade frequently.";
        routeActionText.innerText = "Main road is hot! Divert to Shaded Corridor B.";
        exposureValue.innerText = "Moderate Exposure";
        exposureValue.className = "route-info-value";
        exposureValue.style.color = '#f97316';
        communityStatusText.innerText = "Warning active — volunteers standby.";
        zqBadge.innerText = "Dispatched";
        lmBadge.innerText = "Notified";
      } else if (level === 4) {
        document.body.classList.add('level-danger');
        document.body.style.background = 'var(--bg-gradient-danger)';
        statusCard.style.backgroundColor = '#ef4444';
        levelTitle.innerText = "Danger: Extreme Temperatures";
        actionInstruction.innerText = "Seek immediate air conditioning. Limit outdoor exposure.";
        routeActionText.innerText = "DANGER: Do not use open streets. Shaded paths only.";
        exposureValue.innerText = "Extreme Exposure";
        exposureValue.className = "route-info-value";
        exposureValue.style.color = '#ef4444';
        communityStatusText.innerText = "Danger active — volunteers deploying.";
        zqBadge.innerText = "Heading to you";
        lmBadge.innerText = "Contacting you";
      } else if (level === 5) {
        document.body.classList.add('level-extreme');
        document.body.style.background = 'var(--bg-gradient-extreme)';
        statusCard.style.backgroundColor = '#7f1d1d';
        levelTitle.innerText = "Critical: Heat Emergency";
        actionInstruction.innerText = "STOP immediately. Get to nearest cooling space and seek aid.";
        routeActionText.innerText = "EMERGENCY: Complete exposure. Move to Community Hall B immediately.";
        exposureValue.innerText = "CRITICAL DANGER";
        exposureValue.className = "route-info-value";
        exposureValue.style.color = '#7f1d1d';
        communityStatusText.innerText = "Emergency active — active dispatching.";
        zqBadge.innerText = "Arriving now";
        lmBadge.innerText = "On route";
      }
    }

    // Live data fetch from ESP32 /data endpoint
    async function fetchData() {
      try {
        const res = await fetch(API_BASE + '/data');
        if (!res.ok) throw new Error('HTTP ' + res.status);
        const data = await res.json();

        document.getElementById('errorBanner').style.display = 'none';

        // Update real sensor values
        if (Number.isFinite(data.temp) && !isNaN(data.temp)) {
          document.getElementById('temp').innerText = data.temp.toFixed(1);
        }
        if (Number.isFinite(data.humidity) && !isNaN(data.humidity)) {
          document.getElementById('hum').innerText = Math.round(data.humidity);
        }

        // Sub label states
        const tempNum = data.temp || 0;
        const humNum  = data.humidity || 0;
        document.getElementById('tempSub').className = tempNum >= 31 ? 'metric-sub alert' : 'metric-sub normal';
        document.getElementById('humSub').className  = humNum  >= 70 ? 'metric-sub alert' : 'metric-sub normal';

        // Motion / movement telemetry
        const aMag = Number.isFinite(data.accelMag) ? data.accelMag.toFixed(2) : '-';
        const gMag = Number.isFinite(data.gyroMag)  ? data.gyroMag.toFixed(2)  : '-';
        document.getElementById('motionText').innerHTML =
          '<span class="pulse-dot"></span> Accel: ' + aMag + ' m/s\u00B2  \u00B7  Gyro: ' + gMag + ' rad/s';

        // Apply PHAS level (firmware levels 1-4; level 5 = demo-only)
        const level = data.level || 1;
        if (level !== currentPhasLevel) {
          setPhasLevel(level);
        }

      } catch(err) {
        console.error('[PHAS] Fetch error:', err);
        document.getElementById('errorBanner').style.display = 'block';
      }
    }

    function toggleDemoBar() {
      const bar = document.getElementById('demoBar');
      const isHidden = bar.classList.contains('hidden');
      if (isHidden) {
        bar.classList.remove('hidden');
        localStorage.setItem('phas_demo', '1');
      } else {
        bar.classList.add('hidden');
        localStorage.setItem('phas_demo', '0');
      }
    }

    function initDemoBar() {
      const bar = document.getElementById('demoBar');
      // Default: hidden (production mode). Show only if user previously enabled.
      if (localStorage.getItem('phas_demo') === '1') {
        bar.classList.remove('hidden');
      }
    }

    window.onload = function() {
      initDemoBar();         // restore toggle state from localStorage
      setPhasLevel(1);       // initialise visual state
      fetchData();           // immediate first poll
      setInterval(fetchData, 2000);  // poll every 2 seconds
    };
  </script>
</body>
</html>)rawphas";

// =========================================================================
// Embedded HTML — Engineering Dashboard  (/dashboard)
// dashboard.html + dashboard.css + dashboard.js inlined
// =========================================================================
static const char DASHBOARD_HTML[] PROGMEM = R"rawdash(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>PHAS Engineering Dashboard</title>
<style>
:root{--bg:#103b2f;--card:#ffffff;--text-dark:#111827;--text-muted:#4b5563;--danger:#dc2626}
body{font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;margin:0;padding:24px;background:var(--bg);color:var(--text-dark)}
.container{max-width:1040px;margin:0 auto;display:flex;flex-direction:column;gap:20px}
.header-bar{display:flex;justify-content:space-between;align-items:center;flex-wrap:wrap;gap:12px}
.title h1{font-size:26px;font-weight:800;color:white;margin:0}
.title p{font-size:13px;color:rgba(255,255,255,0.7);margin-top:2px}
.back-btn{color:#ffffff;text-decoration:none;font-weight:700;background:rgba(255,255,255,0.15);padding:12px 20px;border-radius:14px;font-size:14px;transition:background 0.2s}
.back-btn:hover{background:rgba(255,255,255,0.25)}
.error-banner{background-color:var(--danger);color:white;padding:14px;border-radius:14px;text-align:center;font-weight:bold;display:none}
.status-panel{color:white;border-radius:24px;padding:24px;box-shadow:0 8px 25px rgba(0,0,0,0.15);transition:background-color 0.4s ease}
.panel-label{font-size:12px;font-weight:700;opacity:0.8;text-transform:uppercase;letter-spacing:1px}
.panel-level{font-size:34px;font-weight:900;margin:6px 0 10px 0}
.panel-advice{font-size:16px;opacity:0.95;line-height:1.4}
.meta-row{display:grid;grid-template-columns:repeat(auto-fit,minmax(220px,1fr));gap:12px;margin-top:16px;border-top:1px solid rgba(255,255,255,0.15);padding-top:14px;font-size:13px}
.meta-item span{font-weight:700}
.grid-metrics{display:grid;grid-template-columns:repeat(auto-fit,minmax(220px,1fr));gap:16px}
.card{background:var(--card);border-radius:20px;padding:20px;box-shadow:0 4px 15px rgba(0,0,0,0.05)}
.card-label{font-size:13px;color:var(--text-muted);font-weight:700;margin-bottom:6px}
.card-value{font-size:32px;font-weight:800}
.chart-box{background:var(--card);border-radius:24px;padding:24px;box-shadow:0 4px 15px rgba(0,0,0,0.05)}
.chart-header{font-size:16px;font-weight:700;margin-bottom:4px}
.chart-legend{font-size:12px;color:var(--text-muted);margin-bottom:12px}
canvas{width:100%;height:220px;display:block;background:#ffffff;border-radius:12px}
</style>
</head>
<body>
<div class="container">
  <div id="errorBanner" class="error-banner">&#9888;&#65039; Device connection lost &#8212; Connect to <strong>PHAS-Device</strong> WiFi, then open <strong>http://192.168.4.1</strong></div>
  <div class="header-bar">
    <div class="title">
      <h1>PHAS Engineering Dashboard</h1>
      <p>Implementation Evidence &amp; Signal Verification Core</p>
    </div>
    <a class="back-btn" href="/">&#8592; Switch to User App</a>
  </div>
  <div id="statusPanel" class="status-panel" style="background:#6b7280;">
    <div class="panel-label">System State Machine</div>
    <div id="levelText" class="panel-level">LOADING...</div>
    <div id="advice" class="panel-advice">Synchronizing...</div>
    <div class="meta-row">
      <div class="meta-item">Diagnostics: <span id="statusText">-</span></div>
      <div class="meta-item">IP Target: <span id="ipText">-</span></div>
      <div class="meta-item">Device Live Counter: <span id="lastUpdate">-</span></div>
    </div>
  </div>
  <div class="grid-metrics">
    <div class="card"><div class="card-label">Temperature</div><div class="card-value"><span id="temp">-</span> &#176;C</div></div>
    <div class="card"><div class="card-label">Humidity</div><div class="card-value"><span id="hum">-</span> %</div></div>
    <div class="card"><div class="card-label">Accel Magnitude</div><div class="card-value"><span id="accelMag">-</span></div></div>
    <div class="card"><div class="card-label">Gyro Magnitude</div><div class="card-value"><span id="gyroMag">-</span></div></div>
  </div>
  <div class="chart-box">
    <div class="chart-header">Microclimate Stream Log (SHT31)</div>
    <div class="chart-legend">
      <span style="color:#dc2626;font-weight:bold;">&#9473;</span> Temp (&#176;C)
      &nbsp;&nbsp;&nbsp;&nbsp;
      <span style="color:#2563eb;font-weight:bold;">&#9473;</span> Humidity (%)
    </div>
    <canvas id="thChart" width="900" height="220"></canvas>
  </div>
  <div class="chart-box">
    <div class="chart-header">PHAS Filtered Risk Curve</div>
    <div class="chart-legend">
      <span style="color:#7c3aed;font-weight:bold;">&#9473;</span> Evaluated State Level (1&#8211;4 Matrix)
    </div>
    <canvas id="phasChart" width="900" height="220"></canvas>
  </div>
</div>
<script>
const API_BASE = "";
function drawLineChart(canvasId, datasets, minY, maxY) {
  const canvas = document.getElementById(canvasId);
  if (!canvas) return;
  const ctx = canvas.getContext('2d');
  const w = canvas.width, h = canvas.height, pad = 30;
  ctx.clearRect(0, 0, w, h);
  ctx.fillStyle = '#ffffff'; ctx.fillRect(0, 0, w, h);
  ctx.strokeStyle = '#f3f4f6'; ctx.lineWidth = 1;
  for (let i = 0; i <= 4; i++) {
    const y = pad + (h - 2*pad)*i/4;
    ctx.beginPath(); ctx.moveTo(pad, y); ctx.lineTo(w-pad, y); ctx.stroke();
  }
  ctx.strokeStyle = '#9ca3af';
  ctx.beginPath(); ctx.moveTo(pad, pad); ctx.lineTo(pad, h-pad); ctx.lineTo(w-pad, h-pad); ctx.stroke();
  datasets.forEach(ds => {
    const arr = ds.data || [];
    if (arr.length < 2) return;
    ctx.strokeStyle = ds.color; ctx.lineWidth = 2.5; ctx.beginPath();
    for (let i = 0; i < arr.length; i++) {
      const x = pad + (w-2*pad)*i/Math.max(1, arr.length-1);
      const y = h - pad - ((arr[i]-minY)/Math.max(0.1, maxY-minY))*(h-2*pad);
      if (i===0) ctx.moveTo(x,y); else ctx.lineTo(x,y);
    }
    ctx.stroke();
  });
}
async function fetchData() {
  try {
    const res = await fetch(API_BASE + '/data');
    if (!res.ok) throw new Error('HTTP ' + res.status);
    const data = await res.json();
    document.getElementById('errorBanner').style.display = 'none';
    document.getElementById('temp').textContent     = (Number.isFinite(data.temp)     && !isNaN(data.temp))     ? data.temp.toFixed(2)     : '-';
    document.getElementById('hum').textContent      = (Number.isFinite(data.humidity) && !isNaN(data.humidity)) ? data.humidity.toFixed(2) : '-';
    document.getElementById('accelMag').textContent = (Number.isFinite(data.accelMag) && !isNaN(data.accelMag)) ? data.accelMag.toFixed(2) : '-';
    document.getElementById('gyroMag').textContent  = (Number.isFinite(data.gyroMag)  && !isNaN(data.gyroMag))  ? data.gyroMag.toFixed(2)  : '-';
    document.getElementById('levelText').textContent = 'PHAS LEVEL ' + data.level + ' [' + data.levelText + ']';
    document.getElementById('advice').textContent    = data.advice;
    document.getElementById('statusText').textContent = data.status;
    document.getElementById('ipText').textContent     = data.ip;
    document.getElementById('lastUpdate').textContent = data.lastUpdateSec + ' s';
    document.getElementById('statusPanel').style.background = data.color;
    const tempHist = data.tempHistory || [], humHist = data.humHistory || [], levelHist = data.levelHistory || [];
    let thMin = 0, thMax = 100;
    const merged = tempHist.concat(humHist).filter(v => !isNaN(v) && v !== null);
    if (merged.length > 0) {
      thMin = Math.min(...merged) - 2; thMax = Math.max(...merged) + 2;
      if (thMax - thMin < 10) thMax = thMin + 10;
    }
    drawLineChart('thChart', [{data:tempHist,color:'#dc2626'},{data:humHist,color:'#2563eb'}], thMin, thMax);
    drawLineChart('phasChart', [{data:levelHist,color:'#7c3aed'}], 1, 4);
  } catch(err) {
    console.error('[PHAS Dashboard] Fetch error:', err);
    document.getElementById('errorBanner').style.display = 'block';
  }
}
fetchData();
setInterval(fetchData, 1000);
</script>
</body>
</html>)rawdash";

// ========================
// PHAS level enum
// ========================
enum PHASLevel {
  PHAS_1_SAFE    = 1,
  PHAS_2_CAUTION = 2,
  PHAS_3_WARNING = 3,
  PHAS_4_DANGER  = 4
};

// ========================
// Thresholds
// ========================
static const float TEMP_CAUTION = 28.0f;
static const float TEMP_WARNING = 31.0f;
static const float TEMP_DANGER  = 34.0f;
static const float HUM_CAUTION  = 70.0f;
static const float HUM_WARNING  = 80.0f;
static const float HUM_DANGER   = 90.0f;
static const float ACCEL_DELTA_CAUTION = 1.5f;
static const float ACCEL_DELTA_WARNING = 3.0f;
static const float ACCEL_DELTA_DANGER  = 5.0f;
static const float GYRO_CAUTION = 0.8f;
static const float GYRO_WARNING = 1.8f;
static const float GYRO_DANGER  = 3.0f;
static const int CAUTION_COUNT_TRIGGER = 2;
static const int WARNING_COUNT_TRIGGER = 3;
static const int DANGER_COUNT_TRIGGER  = 4;

// ========================
// History buffer
// ========================
static const int HISTORY_SIZE = 60;

// ========================
// Global state
// ========================
PHASLevel currentLevel = PHAS_1_SAFE;
int cautionCounter = 0, warningCounter = 0, dangerCounter = 0;
bool sht31Ready = false, mpuReady = false;
float latestTempC = NAN, latestHumidity = NAN;
float latestAccelMag = NAN, latestGyroMag = NAN;
float latestAx = NAN, latestAy = NAN, latestAz = NAN;
float latestGx = NAN, latestGy = NAN, latestGz = NAN;
String latestAdvice    = "Initializing...";
String latestLevelText = "UNKNOWN";
String latestStatus    = "Booting...";
String latestIP        = "192.168.4.1";
String networkMode     = "ap";
unsigned long lastUpdateMs = 0;
float tempHistory[HISTORY_SIZE];
float humHistory[HISTORY_SIZE];
int   levelHistory[HISTORY_SIZE];
int   historyCount = 0;

// ========================
// Utility functions
// ========================
float magnitude3(float x, float y, float z) { return sqrtf(x*x + y*y + z*z); }

const char* levelToString(PHASLevel level) {
  switch (level) {
    case PHAS_1_SAFE:    return "SAFE";
    case PHAS_2_CAUTION: return "CAUTION";
    case PHAS_3_WARNING: return "WARNING";
    case PHAS_4_DANGER:  return "DANGER";
    default:             return "UNKNOWN";
  }
}

const char* getAdvice(PHASLevel level) {
  switch (level) {
    case PHAS_1_SAFE:    return "Route looks good. Continue your walk as planned.";
    case PHAS_2_CAUTION: return "Slow your pace now. Drink water. Move toward the shaded side of the street.";
    case PHAS_3_WARNING: return "Stop walking. Find a shaded seat or building entrance immediately and sit for 5 minutes.";
    case PHAS_4_DANGER:  return "Stop now. Stay where you are. Help is being notified.";
    default:             return "Unknown state.";
  }
}

String levelColor(PHASLevel level) {
  switch (level) {
    case PHAS_1_SAFE:    return "#16a34a";
    case PHAS_2_CAUTION: return "#d97706";
    case PHAS_3_WARNING: return "#ea580c";
    case PHAS_4_DANGER:  return "#dc2626";
    default:             return "#6b7280";
  }
}

// ========================
// PHAS evaluation
// ========================
PHASLevel evaluateInstantLevel(float tempC, float humidity, float accelMag, float gyroMag) {
  float accelDelta = fabsf(accelMag - 9.81f);
  bool tempDanger  = tempC    >= TEMP_DANGER;
  bool tempWarn    = tempC    >= TEMP_WARNING;
  bool tempCaution = tempC    >= TEMP_CAUTION;
  bool humWarn     = humidity >= HUM_WARNING;
  bool humCaution  = humidity >= HUM_CAUTION;
  bool accDanger   = accelDelta >= ACCEL_DELTA_DANGER;
  bool accWarn     = accelDelta >= ACCEL_DELTA_WARNING;
  bool accCaution  = accelDelta >= ACCEL_DELTA_CAUTION;
  bool gyrDanger   = gyroMag >= GYRO_DANGER;
  bool gyrWarn     = gyroMag >= GYRO_WARNING;
  bool gyrCaution  = gyroMag >= GYRO_CAUTION;
  if (tempDanger || (tempWarn && humWarn && (accWarn || gyrWarn)) || (accDanger && gyrDanger))
    return PHAS_4_DANGER;
  if ((tempWarn && humCaution) || (tempCaution && humWarn) || accWarn || gyrWarn)
    return PHAS_3_WARNING;
  if (tempCaution || humCaution || accCaution || gyrCaution)
    return PHAS_2_CAUTION;
  return PHAS_1_SAFE;
}

PHASLevel smoothLevel(PHASLevel instantLevel) {
  switch (instantLevel) {
    case PHAS_4_DANGER:
      dangerCounter++; warningCounter = 0; cautionCounter = 0;
      if (dangerCounter >= DANGER_COUNT_TRIGGER) return PHAS_4_DANGER;
      break;
    case PHAS_3_WARNING:
      warningCounter++; dangerCounter = 0; cautionCounter = 0;
      if (warningCounter >= WARNING_COUNT_TRIGGER) return PHAS_3_WARNING;
      break;
    case PHAS_2_CAUTION:
      cautionCounter++; dangerCounter = 0; warningCounter = 0;
      if (cautionCounter >= CAUTION_COUNT_TRIGGER) return PHAS_2_CAUTION;
      break;
    default:
      dangerCounter = 0; warningCounter = 0; cautionCounter = 0;
      return PHAS_1_SAFE;
  }
  return currentLevel;
}

// ========================
// History ring buffer
// ========================
void pushHistory(float temp, float hum, int level) {
  if (historyCount < HISTORY_SIZE) {
    tempHistory[historyCount]  = temp;
    humHistory[historyCount]   = hum;
    levelHistory[historyCount] = level;
    historyCount++;
  } else {
    for (int i = 0; i < HISTORY_SIZE - 1; i++) {
      tempHistory[i]  = tempHistory[i+1];
      humHistory[i]   = humHistory[i+1];
      levelHistory[i] = levelHistory[i+1];
    }
    tempHistory[HISTORY_SIZE-1]  = temp;
    humHistory[HISTORY_SIZE-1]   = hum;
    levelHistory[HISTORY_SIZE-1] = level;
  }
}

// ========================
// I2C scan (debug)
// ========================
void scanI2C() {
  Serial.println("I2C scan start");
  bool foundAny = false;
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      foundAny = true;
      Serial.print("Found device at 0x");
      if (addr < 16) Serial.print("0");
      Serial.println(addr, HEX);
    }
  }
  if (!foundAny) Serial.println("No I2C device found");
  Serial.println("I2C scan done");
}

// ========================
// JSON helpers
// ========================
String arrayToJsonFloat(const float* arr, int count) {
  String out = "[";
  for (int i = 0; i < count; i++) { out += String(arr[i], 2); if (i < count-1) out += ","; }
  out += "]"; return out;
}
String arrayToJsonInt(const int* arr, int count) {
  String out = "[";
  for (int i = 0; i < count; i++) { out += String(arr[i]); if (i < count-1) out += ","; }
  out += "]"; return out;
}

// =========================================================================
// HTTP handlers
// =========================================================================
void setCORSHeaders() {
  server.sendHeader("Access-Control-Allow-Origin",  "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
}

void handleHealth() {
  String url  = "http://" + latestIP;
  String json = "{\"ok\":true,\"mode\":\"" + networkMode + "\",\"ip\":\"" + latestIP + "\",\"url\":\"" + url + "\"}";
  setCORSHeaders();
  server.send(200, "application/json", json);
}

void handleUserApp() {
  setCORSHeaders();
  server.send_P(200, "text/html; charset=utf-8", USER_APP_HTML);
}

void handleDashboard() {
  setCORSHeaders();
  server.send_P(200, "text/html; charset=utf-8", DASHBOARD_HTML);
}

void handleOptions() {
  setCORSHeaders();
  server.send(200, "text/plain", "OK");
}

void handleData() {
  String json = "{";
  json += "\"temp\":"        + String(isnan(latestTempC)    ? 0.0f : latestTempC,    2) + ",";
  json += "\"humidity\":"    + String(isnan(latestHumidity) ? 0.0f : latestHumidity, 2) + ",";
  json += "\"accelMag\":"    + String(latestAccelMag, 2) + ",";
  json += "\"gyroMag\":"     + String(latestGyroMag,  2) + ",";
  json += "\"ax\":"          + String(latestAx, 2) + ",";
  json += "\"ay\":"          + String(latestAy, 2) + ",";
  json += "\"az\":"          + String(latestAz, 2) + ",";
  json += "\"gx\":"          + String(latestGx, 2) + ",";
  json += "\"gy\":"          + String(latestGy, 2) + ",";
  json += "\"gz\":"          + String(latestGz, 2) + ",";
  json += "\"level\":"       + String((int)currentLevel) + ",";
  json += "\"levelText\":\"" + latestLevelText + "\",";
  json += "\"advice\":\""    + latestAdvice    + "\",";
  json += "\"status\":\""    + latestStatus    + "\",";
  json += "\"ip\":\""        + latestIP        + "\",";
  json += "\"color\":\""     + levelColor(currentLevel) + "\",";
  json += "\"lastUpdateSec\":" + String(lastUpdateMs / 1000) + ",";
  json += "\"tempHistory\":"   + arrayToJsonFloat(tempHistory,  historyCount) + ",";
  json += "\"humHistory\":"    + arrayToJsonFloat(humHistory,   historyCount) + ",";
  json += "\"levelHistory\":"  + arrayToJsonInt(levelHistory,   historyCount);
  json += "}";
  setCORSHeaders();
  server.send(200, "application/json", json);
}

// =========================================================================
// Network startup - AP-FIRST mode
// =========================================================================
void startWiFi() {
  networkMode  = "ap";
  latestStatus = "AP mode";

  WiFi.mode(WIFI_AP);
  WiFi.setSleep(false);
  delay(200);

  WiFi.softAP(AP_SSID, AP_PASS, 1, false, 4);
  WiFi.setTxPower(WIFI_POWER_19_5dBm);

  // Force static DHCP IP for iPhone compatibility
  tcpip_adapter_dhcps_stop(TCPIP_ADAPTER_IF_AP);
  tcpip_adapter_ip_info_t ip_info;
  IP4_ADDR(&ip_info.ip,      192, 168, 4, 1);
  IP4_ADDR(&ip_info.gw,      192, 168, 4, 1);
  IP4_ADDR(&ip_info.netmask, 255, 255, 255, 0);
  tcpip_adapter_set_ip_info(TCPIP_ADAPTER_IF_AP, &ip_info);
  tcpip_adapter_dhcps_start(TCPIP_ADAPTER_IF_AP);
  Serial.println("DHCP server started");

  latestIP = WiFi.softAPIP().toString();
  dnsServer.start(53, "*", WiFi.softAPIP());

  Serial.println("========================================");
  Serial.println("PHAS AP Mode Started");
  Serial.print("SSID: ");     Serial.println(AP_SSID);
  Serial.print("Password: "); Serial.println(AP_PASS);
  Serial.print("AP IP: ");    Serial.println(WiFi.softAPIP());
  Serial.print("Channel: ");  Serial.println(WiFi.channel());
  Serial.println("TX Power:  19.5 dBm");
  Serial.println("Open browser: http://192.168.4.1");
  Serial.println("========================================");
}

// =========================================================================
// Sensor update (called every 1000ms)
// =========================================================================
void updateSensorData() {
  if (!sht31Ready || !mpuReady) return;

  float tempC    = sht31.readTemperature();
  float humidity = sht31.readHumidity();
  if (isnan(tempC) || isnan(humidity)) { latestStatus = "SHT31 read failed"; return; }

  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);

  float accelMag = magnitude3(a.acceleration.x, a.acceleration.y, a.acceleration.z);
  float gyroMag  = magnitude3(g.gyro.x, g.gyro.y, g.gyro.z);

  currentLevel = smoothLevel(evaluateInstantLevel(tempC, humidity, accelMag, gyroMag));

  latestTempC    = tempC;
  latestHumidity = humidity;
  latestAccelMag = accelMag;
  latestGyroMag  = gyroMag;
  latestAx = a.acceleration.x; latestAy = a.acceleration.y; latestAz = a.acceleration.z;
  latestGx = g.gyro.x;         latestGy = g.gyro.y;         latestGz = g.gyro.z;
  latestLevelText = levelToString(currentLevel);
  latestAdvice    = getAdvice(currentLevel);
  latestStatus    = "Sensors OK";
  lastUpdateMs    = millis();

  pushHistory(latestTempC, latestHumidity, (int)currentLevel);

  Serial.printf("Temp: %.2f C | Hum: %.2f %% | Level: %d %s\n",
    latestTempC, latestHumidity, (int)currentLevel, latestLevelText.c_str());
}

// =========================================================================
// setup()
// =========================================================================
void setup() {
  Serial.begin(115200);
  delay(2000);

  for (int i = 0; i < HISTORY_SIZE; i++) {
    tempHistory[i] = 0.0f; humHistory[i] = 0.0f; levelHistory[i] = 1;
  }

  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  Wire.setClock(100000);
  delay(200);

  Serial.println("PHAS firmware start - AP-First mode");
  scanI2C();

  if (sht31.begin(0x44)) {
    sht31Ready = true;
    Serial.println("SHT31 OK");
  } else {
    Serial.println("SHT31 not found!");
    latestStatus = "SHT31 error";
  }

  if (mpu.begin(0x68, &Wire)) {
    mpuReady = true;
    Serial.println("MPU6050 OK");
    mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
    mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
  } else {
    Serial.println("MPU6050 not found!");
    latestStatus = "MPU6050 error";
  }

  startWiFi();

  server.on("/",          HTTP_GET,     handleUserApp);
  server.on("/simple",    HTTP_GET,     handleUserApp);
  server.on("/dashboard", HTTP_GET,     handleDashboard);
  server.on("/health",    HTTP_GET,     handleHealth);
  server.on("/data",      HTTP_GET,     handleData);
  server.on("/data",      HTTP_OPTIONS, handleOptions);
  server.on("/health",    HTTP_OPTIONS, handleOptions);

  server.onNotFound([]() {
    server.sendHeader("Location", "/", true);
    server.send(302, "text/plain", "");
  });

  server.begin();

  Serial.println("Web server ready:");
  Serial.println("  GET /           -> PHAS user app (new design)");
  Serial.println("  GET /simple     -> PHAS user app (alias)");
  Serial.println("  GET /dashboard  -> Engineering dashboard");
  Serial.println("  GET /data       -> JSON sensor telemetry");
  Serial.println("  GET /health     -> JSON health check");
}

// =========================================================================
// loop()
// =========================================================================
void loop() {
  dnsServer.processNextRequest();
  server.handleClient();

  static unsigned long lastRead = 0;
  if (millis() - lastRead >= 1000) {
    lastRead = millis();
    updateSensorData();
  }
}
