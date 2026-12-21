#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <Preferences.h>
#include <SD_MMC.h>
#include <ArduinoJson.h>
#include "Audio.h"
#include "AC101.h"
#include "jsqr_gz.h"

#include <vector>
#include <algorithm>

// ==================== PINS (ESP32-Audio-Kit V2.2 AC101) ====================
#define I2C_SDA       33
#define I2C_SCL       32

// PN532 I2C: SDA = GPIO 13 (MTCK on JTAG header, Switch 4 ON), SCL = GPIO 22
#define PN532_SDA     13
#define PN532_SCL     22

#define I2S_BCLK      27
#define I2S_LRC       26
#define I2S_DOUT      25
#define PA_EN_PIN     21
#define HP_DETECT_PIN 39  // Active LOW when headphones are plugged in

// Onboard buttons (active LOW)
#define BTN_PREV      36  // KEY1
#define BTN_PLAY      19  // KEY3
#define BTN_NEXT      23  // KEY4
#define BTN_VOLDN     18  // KEY5
#define BTN_VOLUP      5  // KEY6

// ==================== GLOBALS ====================
AC101 codec;
Audio audio;
WebServer server(80);
DNSServer dnsServer;
Preferences prefs;

// ==================== DIRECT PN532 I2C (40kHz) ====================
#define PN532_I2C_ADDR 0x24

bool pn532WriteCmd(const uint8_t *cmd, uint8_t len) {
  uint8_t frame[32];
  uint8_t idx = 0;
  frame[idx++] = 0x00;
  frame[idx++] = 0x00;
  frame[idx++] = 0xFF;
  uint8_t l = len + 1;
  frame[idx++] = l;
  frame[idx++] = (uint8_t)(~l + 1);
  frame[idx++] = 0xD4;
  uint8_t sum = 0xD4;
  for (uint8_t i = 0; i < len; i++) {
    frame[idx++] = cmd[i];
    sum += cmd[i];
  }
  frame[idx++] = (uint8_t)(~sum + 1);
  frame[idx++] = 0x00;

  Wire.beginTransmission(PN532_I2C_ADDR);
  Wire.write(frame, idx);
  if (Wire.endTransmission() != 0) return false;

  for (int t = 0; t < 20; t++) {
    delay(5);
    Wire.requestFrom((uint8_t)PN532_I2C_ADDR, (uint8_t)7);
    if (Wire.available() && Wire.read() == 0x01) {
      while (Wire.available()) Wire.read();
      return true;
    }
    while (Wire.available()) Wire.read();
  }
  return false;
}

int pn532ReadResp(uint8_t *buf, uint8_t maxLen, uint16_t timeoutMs = 80) {
  unsigned long start = millis();
  while (millis() - start < timeoutMs) {
    Wire.requestFrom((uint8_t)PN532_I2C_ADDR, (uint8_t)(maxLen + 9));
    if (Wire.available() && Wire.read() == 0x01) {
      uint8_t raw[40];
      int n = 0;
      while (Wire.available() && n < 40) raw[n++] = Wire.read();
      for (int i = 0; i + 5 < n; i++) {
        if (raw[i] == 0x00 && raw[i + 1] == 0xFF) {
          uint8_t plen = raw[i + 2];
          if (plen < 2 || i + 5 + plen > n) return -1;
          uint8_t dataLen = plen - 2;
          if (dataLen > maxLen) dataLen = maxLen;
          for (uint8_t j = 0; j < dataLen; j++) {
            buf[j] = raw[i + 7 + j];
          }
          return dataLen;
        }
      }
      return -1;
    }
    while (Wire.available()) Wire.read();
    delay(5);
  }
  return -1;
}

bool pn532InitDirect() {
  Wire.setTimeOut(100);
  uint8_t sam[] = {0x14, 0x01, 0x14, 0x01};
  for (int attempt = 0; attempt < 5; attempt++) {
    pn532WriteCmd(sam, sizeof(sam));
    uint8_t resp[8];
    pn532ReadResp(resp, sizeof(resp), 120);
    uint8_t cmdVer = 0x02;
    if (pn532WriteCmd(&cmdVer, 1)) {
      int len = pn532ReadResp(resp, sizeof(resp), 120);
      if (len >= 4) {
        Serial.printf("[PN532] OK (I2C) - Chip PN5%02X v%d.%d\n", resp[0], resp[1], resp[2]);
        // Set passive activation retries to 2 (~30ms) so InListPassiveTarget never hangs when no tag is present
        uint8_t rfCfg[] = {0x32, 0x05, 0xFF, 0x01, 0x02};
        if (pn532WriteCmd(rfCfg, sizeof(rfCfg))) {
          pn532ReadResp(resp, sizeof(resp), 100);
        }
        return true;
      }
    }
    delay(50);
  }
  return false;
}

bool pn532ReadUid(uint8_t *uid, uint8_t *uidLen) {
  uint8_t cmd[] = {0x4A, 0x01, 0x00};
  if (!pn532WriteCmd(cmd, sizeof(cmd))) return false;
  uint8_t resp[20];
  int len = pn532ReadResp(resp, sizeof(resp), 90);
  if (len >= 6 && resp[0] >= 1) {
    uint8_t ulen = resp[5];
    if (ulen > 7) ulen = 7;
    if (len >= 6 + ulen) {
      memcpy(uid, &resp[6], ulen);
      *uidLen = ulen;
      return true;
    }
  }
  return false;
}

bool ac101Ok = false;
bool sdOk = false;
bool pn532Ok = false;

int volume = 12; // 0..21
bool isPaused = false;
bool stopOnRemove = false;

String lastTagUid = "";
String activeTagUid = "";
bool tagCurrentlyPresent = false;
bool storyFinishedOnTag = false;
unsigned long lastTagSeenMs = 0;

portMUX_TYPE nfcMux = portMUX_INITIALIZER_UNLOCKED;
String nfcSharedUid = "";
volatile bool nfcSharedPresent = false;
volatile bool nfcSharedEvent = false;

struct TonieEntry {
  String uid;
  String name;
  String type;   // "folder", "file", "url"
  String target; // SD path or HTTP URL
  int lastIdx = 0;
  uint32_t lastPos = 0;
};

std::vector<TonieEntry> tonies;
std::vector<String> playlist;
int playlistIdx = 0;
String playlistName = "";
String currentTrackName = "Aucune lecture";
String lastAudioInfo = "";

// ==================== HELPERS ====================
bool isAudioFile(const String &name) {
  String lower = name;
  lower.toLowerCase();
  return lower.endsWith(".mp3") || lower.endsWith(".wav") ||
         lower.endsWith(".aac") || lower.endsWith(".flac") ||
         lower.endsWith(".ogg") || lower.endsWith(".m4a");
}

void saveTonies() {
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  for (const auto &t : tonies) {
    JsonObject obj = arr.add<JsonObject>();
    obj["uid"] = t.uid;
    obj["name"] = t.name;
    obj["type"] = t.type;
    obj["target"] = t.target;
    obj["lastIdx"] = t.lastIdx;
    obj["lastPos"] = t.lastPos;
  }
  String out;
  serializeJson(doc, out);
  prefs.putString("tonies", out);
  if (sdOk) {
    File f = SD_MMC.open("/tonies.json", FILE_WRITE);
    if (f) {
      f.print(out);
      f.close();
    }
  }
}

void loadTonies() {
  String raw = "";
  if (sdOk && SD_MMC.exists("/tonies.json")) {
    File f = SD_MMC.open("/tonies.json", FILE_READ);
    if (f) {
      raw = f.readString();
      f.close();
    }
  }
  if (raw.isEmpty()) {
    raw = prefs.getString("tonies", "[]");
  }
  JsonDocument doc;
  if (deserializeJson(doc, raw) == DeserializationError::Ok && doc.is<JsonArray>()) {
    tonies.clear();
    for (JsonObject obj : doc.as<JsonArray>()) {
      TonieEntry t;
      t.uid = obj["uid"] | "";
      t.name = obj["name"] | "";
      t.type = obj["type"] | "folder";
      t.target = obj["target"] | "/";
      t.lastIdx = obj["lastIdx"] | 0;
      t.lastPos = obj["lastPos"] | 0u;
      if (!t.uid.isEmpty()) tonies.push_back(t);
    }
  }
}

void updateTonieProgress(const String &uid, int idx, uint32_t pos) {
  for (auto &t : tonies) {
    if (t.uid == uid) {
      if (t.lastIdx != idx || t.lastPos != pos) {
        t.lastIdx = idx;
        t.lastPos = pos;
        saveTonies();
      }
      break;
    }
  }
}

void playTrackAt(int idx, uint32_t resumePos = 0) {
  if (playlist.empty()) return;
  if (idx < 0) idx = (int)playlist.size() - 1;
  if (idx >= (int)playlist.size()) idx = 0;
  playlistIdx = idx;
  String path = playlist[playlistIdx];
  currentTrackName = path;
  isPaused = false;
  Serial.printf("[Audio] Lecture (%d/%d) pos=%u: %s\n", playlistIdx + 1, (int)playlist.size(), resumePos, path.c_str());
  audio.connecttoFS(SD_MMC, path.c_str(), resumePos);
  if (!activeTagUid.isEmpty()) {
    updateTonieProgress(activeTagUid, playlistIdx, resumePos);
  }
}

void playTonie(const TonieEntry &t) {
  activeTagUid = t.uid;
  playlist.clear();
  playlistIdx = 0;
  isPaused = false;

  if (t.type == "url") {
    currentTrackName = t.name + " (Webradio)";
    Serial.printf("[Audio] Webradio: %s\n", t.target.c_str());
    audio.connecttohost(t.target.c_str());
    return;
  }

  if (!sdOk) {
    currentTrackName = "Erreur: pas de carte SD";
    return;
  }

  if (t.type == "file") {
    playlist.push_back(t.target);
    playTrackAt(0, t.lastPos);
    return;
  }

  // Folder mode
  File dir = SD_MMC.open(t.target);
  if (!dir || !dir.isDirectory()) {
    currentTrackName = "Dossier introuvable: " + t.target;
    return;
  }
  File file = dir.openNextFile();
  while (file) {
    if (!file.isDirectory()) {
      String fname = String(file.name());
      if (!fname.startsWith(".") && isAudioFile(fname)) {
        String fullPath = t.target;
        if (!fullPath.endsWith("/")) fullPath += "/";
        // Handle ESP32 Arduino 2.x file.name() returning full or relative path
        if (fname.startsWith("/")) {
          fullPath = fname;
        } else {
          fullPath += fname;
        }
        playlist.push_back(fullPath);
      }
    }
    file = dir.openNextFile();
  }
  dir.close();

  std::sort(playlist.begin(), playlist.end());
  if (playlist.empty()) {
    currentTrackName = "Dossier vide: " + t.target;
    return;
  }
  int startIdx = (t.lastIdx >= 0 && t.lastIdx < (int)playlist.size()) ? t.lastIdx : 0;
  playTrackAt(startIdx, t.lastPos);
}

void triggerTagUid(const String &uid) {
  lastTagUid = uid;
  if (storyFinishedOnTag && activeTagUid.equalsIgnoreCase(uid)) {
    return; // Wait until tag is removed and placed back (or restart pressed)
  }
  for (const auto &t : tonies) {
    if (t.uid.equalsIgnoreCase(uid)) {
      if (activeTagUid != t.uid || !audio.isRunning()) {
        storyFinishedOnTag = false;
        playTonie(t);
      }
      return;
    }
  }
  Serial.printf("[NFC] Tag inconnu: %s (associez-le dans l'interface Web)\n", uid.c_str());
}

void setVolumeLevel(int newVol) {
  volume = constrain(newVol, 0, 21);
  audio.setVolume(volume);
  prefs.putInt("vol", volume);
}

// ==================== AUDIO CALLBACKS ====================
void audio_info(const char *info) {
  Serial.printf("[AudioInfo] %s\n", info);
  lastAudioInfo = String(info);
}

void audio_eof_mp3(const char *info) {
  Serial.printf("[Audio] Fin de piste: %s\n", info);
  if (!playlist.empty()) {
    if (playlistIdx + 1 < (int)playlist.size()) {
      playTrackAt(playlistIdx + 1, 0);
    } else {
      // Fin du dossier : s'arrête et attend qu'on retire/repose la figurine ou qu'on appuie sur Recommencer
      storyFinishedOnTag = true;
      currentTrackName = "Fin de l'histoire";
      updateTonieProgress(activeTagUid, 0, 0);
    }
  }
}

// ==================== WEB UI HTML ====================
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="fr">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>Toniebox DIY</title>
  <style>
    :root { --bg:#0f172a; --card:#1e293b; --accent:#38bdf8; --text:#f8fafc; --muted:#94a3b8; --danger:#ef4444; --ok:#22c55e; }
    body { font-family: -apple-system, BlinkMacSystemFont, sans-serif; background: var(--bg); color: var(--text); margin: 0; padding: 16px; }
    .wrap { max-width: 720px; margin: 0 auto; }
    h1 { font-size: 1.5rem; margin: 0 0 12px; display: flex; align-items: center; gap: 8px; }
    .card { background: var(--card); border-radius: 12px; padding: 16px; margin-bottom: 16px; box-shadow: 0 4px 12px rgba(0,0,0,.3); }
    .card h2 { margin: 0 0 12px; font-size: 1.1rem; color: var(--accent); }
    .badges { display: flex; flex-wrap: wrap; gap: 8px; margin-bottom: 12px; font-size: .85rem; }
    .badge { padding: 4px 10px; border-radius: 999px; background: #334155; }
    .badge.ok { background: rgba(34,197,94,.2); color: #86efac; }
    .badge.err { background: rgba(239,68,68,.2); color: #fca5a5; }
    .controls { display: flex; gap: 8px; flex-wrap: wrap; align-items: center; margin-top: 10px; }
    button { background: var(--accent); color: #0f172a; border: none; padding: 10px 14px; border-radius: 8px; font-weight: 600; cursor: pointer; }
    button.sec { background: #334155; color: var(--text); }
    button.del { background: var(--danger); color: #fff; padding: 6px 10px; font-size: .85rem; }
    input, select { width: 100%; box-sizing: border-box; padding: 10px; border-radius: 8px; border: 1px solid #475569; background: #0f172a; color: var(--text); margin-bottom: 10px; }
    label { display: block; font-size: .85rem; color: var(--muted); margin-bottom: 4px; }
    .row { display: flex; gap: 8px; align-items: center; }
    .tonie-item { display: flex; justify-content: space-between; align-items: center; padding: 10px; border-bottom: 1px solid #334155; gap: 8px; }
    .tonie-item:last-child { border-bottom: none; }
    .small { font-size: .8rem; color: var(--muted); }
  </style>
</head>
<body>
<div class="wrap">
  <h1>🎵 Ma Toniebox DIY</h1>
  <div class="small" style="margin:-6px 0 12px;color:#fde047;">💡 Si les boutons pour choisir un fichier ou une image ne réagissent pas, ouvrez <strong>http://192.168.4.1</strong> directement dans <strong>Safari</strong> ou <strong>Chrome</strong> (et non dans la fenêtre Wi-Fi automatique).</div>

  <div class="card">
    <div class="badges" id="badges"></div>
    <div><strong>Lecture :</strong> <span id="track">-</span></div>
    <div class="small" style="margin-top:4px;">Dernier tag scanné : <code id="lastTag">Aucun</code></div>
    <div class="controls">
      <button class="sec" onclick="cmd('prev')">⏮ Précédent</button>
      <button onclick="cmd('playpause')">⏯ Play / Pause</button>
      <button class="sec" onclick="cmd('next')">⏭ Suivant</button>
      <button class="sec" onclick="cmd('stop')">⏹ Stop</button>
      <button class="sec" onclick="cmd('restart')">⏮️ Recommencer à 0</button>
      <button class="sec" onclick="fetch('/api/beep').then(()=>refresh())">🔊 Bip Test</button>
    </div>
    <div style="margin-top:12px;">
      <label>Volume : <span id="volVal">12</span> / 21</label>
      <input type="range" id="vol" min="0" max="21" value="12" oninput="setVol(this.value)">
    </div>
  </div>

  <div class="card">
    <h2>➕ Associer une figurine / tag NFC</h2>
    <label>UID du Tag (posez le tag sur le PN532 pour remplir auto)</label>
    <div class="row">
      <input id="tUid" placeholder="Ex: 04A1B2C3">
      <button class="sec" style="margin-bottom:10px; white-space:nowrap;" onclick="useLastTag()">Utiliser dernier</button>
    </div>
    <label>Nom de la figurine</label>
    <input id="tName" placeholder="Ex: Le Petit Prince">
    <label>Type de média</label>
    <select id="tType" onchange="toggleType()">
      <option value="folder">Dossier sur carte SD</option>
      <option value="file">Fichier unique sur carte SD</option>
      <option value="url">Webradio / URL MP3</option>
    </select>
    <div id="folderPickWrap">
      <label>📁 Explorateur carte SD (cliquez pour ouvrir un dossier ou choisir un fichier)</label>
      <div class="row" style="margin-bottom:8px;">
        <button class="sec" onclick="goUp()">⬅️ Retour</button>
        <code id="curDir" style="flex:1;padding:6px 8px;background:#0f172a;border-radius:6px;">/</code>
        <button class="sec" onclick="pickCurFolder()">✅ Choisir ce dossier</button>
      </div>
      <div id="sdBrowser" style="max-height:220px;overflow-y:auto;background:#0f172a;border:1px solid #475569;border-radius:8px;padding:6px;margin-bottom:10px;">Chargement...</div>
    </div>
    <label>Chemin SD ou URL</label>
    <input id="tTarget" placeholder="/histoires/petit_prince">
    <div class="small" style="margin:-6px 0 10px;">ℹ️ Pour une URL : lien direct MP3 / Webradio uniquement (les liens YouTube ne sont pas pris en charge par l'ESP32 ; convertissez en MP3 et envoyez-le ci-dessous).</div>
    <button onclick="saveTonie()">💾 Enregistrer la figurine</button>
  </div>

  <div class="card">
    <h2>📤 Envoyer des fichiers audio (depuis le téléphone)</h2>
    <label>Dossier de destination sur la carte SD</label>
    <input id="upDir" value="/musique" placeholder="/petit_prince">
    <label>Choisir un ou plusieurs fichiers (.mp3, .wav, .aac, .m4a...)</label>
    <input type="file" id="upFiles" multiple accept="audio/*,.mp3,.wav,.aac,.flac,.ogg,.m4a">
    <button onclick="uploadFiles()">⬆️ Envoyer sur la carte SD</button>
    <div class="small" id="upStatus" style="margin-top:8px;"></div>
  </div>

  <div class="card">
    <h2>🧸 Figurines enregistrées</h2>
    <div id="toniesList">Chargement...</div>
  </div>

  <div class="card">
    <h2>⚙️ Paramètres & Wi-Fi</h2>
    <label><input type="checkbox" id="stopOnRemove" style="width:auto;margin-right:6px;" onchange="saveSettings()"> Stopper la lecture quand on retire la figurine</label>
    <hr style="border-color:#334155;margin:12px 0;">
    <label>📷 Choisir une image de QR Code Wi-Fi (capture d'écran ou photo)</label>
    <input type="file" id="wifiQrFile" accept="image/*" onchange="scanQrImage(this)">
    <div class="small" id="qrStatus" style="margin:-6px 0 10px;"></div>
    <label>Ou coller un texte QR Wi-Fi (WIFI:T:WPA;S:MaBox;P:MotDePasse;;)</label>
    <input id="wifiQr" placeholder="Coller ici le texte d'un QR Code Wi-Fi" oninput="parseWifiQr(this.value)">
    <label>Nom du Wi-Fi (SSID)</label>
    <input id="wifiSsid" placeholder="Votre Wi-Fi">
    <label>Mot de passe Wi-Fi</label>
    <input id="wifiPass" type="password" placeholder="Mot de passe">
    <button class="sec" onclick="saveWifi()">📡 Enregistrer Wi-Fi et redémarrer</button>
    <div class="small" style="margin-top:10px;">Accès local : <code id="ipInfo">-</code></div>
  </div>
</div>

<script src="/jsqr.js" defer></script>
<script>
let currentSdDir = '/';
function toggleType() {
  const t = document.getElementById('tType').value;
  document.getElementById('folderPickWrap').style.display = (t === 'folder' || t === 'file') ? 'block' : 'none';
}
async function browseSd(dir) {
  currentSdDir = dir || '/';
  document.getElementById('curDir').innerText = currentSdDir;
  const r = await fetch('/api/ls?dir=' + encodeURIComponent(currentSdDir));
  const d = await r.json();
  const box = document.getElementById('sdBrowser');
  if (!d.items || !d.items.length) {
    box.innerHTML = '<div class="small" style="padding:8px;">Dossier vide</div>';
    return;
  }
  box.innerHTML = d.items.map(it => {
    if (it.isDir) {
      return `<div class="tonie-item" style="padding:6px;">
        <span style="cursor:pointer;flex:1;" onclick="browseSd('${it.path.replace(/'/g,"\\'")}')">📁 <strong>${it.name}</strong></span>
        <button class="sec" style="padding:4px 8px;font-size:.8rem;" onclick="pickFolder('${it.path.replace(/'/g,"\\'")}')">Choisir</button>
      </div>`;
    } else {
      return `<div class="tonie-item" style="padding:6px;">
        <span style="cursor:pointer;flex:1;" onclick="pickFile('${it.path.replace(/'/g,"\\'")}')">🎵 ${it.name}</span>
        <div class="row">
          <button class="sec" style="padding:4px 8px;font-size:.8rem;" onclick="playFile('${it.path.replace(/'/g,"\\'")}')">▶</button>
          <button class="del" onclick="delFile('${it.path.replace(/'/g,"\\'")}')">✕</button>
        </div>
      </div>`;
    }
  }).join('');
}
function goUp() {
  if (currentSdDir === '/' || !currentSdDir) return;
  const parts = currentSdDir.split('/').filter(Boolean);
  parts.pop();
  browseSd('/' + parts.join('/'));
}
function pickCurFolder() { pickFolder(currentSdDir); }
function pickFolder(p) {
  document.getElementById('tType').value = 'folder';
  document.getElementById('tTarget').value = p;
}
function pickFile(p) {
  document.getElementById('tType').value = 'file';
  document.getElementById('tTarget').value = p;
}
async function playFile(p) {
  await fetch('/api/playpath?path=' + encodeURIComponent(p));
  refresh();
}
async function delFile(p) {
  if (!confirm('Supprimer ' + p + ' ?')) return;
  await fetch('/api/file?path=' + encodeURIComponent(p), {method:'DELETE'});
  browseSd(currentSdDir);
}
function scanQrImage(input) {
  const file = input.files && input.files[0];
  if (!file) return;
  const st = document.getElementById('qrStatus');
  st.innerText = 'Analyse du QR Code...';
  const img = new Image();
  img.onload = async () => {
    let decoded = null;
    if ('BarcodeDetector' in window) {
      try {
        const bd = new BarcodeDetector({formats:['qr_code']});
        const res = await bd.detect(img);
        if (res.length) decoded = res[0].rawValue;
      } catch(e) {}
    }
    if (!decoded && typeof jsQR === 'function') {
      const c = document.createElement('canvas');
      const maxDim = 900;
      const scale = Math.min(1, maxDim / Math.max(img.width, img.height));
      c.width = Math.round(img.width * scale);
      c.height = Math.round(img.height * scale);
      const ctx = c.getContext('2d');
      ctx.drawImage(img, 0, 0, c.width, c.height);
      const imgData = ctx.getImageData(0, 0, c.width, c.height);
      const code = jsQR(imgData.data, c.width, c.height);
      if (code) decoded = code.data;
    }
    URL.revokeObjectURL(img.src);
    if (decoded) {
      document.getElementById('wifiQr').value = decoded;
      parseWifiQr(decoded);
      st.innerText = '✅ QR Code lu ! Vérifiez le SSID/mot de passe et cliquez sur Enregistrer.';
    } else {
      st.innerText = '❌ Aucun QR Code détecté dans cette image.';
    }
  };
  img.src = URL.createObjectURL(file);
}
function useLastTag() {
  const v = document.getElementById('lastTag').innerText;
  if (v && v !== 'Aucun') document.getElementById('tUid').value = v;
}
async function cmd(c) {
  await fetch('/api/cmd?c=' + c);
  refresh();
}
async function setVol(v) {
  document.getElementById('volVal').innerText = v;
  await fetch('/api/cmd?c=vol&v=' + v);
}
async function saveTonie() {
  const uid = document.getElementById('tUid').value.trim();
  const name = document.getElementById('tName').value.trim() || uid;
  const type = document.getElementById('tType').value;
  const target = document.getElementById('tTarget').value.trim();
  if (!uid || !target) return alert('UID et chemin/URL requis');
  const r = await fetch('/api/tonie', {
    method: 'POST',
    headers: {'Content-Type':'application/json'},
    body: JSON.stringify({uid, name, type, target})
  });
  if (r.ok) alert('✅ Figurine "' + name + '" enregistrée ! Posez le tag pour lancer la lecture.');
  refresh();
}
async function delTonie(uid) {
  await fetch('/api/tonie?uid=' + encodeURIComponent(uid), {method:'DELETE'});
  refresh();
}
async function playUid(uid) {
  await fetch('/api/play?uid=' + encodeURIComponent(uid));
  refresh();
}
function parseWifiQr(txt) {
  const s = txt.match(/S:([^;]*)/);
  const p = txt.match(/P:([^;]*)/);
  if (s) document.getElementById('wifiSsid').value = s[1];
  if (p) document.getElementById('wifiPass').value = p[1];
}
async function uploadFiles() {
  const files = document.getElementById('upFiles').files;
  let dir = document.getElementById('upDir').value.trim() || '/';
  if (!dir.startsWith('/')) dir = '/' + dir;
  if (!files.length) return alert('Choisissez au moins un fichier audio');
  const st = document.getElementById('upStatus');
  for (let i = 0; i < files.length; i++) {
    await new Promise((resolve, reject) => {
      const xhr = new XMLHttpRequest();
      xhr.open('POST', '/api/upload?dir=' + encodeURIComponent(dir));
      xhr.upload.onprogress = (e) => {
        if (e.lengthComputable) {
          const pct = Math.round((e.loaded / e.total) * 100);
          st.innerText = `Envoi ${i+1}/${files.length} : ${files[i].name} (${pct}%)...`;
        }
      };
      xhr.onload = () => (xhr.status === 200 ? resolve() : reject());
      xhr.onerror = () => reject();
      const fd = new FormData();
      fd.append('file', files[i], files[i].name);
      xhr.send(fd);
    }).catch(() => { st.innerText = '❌ Erreur envoi ' + files[i].name; });
  }
  st.innerText = `✅ ${files.length} fichier(s) envoyé(s) dans ${dir} !`;
  document.getElementById('tType').value = 'folder';
  document.getElementById('tTarget').value = dir;
  browseSd(dir);
}
async function saveSettings() {
  const stopOnRemove = document.getElementById('stopOnRemove').checked;
  await fetch('/api/settings', {
    method:'POST',
    headers:{'Content-Type':'application/json'},
    body: JSON.stringify({stopOnRemove})
  });
}
async function saveWifi() {
  const ssid = document.getElementById('wifiSsid').value.trim();
  const pass = document.getElementById('wifiPass').value;
  if (!ssid) return alert('SSID requis');
  await fetch('/api/wifi', {
    method:'POST',
    headers:{'Content-Type':'application/json'},
    body: JSON.stringify({ssid, pass})
  });
  alert('Wi-Fi enregistré, redémarrage...');
}
async function loadFolders() {
  const r = await fetch('/api/folders');
  const folders = await r.json();
  const sel = document.getElementById('tFolderSelect');
  sel.innerHTML = '<option value="">-- Choisir un dossier --</option>' +
    folders.map(f => `<option value="${f}">${f}</option>`).join('');
}
async function refresh() {
  const r = await fetch('/api/status');
  const d = await r.json();
  document.getElementById('track').innerText = d.track;
  document.getElementById('lastTag').innerText = d.lastTag || 'Aucun';
  if (!document.getElementById('tUid').value && d.lastTag) {
    document.getElementById('tUid').value = d.lastTag;
  }
  document.getElementById('vol').value = d.volume;
  document.getElementById('volVal').innerText = d.volume;
  document.getElementById('stopOnRemove').checked = d.stopOnRemove;
  if (d.ip) document.getElementById('ipInfo').innerText = 'http://' + d.ip + ' (ou http://toniebox.local)';

  document.getElementById('badges').innerHTML =
    `<span class="badge ${d.ac101?'ok':'err'}">AC101: ${d.ac101?'OK':'ERR'}</span>` +
    `<span class="badge ${d.sd?'ok':'err'}">SD: ${d.sd?'OK':'Absente'}</span>` +
    `<span class="badge ${d.pn532?'ok':'err'}">PN532: ${d.pn532?'OK':'Non détecté'}</span>`;

  const list = document.getElementById('toniesList');
  if (!d.tonies.length) {
    list.innerHTML = '<div class="small">Aucune figurine enregistrée.</div>';
  } else {
    list.innerHTML = d.tonies.map(t => `
      <div class="tonie-item">
        <div>
          <strong>${t.name}</strong> <span class="small">(${t.uid})</span><br>
          <span class="small">${t.type}: ${t.target}</span>
        </div>
        <div class="row">
          <button class="sec" onclick="playUid('${t.uid}')">▶</button>
          <button class="del" onclick="delTonie('${t.uid}')">✕</button>
        </div>
      </div>
    `).join('');
  }
}
browseSd('/');
refresh();
setInterval(refresh, 2500);
</script>
</body>
</html>
)rawliteral";

// ==================== WEB HANDLERS ====================
File uploadFile;

void handleUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (!sdOk) return;
    String dir = server.arg("dir");
    if (dir.isEmpty()) dir = "/";
    if (!dir.startsWith("/")) dir = "/" + dir;
    if (dir != "/" && !SD_MMC.exists(dir)) {
      SD_MMC.mkdir(dir);
    }
    String fname = up.filename;
    int slash = fname.lastIndexOf('/');
    if (slash >= 0) fname = fname.substring(slash + 1);
    int bslash = fname.lastIndexOf('\\');
    if (bslash >= 0) fname = fname.substring(bslash + 1);
    String path = (dir == "/") ? ("/" + fname) : (dir + "/" + fname);
    Serial.printf("[Upload] Debut: %s\n", path.c_str());
    uploadFile = SD_MMC.open(path, FILE_WRITE);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (uploadFile) {
      uploadFile.write(up.buf, up.currentSize);
    }
  } else if (up.status == UPLOAD_FILE_END) {
    if (uploadFile) {
      uploadFile.close();
      Serial.printf("[Upload] Termine (%u octets)\n", up.totalSize);
    }
  }
}

void setupWebServer() {
  server.on("/", HTTP_GET, []() {
    server.send_P(200, "text/html", INDEX_HTML);
  });

  server.on("/jsqr.js", HTTP_GET, []() {
    server.sendHeader("Content-Encoding", "gzip");
    server.send_P(200, "application/javascript", (const char *)JSQR_GZ, JSQR_GZ_LEN);
  });

  server.on("/api/ls", HTTP_GET, []() {
    String dir = server.arg("dir");
    if (dir.isEmpty()) dir = "/";
    if (!dir.startsWith("/")) dir = "/" + dir;
    JsonDocument doc;
    doc["dir"] = dir;
    JsonArray arr = doc["items"].to<JsonArray>();
    if (sdOk) {
      File root = SD_MMC.open(dir);
      if (root && root.isDirectory()) {
        File f = root.openNextFile();
        while (f) {
          String rawName = String(f.name());
          int sl = rawName.lastIndexOf('/');
          String baseName = (sl >= 0) ? rawName.substring(sl + 1) : rawName;
          if (!baseName.startsWith(".")) {
            String fullPath = (dir == "/") ? ("/" + baseName) : (dir + "/" + baseName);
            if (f.isDirectory() || isAudioFile(baseName)) {
              JsonObject o = arr.add<JsonObject>();
              o["name"] = baseName;
              o["path"] = fullPath;
              o["isDir"] = f.isDirectory();
            }
          }
          f = root.openNextFile();
        }
        root.close();
      }
    }
    String out;
    serializeJson(doc, out);
    server.send(200, "application/json", out);
  });

  server.on("/api/playpath", HTTP_GET, []() {
    String path = server.arg("path");
    if (sdOk && !path.isEmpty()) {
      playlist.clear();
      playlist.push_back(path);
      playTrackAt(0);
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/beep", HTTP_GET, []() {
    if (!sdOk) {
      server.send(500, "text/plain", "No SD");
      return;
    }
    // Generate 1s 440Hz stereo 44.1kHz 16-bit WAV
    File f = SD_MMC.open("/test_bip.wav", FILE_WRITE);
    if (f) {
      const uint32_t sr = 44100;
      const uint32_t samples = sr;
      const uint32_t dataSize = samples * 4;
      const uint32_t chunkSize = 36 + dataSize;
      uint8_t hdr[44] = {
        'R','I','F','F',
        (uint8_t)(chunkSize & 0xFF), (uint8_t)((chunkSize >> 8) & 0xFF), (uint8_t)((chunkSize >> 16) & 0xFF), (uint8_t)((chunkSize >> 24) & 0xFF),
        'W','A','V','E','f','m','t',' ',
        16,0,0,0, 1,0, 2,0,
        (uint8_t)(sr & 0xFF), (uint8_t)((sr >> 8) & 0xFF), (uint8_t)((sr >> 16) & 0xFF), (uint8_t)((sr >> 24) & 0xFF),
        (uint8_t)((sr*4) & 0xFF), (uint8_t)(((sr*4) >> 8) & 0xFF), (uint8_t)(((sr*4) >> 16) & 0xFF), (uint8_t)(((sr*4) >> 24) & 0xFF),
        4,0, 16,0,
        'd','a','t','a',
        (uint8_t)(dataSize & 0xFF), (uint8_t)((dataSize >> 8) & 0xFF), (uint8_t)((dataSize >> 16) & 0xFF), (uint8_t)((dataSize >> 24) & 0xFF)
      };
      f.write(hdr, 44);
      int16_t buf[256];
      for (uint32_t i = 0; i < samples; ) {
        int n = 0;
        for (int k = 0; k < 128 && i < samples; k++, i++) {
          int16_t s = (int16_t)(12000.0f * sinf(2.0f * 3.14159265f * 440.0f * i / (float)sr));
          buf[n++] = s;
          buf[n++] = s;
        }
        f.write((uint8_t *)buf, n * 2);
      }
      f.close();
      playlist.clear();
      playlist.push_back("/test_bip.wav");
      playTrackAt(0);
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/file", HTTP_DELETE, []() {
    String path = server.arg("path");
    if (sdOk && !path.isEmpty()) {
      SD_MMC.remove(path);
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/upload", HTTP_POST, []() {
    server.send(sdOk ? 200 : 500, "text/plain", sdOk ? "OK" : "No SD");
  }, handleUpload);

  server.on("/api/status", HTTP_GET, []() {
    JsonDocument doc;
    doc["ac101"] = ac101Ok;
    doc["sd"] = sdOk;
    doc["pn532"] = pn532Ok;
    doc["volume"] = volume;
    doc["paused"] = isPaused;
    doc["stopOnRemove"] = stopOnRemove;
    doc["track"] = currentTrackName;
    doc["audioInfo"] = lastAudioInfo;
    doc["running"] = audio.isRunning();
    doc["lastTag"] = lastTagUid;
    doc["ip"] = (WiFi.getMode() == WIFI_AP) ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
    JsonArray arr = doc["tonies"].to<JsonArray>();
    for (const auto &t : tonies) {
      JsonObject o = arr.add<JsonObject>();
      o["uid"] = t.uid;
      o["name"] = t.name;
      o["type"] = t.type;
      o["target"] = t.target;
    }
    String out;
    serializeJson(doc, out);
    server.send(200, "application/json", out);
  });

  server.on("/api/folders", HTTP_GET, []() {
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    arr.add("/");
    if (sdOk) {
      File root = SD_MMC.open("/");
      File f = root.openNextFile();
      while (f) {
        if (f.isDirectory()) {
          String n = String(f.name());
          if (!n.startsWith("/")) n = "/" + n;
          if (!n.startsWith("/.")) arr.add(n);
        }
        f = root.openNextFile();
      }
      root.close();
    }
    String out;
    serializeJson(doc, out);
    server.send(200, "application/json", out);
  });

  server.on("/api/cmd", HTTP_GET, []() {
    String c = server.arg("c");
    if (c == "playpause") {
      if (!audio.isRunning() && !playlist.empty()) {
        playTrackAt(playlistIdx);
      } else {
        audio.pauseResume();
        isPaused = !isPaused;
      }
    } else if (c == "next") {
      playTrackAt(playlistIdx + 1);
    } else if (c == "prev") {
      playTrackAt(playlistIdx - 1);
    } else if (c == "stop") {
      audio.stopSong();
      currentTrackName = "Arrêté";
    } else if (c == "restart") {
      storyFinishedOnTag = false;
      if (!activeTagUid.isEmpty()) {
        updateTonieProgress(activeTagUid, 0, 0);
      }
      if (!playlist.empty()) {
        playTrackAt(0, 0);
      }
    } else if (c == "vol") {
      setVolumeLevel(server.arg("v").toInt());
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/play", HTTP_GET, []() {
    String uid = server.arg("uid");
    triggerTagUid(uid);
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/tonie", HTTP_POST, []() {
    JsonDocument doc;
    if (deserializeJson(doc, server.arg("plain")) != DeserializationError::Ok) {
      server.send(400, "text/plain", "Bad JSON");
      return;
    }
    TonieEntry entry;
    entry.uid = doc["uid"] | "";
    entry.uid.toUpperCase();
    entry.name = doc["name"] | entry.uid;
    entry.type = doc["type"] | "folder";
    entry.target = doc["target"] | "/";
    if (entry.uid.isEmpty()) {
      server.send(400, "text/plain", "Missing UID");
      return;
    }
    bool updated = false;
    for (auto &t : tonies) {
      if (t.uid == entry.uid) {
        t.name = entry.name;
        t.type = entry.type;
        t.target = entry.target;
        updated = true;
        break;
      }
    }
    if (!updated) tonies.push_back(entry);
    saveTonies();
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/tonie", HTTP_DELETE, []() {
    String uid = server.arg("uid");
    tonies.erase(std::remove_if(tonies.begin(), tonies.end(), [&](const TonieEntry &t) {
      return t.uid.equalsIgnoreCase(uid);
    }), tonies.end());
    saveTonies();
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/settings", HTTP_POST, []() {
    JsonDocument doc;
    if (deserializeJson(doc, server.arg("plain")) == DeserializationError::Ok) {
      stopOnRemove = doc["stopOnRemove"] | false;
      prefs.putBool("stopRemove", stopOnRemove);
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/wifi", HTTP_POST, []() {
    JsonDocument doc;
    if (deserializeJson(doc, server.arg("plain")) == DeserializationError::Ok) {
      String ssid = doc["ssid"] | "";
      String pass = doc["pass"] | "";
      prefs.putString("ssid", ssid);
      prefs.putString("pass", pass);
      server.send(200, "text/plain", "Restarting");
      delay(500);
      ESP.restart();
    } else {
      server.send(400, "text/plain", "Bad JSON");
    }
  });

  server.begin();
}

// ==================== BUTTONS ====================
void handleButtons() {
  static unsigned long lastBtnMs = 0;
  if (millis() - lastBtnMs < 220) return;

  if (digitalRead(BTN_PLAY) == LOW) {
    lastBtnMs = millis();
    audio.pauseResume();
    isPaused = !isPaused;
  } else if (digitalRead(BTN_NEXT) == LOW) {
    lastBtnMs = millis();
    playTrackAt(playlistIdx + 1);
  } else if (digitalRead(BTN_PREV) == LOW) {
    lastBtnMs = millis();
    storyFinishedOnTag = false;
    if (!activeTagUid.isEmpty()) {
      updateTonieProgress(activeTagUid, 0, 0);
    }
    playTrackAt(0, 0);
  } else if (digitalRead(BTN_VOLUP) == LOW) {
    lastBtnMs = millis();
    setVolumeLevel(volume + 1);
  } else if (digitalRead(BTN_VOLDN) == LOW) {
    lastBtnMs = millis();
    setVolumeLevel(volume - 1);
  }
}

// ==================== SETUP & LOOP ====================
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== Demarrage Toniebox ESP32-A1S (AC101 + PN532 JTAG) ===");

  prefs.begin("toniebox", false);
  volume = prefs.getInt("vol", 12);
  stopOnRemove = prefs.getBool("stopRemove", false);

  // Buttons
  pinMode(BTN_PREV, INPUT);
  pinMode(BTN_PLAY, INPUT_PULLUP);
  pinMode(BTN_NEXT, INPUT_PULLUP);
  pinMode(BTN_VOLDN, INPUT_PULLUP);
  pinMode(BTN_VOLUP, INPUT_PULLUP);

  // Enable speaker amplifier only if no headphones are plugged in
  pinMode(HP_DETECT_PIN, INPUT);
  pinMode(PA_EN_PIN, OUTPUT);
  digitalWrite(PA_EN_PIN, digitalRead(HP_DETECT_PIN) == LOW ? LOW : HIGH);

  // Init I2C bus 1 for AC101 (33/32)
  Wire1.begin(I2C_SDA, I2C_SCL);

  // Init AC101 codec
  ac101Ok = codec.begin(Wire1, 0x1A);
  Serial.printf("[AC101] Init: %s\n", ac101Ok ? "OK" : "ECHEC");

  // Init I2S Audio with MCLK on GPIO 0 (mandatory for AC101 PLL!)
  audio.setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT, I2S_PIN_NO_CHANGE, 0);
  audio.forceMono(digitalRead(HP_DETECT_PIN) != LOW);
  audio.setVolume(volume);

  // Init SD card (1-bit SD_MMC mode)
  sdOk = SD_MMC.begin("/sdcard", true);
  Serial.printf("[SD] Init: %s\n", sdOk ? "OK" : "Absente");

  loadTonies();

  // Init PN532 I2C (SDA=13/MTCK, SCL=22) with 9-clock I2C bus recovery
  pinMode(PN532_SDA, INPUT_PULLUP);
  pinMode(PN532_SCL, OUTPUT);
  for (int i = 0; i < 9; i++) {
    digitalWrite(PN532_SCL, LOW);
    delayMicroseconds(25);
    digitalWrite(PN532_SCL, HIGH);
    delayMicroseconds(25);
  }
  pinMode(PN532_SCL, INPUT_PULLUP);
  delay(10);
  Wire.begin(PN532_SDA, PN532_SCL);
  Wire.setClock(40000);
  delay(20);
  pn532Ok = pn532InitDirect();
  if (!pn532Ok) {
    Serial.printf("[PN532] Non detecte sur I2C (%d/%d)\n", PN532_SDA, PN532_SCL);
  } else {
    // Run PN532 polling on Core 0 so Core 1 (audio.loop) is never blocked!
    xTaskCreatePinnedToCore([](void *pv) {
      for (;;) {
        uint8_t uid[7] = {0};
        uint8_t uidLen = 0;
        if (pn532ReadUid(uid, &uidLen)) {
          String uidStr = "";
          for (uint8_t i = 0; i < uidLen; i++) {
            if (uid[i] < 0x10) uidStr += "0";
            uidStr += String(uid[i], HEX);
          }
          uidStr.toUpperCase();
          portENTER_CRITICAL(&nfcMux);
          nfcSharedUid = uidStr;
          nfcSharedPresent = true;
          nfcSharedEvent = true;
          portEXIT_CRITICAL(&nfcMux);
        } else {
          portENTER_CRITICAL(&nfcMux);
          nfcSharedPresent = false;
          portEXIT_CRITICAL(&nfcMux);
        }
        vTaskDelay(pdMS_TO_TICKS(140));
      }
    }, "nfcTask", 4096, NULL, 1, NULL, 0);
  }

  // Wi-Fi setup (STA if configured, else AP fallback)
  String ssid = prefs.getString("ssid", "");
  String pass = prefs.getString("pass", "");
  if (!ssid.isEmpty()) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), pass.c_str());
    Serial.printf("[WiFi] Connexion a %s", ssid.c_str());
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 10000) {
      delay(300);
      Serial.print(".");
    }
    Serial.println();
  }
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("Toniebox-AP");
    delay(200);
    dnsServer.start(53, "*", WiFi.softAPIP());
    Serial.print("[WiFi] Mode AP: Toniebox-AP -> http://");
    Serial.println(WiFi.softAPIP());
  } else {
    Serial.print("[WiFi] Connecte -> http://");
    Serial.println(WiFi.localIP());
    if (MDNS.begin("toniebox")) {
      Serial.println("[WiFi] mDNS: http://toniebox.local");
    }
  }

  server.onNotFound([]() {
    server.send_P(200, "text/html", INDEX_HTML);
  });
  setupWebServer();
}

void loop() {
  audio.loop();
  if (WiFi.getMode() == WIFI_AP) {
    dnsServer.processNextRequest();
  }
  server.handleClient();
  handleButtons();

  // Auto-mute speakers when headphones are plugged into EARPHONES jack (GPIO 39 active LOW)
  static unsigned long lastHpCheck = 0;
  static int lastHpState = -1;
  if (millis() - lastHpCheck > 200) {
    lastHpCheck = millis();
    int hpIn = (digitalRead(HP_DETECT_PIN) == LOW) ? 1 : 0;
    if (hpIn != lastHpState) {
      lastHpState = hpIn;
      digitalWrite(PA_EN_PIN, hpIn ? LOW : HIGH);
      audio.forceMono(!hpIn); // Mono sur HP unique, stéréo dans le casque
      Serial.printf("[Audio] %s -> haut-parleurs %s (%s)\n",
                    hpIn ? "Casque branche" : "Casque retire",
                    hpIn ? "coupes" : "actives",
                    hpIn ? "stereo" : "mono");
    }
  }

  // Handle NFC events from Core 0 task (0ms blocking on Core 1 audio!)
  if (pn532Ok) {
    bool present = false;
    bool hasEvent = false;
    String uidStr;
    portENTER_CRITICAL(&nfcMux);
    present = nfcSharedPresent;
    hasEvent = nfcSharedEvent;
    if (hasEvent) {
      uidStr = nfcSharedUid;
      nfcSharedEvent = false;
    }
    portEXIT_CRITICAL(&nfcMux);

    if (present) {
      tagCurrentlyPresent = true;
      lastTagSeenMs = millis();
      if (hasEvent && !uidStr.isEmpty()) {
        triggerTagUid(uidStr);
      }
    } else if (tagCurrentlyPresent && millis() - lastTagSeenMs > 400) {
      tagCurrentlyPresent = false;
      storyFinishedOnTag = false;
      if (stopOnRemove && audio.isRunning()) {
        uint32_t pos = audio.getFilePos();
        audio.stopSong();
        if (!activeTagUid.isEmpty()) {
          updateTonieProgress(activeTagUid, playlistIdx, pos);
        }
        activeTagUid = "";
        currentTrackName = "Figurine retirée (en pause)";
      }
    }
  }
}
