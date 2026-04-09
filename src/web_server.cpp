#include "web_server.h"
#include "config.h"
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <Updater.h>

// ─── Ring-buffer log ──────────────────────────────────────────────────────────
static char  _logBuf[LOG_ENTRIES][LOG_ENTRY_LEN];
static int   _logHead  = 0;   // index of oldest entry
static int   _logCount = 0;   // number of valid entries

void appLog(const char* msg) {
    // Format: "[XXXXs] msg"
    char entry[LOG_ENTRY_LEN];
    unsigned long sec = millis() / 1000UL;
    snprintf(entry, sizeof(entry), "[%lus] %s", sec, msg);

    int slot = (_logHead + _logCount) % LOG_ENTRIES;
    strlcpy(_logBuf[slot], entry, LOG_ENTRY_LEN);

    if (_logCount < LOG_ENTRIES) {
        _logCount++;
    } else {
        _logHead = (_logHead + 1) % LOG_ENTRIES;  // overwrite oldest
    }

    Serial.println(entry);
}

// ─── Embedded UI (stored in flash, not RAM) ───────────────────────────────────
static const char PAGE_HTML[] PROGMEM = R"=====(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Summon Button</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:system-ui,sans-serif;background:#1a1a2e;color:#ddd;min-height:100vh}
header{background:#16213e;padding:14px 20px;border-bottom:2px solid #0f3460}
header h1{font-size:1.3em;color:#e94560;letter-spacing:.02em}
nav{display:flex;background:#16213e;padding:0 20px;border-bottom:1px solid #0f3460}
.tab{padding:10px 18px;border:none;background:none;color:#777;cursor:pointer;border-bottom:3px solid transparent;font-size:.95em}
.tab.on{color:#e94560;border-color:#e94560}
main{padding:18px 20px;max-width:560px}
.card{background:#16213e;border-radius:8px;padding:14px;margin-bottom:14px}
.row{display:flex;justify-content:space-between;align-items:center;padding:7px 0;border-bottom:1px solid #0f3460}
.row:last-child{border:none}
.lbl{color:#888;font-size:.88em}
.val{font-weight:600}
.ok{color:#4ecca3}
.warn{color:#f5a623}
.err{color:#e94560}
.hidden{display:none}
legend{color:#aaa;font-size:.82em;text-transform:uppercase;letter-spacing:.06em;margin-bottom:10px}
label{display:block;color:#888;font-size:.85em;margin:10px 0 3px}
input[type=text],input[type=password]{width:100%;padding:7px 9px;background:#0f3460;border:1px solid #1e4080;border-radius:4px;color:#eee;font-size:.93em}
input[type=file]{width:100%;color:#aaa;font-size:.9em;margin-top:4px}
input:focus{outline:2px solid #e94560;outline-offset:-1px}
.chk-row{display:flex;align-items:center;gap:8px;cursor:pointer;margin:10px 0 0}
.chk-row input[type=checkbox]{width:16px;height:16px;accent-color:#e94560;cursor:pointer}
.chk-row span{color:#888;font-size:.88em}
.btn{margin-top:16px;padding:9px 22px;background:#e94560;color:#fff;border:none;border-radius:4px;cursor:pointer;font-size:.95em}
.btn:hover{background:#c73652}
.btn:disabled{background:#555;cursor:not-allowed}
.msg{margin-top:10px;font-size:.88em}
.msg.ok{color:#4ecca3}
.msg.err{color:#e94560}
.prog-wrap{background:#0f3460;border-radius:4px;height:10px;overflow:hidden;margin-bottom:6px}
.prog-bar{height:100%;width:0%;transition:width .25s;background:#4ecca3}
.prog-txt{font-size:.85em;color:#aaa;text-align:center}
#banner{position:fixed;bottom:0;left:0;right:0;background:#f5a623;color:#1a1a2e;padding:10px 20px;display:flex;justify-content:space-between;align-items:center;font-size:.9em;font-weight:600;z-index:100}
#banner.hidden{display:none}
#banner button{padding:5px 14px;background:#1a1a2e;color:#fff;border:none;border-radius:4px;cursor:pointer;font-size:.88em;font-weight:600}
</style>
</head>
<body>
<header><h1>&#x1F514; Summon Button</h1></header>
<nav>
  <button class="tab on" id="t-s" onclick="show('s')">Status</button>
  <button class="tab"    id="t-c" onclick="show('c')">Config</button>
  <button class="tab"    id="t-l" onclick="show('l')">Log</button>
  <button class="tab"    id="t-o" onclick="show('o')">OTA Update</button>
</nav>
<main>
<!-- ── Status panel ─────────────────────────────────── -->
<div id="p-s">
  <div class="card">
    <div class="row"><span class="lbl">WiFi</span><span class="val" id="wifi">&#x22EF;</span></div>
    <div class="row"><span class="lbl">IP Address</span><span class="val" id="ip">&#x22EF;</span></div>
    <div class="row"><span class="lbl">Signal (RSSI)</span><span class="val" id="rssi">&#x22EF;</span></div>
  </div>
  <div class="card">
    <div class="row"><span class="lbl">Pushover</span><span class="val" id="po">&#x22EF;</span></div>
    <div class="row"><span class="lbl">Healthchecks</span><span class="val" id="hc">&#x22EF;</span></div>
    <div class="row"><span class="lbl">Ack</span><span class="val" id="ack">&#x22EF;</span></div>
  </div>
  <div class="card">
    <div class="row"><span class="lbl">Button</span><span class="val" id="btn">&#x22EF;</span></div>
    <div class="row"><span class="lbl">LED</span><span class="val" id="led">&#x22EF;</span></div>
    <div class="row"><span class="lbl">App State</span><span class="val" id="ast">&#x22EF;</span></div>
    <div class="row"><span class="lbl">Uptime</span><span class="val" id="upt">&#x22EF;</span></div>
    <div class="row"><span class="lbl">Firmware</span><span class="val" id="ver">&#x22EF;</span></div>
  </div>
</div>
<!-- ── Config panel ─────────────────────────────────── -->
<div id="p-c" class="hidden">
  <div class="card">
    <fieldset style="border:none">
      <legend>Pushover</legend>
      <label>App Token</label>
      <input type="text"     id="pot" maxlength="35" autocomplete="off" spellcheck="false">
      <label>User Key</label>
      <input type="text"     id="puk" maxlength="35" autocomplete="off" spellcheck="false">
    </fieldset>
  </div>
  <div class="card">
    <fieldset style="border:none">
      <legend>Healthchecks</legend>
      <label>Ping URL</label>
      <input type="text" id="hcu" maxlength="128" autocomplete="off" spellcheck="false">
    </fieldset>
  </div>
  <div class="card">
    <fieldset style="border:none">
      <legend>WiFi</legend>
      <label>SSID</label>
      <input type="text"     id="sid" maxlength="64"  autocomplete="off" spellcheck="false">
      <label>Password <small style="color:#555">(blank = keep existing)</small></label>
      <input type="password" id="pwd" maxlength="64"  autocomplete="off">
    </fieldset>
  </div>
  <div class="card">
    <fieldset style="border:none">
      <legend>Advanced</legend>
      <label class="chk-row">
        <input type="checkbox" id="dbg">
        <span>Debug mode <small style="color:#555">&#8212; web interface stays on; uses more battery</small></span>
      </label>
    </fieldset>
  </div>
  <button class="btn" onclick="save()">Save &amp; Restart</button>
  <div id="cfg-msg" class="msg"></div>
  <div class="card" style="margin-top:18px;border:1px solid #e94560">
    <fieldset style="border:none">
      <legend style="color:#e94560">Danger Zone</legend>
      <p style="color:#888;font-size:.85em;line-height:1.5;margin-bottom:12px">Clears all saved settings and WiFi credentials. The device will restart into first-time setup mode.</p>
      <button class="btn" style="background:#3a0010" onclick="factoryReset()">Factory Reset</button>
      <div id="rst-msg" class="msg"></div>
    </fieldset>
  </div>
</div>
<!-- ── OTA panel ─────────────────────────────────────── -->
<div id="p-o" class="hidden">
  <div class="card">
    <p style="color:#888;font-size:.88em;line-height:1.5;margin-bottom:12px">
      Upload a compiled <strong style="color:#ddd">.bin</strong> firmware file.
      The device will restart automatically after a successful flash.<br>
      <span style="color:#f5a623">&#x26A0;</span>
      <small>Sleep timers are paused while this tab is open.</small>
    </p>
    <label>Firmware file (.bin)</label>
    <input type="file" id="fw-file" accept=".bin" onchange="fwChosen()">
    <button class="btn" id="fw-btn" onclick="uploadFw()" disabled>Upload &amp; Flash</button>
  </div>
  <div class="card hidden" id="prog-card">
    <div class="prog-wrap"><div class="prog-bar" id="prog-bar"></div></div>
    <div class="prog-txt" id="prog-txt">0%</div>
  </div>
  <div id="ota-msg" class="msg"></div>
</div>
</main>
<!-- ── Log panel ─────────────────────────────────────── -->
<div id="p-l" class="hidden">
  <div class="card" style="padding:10px">
    <pre id="log-pre" style="background:#0a0a1a;border-radius:4px;padding:10px;font-size:.76em;color:#4ecca3;height:360px;overflow-y:auto;margin:0;white-space:pre-wrap;word-break:break-all"></pre>
  </div>
</div>
<!-- ── Inactivity pause banner ──────────────────────── -->
<div id="banner" class="hidden">
  &#x23F8; Updates paused &mdash; no activity for 1 minute.
  <button onclick="resume()">Resume</button>
</div>
<script>
var cur='s';
var lastAct=Date.now();
var pollActive=true;
var kaTimer=null;
var logTimer=null;

// ── Inactivity tracking ──────────────────────────────
['click','keydown','touchstart'].forEach(function(e){
  document.addEventListener(e,function(){lastAct=Date.now();},{passive:true});
});

// ── Tab switching ────────────────────────────────────
function show(t){
  ['s','c','l','o'].forEach(function(id){
    document.getElementById('t-'+id).classList.toggle('on',id===t);
    document.getElementById('p-'+id).classList.toggle('hidden',id!==t);
  });
  if(t==='c'&&cur!=='c')load();
  if(t==='o'){startKA();}else{stopKA();}
  if(t==='l'){startLog();}else{stopLog();}
  cur=t;
}

// ── Log tab ──────────────────────────────────────────
function startLog(){fetchLog();logTimer=setInterval(fetchLog,2000);}
function stopLog(){if(logTimer){clearInterval(logTimer);logTimer=null;}}
function fetchLog(){
  fetch('/api/log')
    .then(function(r){return r.json();})
    .then(function(d){
      var pre=document.getElementById('log-pre');
      var atBottom=pre.scrollHeight-pre.scrollTop<=pre.clientHeight+4;
      pre.textContent=d.entries.join('\n');
      if(atBottom)pre.scrollTop=pre.scrollHeight;
    })
    .catch(function(){});
}

// ── Status polling ───────────────────────────────────
function sv(id,txt,cls){
  var e=document.getElementById(id);
  e.textContent=txt;
  e.className='val'+(cls?' '+cls:'');
}
function poll(){
  if(!pollActive)return;
  if(Date.now()-lastAct>60000){
    pollActive=false;
    document.getElementById('banner').classList.remove('hidden');
    return;
  }
  fetch('/api/status')
    .then(function(r){return r.json();})
    .then(function(d){
      var wc=d.wifi==='Connected';
      sv('wifi',d.wifi,wc?'ok':'err');
      sv('ip',d.ip);
      sv('rssi',d.rssi+' dBm',d.rssi>-70?'ok':d.rssi>-80?'warn':'err');
      sv('po',d.pushoverOk==='unconfigured'?'Not configured':d.pushoverOk===null?'Not yet sent':d.pushoverOk?'OK':'Last failed',d.pushoverOk==='unconfigured'?'err':d.pushoverOk===null?'':d.pushoverOk?'ok':'warn');
      sv('hc',d.watchdogOk===null?'Not yet pinged':d.watchdogOk?'OK':'Last failed',d.watchdogOk===null?'':d.watchdogOk?'ok':'warn');
      var ackTxt=d.ack==='pending'?'Waiting...':d.ack==='ok'?'Acknowledged':'None';
      var ackCls=d.ack==='pending'?'warn':d.ack==='ok'?'ok':'';
      sv('ack',ackTxt,ackCls);
      sv('btn',d.button?'PRESSED':'Released',d.button?'warn':'ok');
      sv('led',d.led);
      sv('ast',d.appState,d.appState==='Idle'||d.appState==='Acknowledged'?'ok':d.appState==='Timed Out'?'err':'warn');
      var u=d.uptimeSec;
      sv('upt',Math.floor(u/3600)+'h '+Math.floor(u%3600/60)+'m '+u%60+'s');
      sv('ver',d.version||'unknown');
    })
    .catch(function(){});
  setTimeout(poll,2000);
}
function resume(){
  document.getElementById('banner').classList.add('hidden');
  lastAct=Date.now();
  pollActive=true;
  poll();
}

// ── Config tab ───────────────────────────────────────
function load(){
  fetch('/api/config')
    .then(function(r){return r.json();})
    .then(function(d){
      document.getElementById('pot').value=d.poToken||'';
      document.getElementById('puk').value=d.poUser||'';
      document.getElementById('hcu').value=d.hcUrl||'';
      document.getElementById('sid').value=d.wifiSSID||'';
      document.getElementById('pwd').value='';
      document.getElementById('dbg').checked=!!d.debugMode;
    });
}
function save(){
  var pw=document.getElementById('pwd').value;
  var body={
    poToken:  document.getElementById('pot').value,
    poUser:   document.getElementById('puk').value,
    hcUrl:    document.getElementById('hcu').value,
    wifiSSID: document.getElementById('sid').value,
    debugMode:document.getElementById('dbg').checked
  };
  if(pw)body.wifiPass=pw;
  var m=document.getElementById('cfg-msg');
  m.className='msg';m.textContent='Saving\u2026';
  fetch('/api/config',{
    method:'POST',
    headers:{'Content-Type':'application/json'},
    body:JSON.stringify(body)
  })
    .then(function(r){return r.json();})
    .then(function(d){
      m.className=d.ok?'msg ok':'msg err';
      m.textContent=d.ok?'Saved \u2014 restarting in 3 s\u2026':'Error: '+(d.error||'unknown');
    })
    .catch(function(){m.className='msg err';m.textContent='Request failed';});
}

function factoryReset(){
  if(!confirm('This will erase all settings and WiFi credentials.\nThe device will restart into setup mode.\n\nContinue?'))return;
  var m=document.getElementById('rst-msg');
  m.className='msg';m.textContent='Resetting\u2026';
  fetch('/api/factory-reset',{method:'POST'})
    .then(function(r){return r.json();})
    .then(function(d){
      m.className=d.ok?'msg ok':'msg err';
      m.textContent=d.ok?'Done \u2014 device restarting into setup mode\u2026':'Error: '+(d.error||'unknown');
    })
    .catch(function(){m.className='msg err';m.textContent='Request failed';});
}

// ── OTA tab ──────────────────────────────────────────
// Ping keep-awake every 15 s so the device does not enter force-sleep.
function startKA(){ka();kaTimer=setInterval(ka,15000);}
function stopKA(){if(kaTimer){clearInterval(kaTimer);kaTimer=null;}}
function ka(){fetch('/api/ota/keepawake',{method:'POST'}).catch(function(){});}

function fwChosen(){
  var f=document.getElementById('fw-file').files[0];
  document.getElementById('fw-btn').disabled=!f;
}
function setOtaMsg(cls,txt){
  var e=document.getElementById('ota-msg');
  e.className=cls?'msg '+cls:'msg';
  e.textContent=txt;
}
function uploadFw(){
  var f=document.getElementById('fw-file').files[0];
  if(!f)return;
  var bar=document.getElementById('prog-bar');
  var txt=document.getElementById('prog-txt');
  document.getElementById('prog-card').classList.remove('hidden');
  document.getElementById('fw-btn').disabled=true;
  bar.style.width='0%';
  bar.style.background='#4ecca3';
  txt.textContent='0%';
  setOtaMsg('','Uploading\u2026');

  var xhr=new XMLHttpRequest();
  xhr.open('POST','/update');
  xhr.upload.onprogress=function(e){
    if(e.lengthComputable){
      var pct=Math.round(e.loaded/e.total*100);
      bar.style.width=pct+'%';
      txt.textContent=pct+'%';
      if(pct===100)setOtaMsg('','Flashing\u2026 do not power off');
    }
  };
  xhr.onload=function(){
    var ok=false;
    try{var d=JSON.parse(xhr.responseText);ok=d.ok;}catch(e){ok=xhr.status===200;}
    if(ok){
      bar.style.width='100%';
      setOtaMsg('ok','Flash complete \u2014 rebooting\u2026');
    }else{
      bar.style.background='#e94560';
      var err='unknown';
      try{err=JSON.parse(xhr.responseText).error||err;}catch(e){}
      setOtaMsg('err','Failed: '+err);
      document.getElementById('fw-btn').disabled=false;
    }
  };
  xhr.onerror=function(){
    bar.style.background='#e94560';
    setOtaMsg('err','Upload failed \u2014 connection lost');
    document.getElementById('fw-btn').disabled=false;
  };
  var fd=new FormData();
  fd.append('firmware',f,f.name);
  xhr.send(fd);
}

poll();
</script>
</body>
</html>)=====";

// ─── PROGMEM string constants ─────────────────────────────────────────────────
static const char CT_JSON[]  PROGMEM = "application/json";
static const char CT_HTML[]  PROGMEM = "text/html";

static const char R_OK[]     PROGMEM = "{\"ok\":true}";
static const char R_NOBODY[] PROGMEM = "{\"ok\":false,\"error\":\"No body\"}";
static const char R_EJSON[]  PROGMEM = "{\"ok\":false,\"error\":\"JSON parse error\"}";
static const char R_ESAVE[]  PROGMEM = "{\"ok\":false,\"error\":\"Save failed\"}";

// ─── SummonWebServer ──────────────────────────────────────────────────────────
SummonWebServer::SummonWebServer()
    : restartRequested(false), factoryResetRequested(false), otaKeepAwakeUntil(0), _server(80), _fsOk(false)
{
    memset(&status, 0, sizeof(status));
    memset(&config, 0, sizeof(config));
    strlcpy(status.appState, "Idle", sizeof(status.appState));
    strlcpy(status.led,      "Off",  sizeof(status.led));
}

// ─── Config persistence ───────────────────────────────────────────────────────
static void applyDefaults(RuntimeConfig& cfg) {
    // No compile-time credential defaults — everything is configured via the web UI.
    cfg.pushoverAppToken[0] = '\0';
    cfg.pushoverUserKey[0]  = '\0';
    cfg.watchdogUrl[0]      = '\0';
    cfg.wifiSSID[0]         = '\0';
    cfg.wifiPassword[0]     = '\0';
    cfg.debugMode           = false;
}

bool SummonWebServer::loadConfig() {
    _fsOk = LittleFS.begin();
    if (!_fsOk) {
        appLog("[Config] LittleFS mount FAILED — using defaults");
        applyDefaults(config);
        return false;
    }
    appLog("[Config] LittleFS mounted OK");

    if (!LittleFS.exists("/config.json")) {
        appLog("[Config] No config.json — using defaults");
        applyDefaults(config);
        return true;
    }

    File f = LittleFS.open("/config.json", "r");
    if (!f) {
        appLog("[Config] Could not open config.json — using defaults");
        applyDefaults(config);
        return true;
    }

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();

    if (err) {
        char msg[64];
        snprintf(msg, sizeof(msg), "[Config] JSON parse error: %s — using defaults", err.c_str());
        appLog(msg);
        applyDefaults(config);
        return true;
    }

    strlcpy(config.pushoverAppToken, doc["poToken"]  | "", sizeof(config.pushoverAppToken));
    strlcpy(config.pushoverUserKey,  doc["poUser"]   | "", sizeof(config.pushoverUserKey));
    strlcpy(config.watchdogUrl,      doc["hcUrl"]    | "", sizeof(config.watchdogUrl));
    strlcpy(config.wifiSSID,         doc["wifiSSID"] | "", sizeof(config.wifiSSID));
    strlcpy(config.wifiPassword,     doc["wifiPass"] | "", sizeof(config.wifiPassword));
    config.debugMode = doc["debugMode"] | false;

    char msg[64];
    snprintf(msg, sizeof(msg), "[Config] Loaded OK (debugMode=%s, token=%s)",
             config.debugMode ? "on" : "off",
             config.pushoverAppToken[0] ? "set" : "empty");
    appLog(msg);
    return true;
}

bool SummonWebServer::saveConfig() {
    if (!_fsOk) return false;
    File f = LittleFS.open("/config.json", "w");
    if (!f) return false;

    JsonDocument doc;
    doc["poToken"]   = config.pushoverAppToken;
    doc["poUser"]    = config.pushoverUserKey;
    doc["hcUrl"]     = config.watchdogUrl;
    doc["wifiSSID"]  = config.wifiSSID;
    doc["wifiPass"]  = config.wifiPassword;
    doc["debugMode"] = config.debugMode;

    bool ok = (serializeJson(doc, f) > 0);
    f.close();
    return ok;
}

// ─── Server setup ─────────────────────────────────────────────────────────────
void SummonWebServer::begin() {
    _server.on("/",                   HTTP_GET,  [this]{ handleRoot(); });
    _server.on("/api/status",         HTTP_GET,  [this]{ handleApiStatus(); });
    _server.on("/api/log",            HTTP_GET,  [this]{ handleApiLog(); });
    _server.on("/api/config",         HTTP_GET,  [this]{ handleApiConfigGet(); });
    _server.on("/api/config",         HTTP_POST, [this]{ handleApiConfigPost(); });
    _server.on("/api/factory-reset",  HTTP_POST, [this]{ handleApiFactoryReset(); });
    _server.on("/api/ota/keepawake",  HTTP_POST, [this]{ handleOtaKeepAwake(); });
    _server.on("/update",             HTTP_POST,
        [this]{ handleUpdate(); },
        [this]{ handleUpdateUpload(); }
    );
    _server.begin();
}

void SummonWebServer::handle() {
    _server.handleClient();
}

// ─── Route handlers ───────────────────────────────────────────────────────────
void SummonWebServer::handleRoot() {
    _server.send_P(200, CT_HTML, PAGE_HTML);
}

void SummonWebServer::handleApiStatus() {
    // pushover: "unconfigured" | null (not yet sent) | true | false
    char poBuf[15], hcBuf[6];
    if (!status.pushoverConfigured)
        strlcpy(poBuf, "\"unconfigured\"", sizeof(poBuf));
    else if (status.pushoverEverSent)
        strlcpy(poBuf, status.pushoverLastOk ? "true" : "false", sizeof(poBuf));
    else
        strlcpy(poBuf, "null", sizeof(poBuf));

    if (status.watchdogEverPinged)
        strlcpy(hcBuf, status.watchdogLastOk ? "true" : "false", sizeof(hcBuf));
    else
        strlcpy(hcBuf, "null", sizeof(hcBuf));

    // ack: "pending" | "ok" | "none"
    const char* ackStr = status.ackPending  ? "pending"
                       : status.ackReceived ? "ok"
                       : "none";

    char buf[420];
    snprintf(buf, sizeof(buf),
        "{\"wifi\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,"
        "\"appState\":\"%s\",\"led\":\"%s\","
        "\"button\":%s,\"pushoverOk\":%s,\"watchdogOk\":%s,"
        "\"ack\":\"%s\",\"version\":\"%s\",\"uptimeSec\":%lu}",
        status.wifiConnected ? "Connected" : "Disconnected",
        status.ipAddr,
        status.rssi,
        status.appState,
        status.led,
        status.buttonDown ? "true" : "false",
        poBuf,
        hcBuf,
        ackStr,
        status.version,
        status.uptimeSec
    );
    _server.sendHeader(F("Cache-Control"), F("no-cache"));
    _server.send(200, "application/json", buf);
}

void SummonWebServer::handleApiLog() {
    // Build {"entries":["oldest",...,"newest"]} in chronological order.
    String json = "{\"entries\":[";
    for (int i = 0; i < _logCount; i++) {
        int slot = (_logHead + i) % LOG_ENTRIES;
        if (i > 0) json += ',';
        json += '"';
        // JSON-escape: only " and \ need escaping in our log messages
        for (const char* p = _logBuf[slot]; *p; p++) {
            if (*p == '"' || *p == '\\') json += '\\';
            json += *p;
        }
        json += '"';
    }
    json += "]}";
    _server.sendHeader(F("Cache-Control"), F("no-cache"));
    _server.send(200, "application/json", json);
}

void SummonWebServer::handleApiConfigGet() {
    char buf[420];
    JsonDocument doc;
    doc["poToken"]   = config.pushoverAppToken;
    doc["poUser"]    = config.pushoverUserKey;
    doc["hcUrl"]     = config.watchdogUrl;
    doc["wifiSSID"]  = config.wifiSSID;
    doc["debugMode"] = config.debugMode;
    serializeJson(doc, buf, sizeof(buf));
    _server.sendHeader(F("Cache-Control"), F("no-cache"));
    _server.send(200, "application/json", buf);
}

void SummonWebServer::handleApiConfigPost() {
    if (!_server.hasArg("plain")) {
        _server.send_P(400, CT_JSON, R_NOBODY);
        return;
    }

    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain"))) {
        _server.send_P(400, CT_JSON, R_EJSON);
        return;
    }

    if (doc["poToken"].is<const char*>())
        strlcpy(config.pushoverAppToken, doc["poToken"],  sizeof(config.pushoverAppToken));
    if (doc["poUser"].is<const char*>())
        strlcpy(config.pushoverUserKey,  doc["poUser"],   sizeof(config.pushoverUserKey));
    if (doc["hcUrl"].is<const char*>())
        strlcpy(config.watchdogUrl,      doc["hcUrl"],    sizeof(config.watchdogUrl));
    if (doc["wifiSSID"].is<const char*>())
        strlcpy(config.wifiSSID,         doc["wifiSSID"], sizeof(config.wifiSSID));
    if (doc["wifiPass"].is<const char*>()) {
        const char* pw = doc["wifiPass"];
        if (pw && pw[0] != '\0')
            strlcpy(config.wifiPassword, pw, sizeof(config.wifiPassword));
    }
    if (doc["debugMode"].is<bool>())
        config.debugMode = doc["debugMode"].as<bool>();

    if (!saveConfig()) {
        _server.send_P(500, CT_JSON, R_ESAVE);
        return;
    }

    _server.send_P(200, CT_JSON, R_OK);
    restartRequested = true;
}

// ─── OTA keep-awake ───────────────────────────────────────────────────────────
void SummonWebServer::handleApiFactoryReset() {
    // Delete saved config from LittleFS — WiFi credentials are cleared in main.cpp
    // before the actual restart so the device re-enters AP setup mode on next boot.
    if (_fsOk && LittleFS.exists("/config.json")) {
        LittleFS.remove("/config.json");
    }
    applyDefaults(config);
    _server.send_P(200, CT_JSON, R_OK);
    factoryResetRequested = true;
}

void SummonWebServer::handleOtaKeepAwake() {
    // Extend the window by 30 s each time the OTA tab pings us.
    otaKeepAwakeUntil = millis() + 30000UL;
    _server.send_P(200, CT_JSON, R_OK);
}

// ─── OTA firmware upload ──────────────────────────────────────────────────────
void SummonWebServer::handleUpdateUpload() {
    HTTPUpload& upload = _server.upload();

    if (upload.status == UPLOAD_FILE_START) {
        Serial.print("[OTA] Receiving: ");
        Serial.println(upload.filename);
        // Use actual free sketch space so the OTA stays within the firmware
        // partition and does not overwrite the LittleFS area.
        if (!Update.begin(ESP.getFreeSketchSpace())) {
            Update.printError(Serial);
        }

    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
            Update.printError(Serial);
        }

    } else if (upload.status == UPLOAD_FILE_END) {
        if (Update.end(true)) {
            Serial.printf("[OTA] Done: %u bytes\n", upload.totalSize);
        } else {
            Update.printError(Serial);
        }

    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        Update.end(false);
        Serial.println("[OTA] Upload aborted");
    }
}

void SummonWebServer::handleUpdate() {
    if (Update.hasError()) {
        // Build error response into a fixed stack buffer — no heap.
        char buf[80];
        snprintf(buf, sizeof(buf),
                 "{\"ok\":false,\"error\":\"Update error %d\"}",
                 static_cast<int>(Update.getError()));
        _server.send(200, "application/json", buf);
    } else {
        _server.send_P(200, CT_JSON, R_OK);
        // Restart after the response has been flushed (handled in main loop).
        restartRequested = true;
    }
}
