#include <WiFi.h>
#include <HTTPClient.h>
#include <WebServer.h>

// ── Configuración ───────────────────────────────────────────────
const char* SSID        = "TU_RED_WIFI";
const char* PASSWORD    = "TU_PASSWORD";
const char* API_BASE    = "http://TU_IP_HOST:3000";  // IP de la PC con Docker

const char* DISPOSITIVO = "ESP32-01";
const int   INTERVALO   = 10000;  // ms entre envíos

WebServer webServer(80);
float     ultimaTemp = 0.0;
bool      primeraLectura = false;

// ── Sensor NTC en pin 34 ────────────────────────────────────────
float leerTemperatura() {
  int raw = analogRead(34);
  if (raw == 0) return 25.0;
  float voltaje    = raw * (3.3f / 4095.0f);
  float resistencia = (10000.0f * voltaje) / (3.3f - voltaje);
  float tempK      = 1.0f / (log(resistencia / 10000.0f) / 3950.0f + 1.0f / 298.15f);
  return tempK - 273.15f;
}

// ── WiFi ────────────────────────────────────────────────────────
void conectarWiFi() {
  Serial.printf("Conectando a %s", SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(SSID, PASSWORD);

  int intentos = 0;
  while (WiFi.status() != WL_CONNECTED && intentos < 20) {
    delay(500);
    Serial.print(".");
    intentos++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\nConectado. IP del ESP32: http://%s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.println("\nError: no se pudo conectar al WiFi");
  }
}

// ── Enviar dato a la API ────────────────────────────────────────
void enviarTemperatura(float temp) {
  if (WiFi.status() != WL_CONNECTED) {
    conectarWiFi();
    return;
  }

  String payload = "{\"dispositivo\":\"";
  payload += DISPOSITIVO;
  payload += "\",\"temperatura\":";
  payload += String(temp, 2);
  payload += "}";

  String url = String(API_BASE) + "/temperatura";

  HTTPClient http;
  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  http.setTimeout(5000);

  int httpCode = http.POST(payload);

  if (httpCode > 0) {
    Serial.printf("[OK] %.2f C → API (HTTP %d)\n", temp, httpCode);
  } else {
    Serial.printf("[ERR] No se pudo conectar a la API. Codigo: %d — %s\n",
                  httpCode, http.errorToString(httpCode).c_str());
  }
  http.end();
}

// ── Web: /temp (JSON con lectura actual) ────────────────────────
void handleTempJson() {
  String json = "{\"dispositivo\":\"";
  json += DISPOSITIVO;
  json += "\",\"temperatura\":";
  json += primeraLectura ? String(ultimaTemp, 2) : "null";
  json += "}";
  webServer.sendHeader("Access-Control-Allow-Origin", "*");
  webServer.send(200, "application/json", json);
}

// ── Web: / (dashboard HTML) ─────────────────────────────────────
void handleRoot() {
  String apiBase = String(API_BASE);
  String html = R"(<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Temperatura IoT</title>
<style>
  *{box-sizing:border-box;margin:0;padding:0}
  body{font-family:sans-serif;background:#0f172a;color:#e2e8f0;min-height:100vh;padding:24px}
  h1{text-align:center;font-size:1.4rem;color:#94a3b8;margin-bottom:24px;letter-spacing:2px;text-transform:uppercase}
  .card{background:#1e293b;border-radius:16px;padding:24px;margin-bottom:20px;box-shadow:0 4px 20px rgba(0,0,0,.4)}
  .temp-big{text-align:center;font-size:5rem;font-weight:700;color:#38bdf8;line-height:1}
  .temp-big span{font-size:2rem;color:#7dd3fc}
  .label{text-align:center;color:#64748b;margin-top:8px;font-size:.9rem}
  .status{text-align:center;margin-top:12px;font-size:.8rem;color:#475569}
  table{width:100%;border-collapse:collapse;font-size:.88rem}
  th{background:#0f172a;color:#64748b;padding:10px 8px;text-align:left;font-weight:600}
  td{padding:10px 8px;border-bottom:1px solid #1e293b;color:#cbd5e1}
  tr:last-child td{border-bottom:none}
  .badge{display:inline-block;background:#0ea5e9;color:#fff;border-radius:999px;padding:2px 10px;font-size:.75rem}
</style>
</head>
<body>
<h1>Monitor de Temperatura</h1>

<div class="card">
  <div class="temp-big" id="temp">--<span>°C</span></div>
  <p class="label">Lectura actual — <span id="dispositivo">)</span></p>
  <p class="status" id="status">Actualizando...</p>
</div>

<div class="card">
  <h2 style="color:#94a3b8;font-size:1rem;margin-bottom:16px">Historial reciente</h2>
  <table>
    <thead><tr><th>Fecha / Hora</th><th>Dispositivo</th><th>Temperatura</th></tr></thead>
    <tbody id="tabla"></tbody>
  </table>
</div>

<script>
const API = ')";
  html += apiBase;
  html += R"(';
const ESP = '/temp';

async function actualizarActual() {
  try {
    const r = await fetch(ESP);
    const d = await r.json();
    document.getElementById('temp').innerHTML =
      d.temperatura !== null ? d.temperatura + '<span>°C</span>' : '--<span>°C</span>';
    document.getElementById('dispositivo').textContent = d.dispositivo;
    document.getElementById('status').textContent = 'Actualizado: ' + new Date().toLocaleTimeString();
  } catch(e) {
    document.getElementById('status').textContent = 'Error al leer sensor';
  }
}

async function actualizarHistorial() {
  try {
    const r = await fetch(API + '/temperaturas?limite=20');
    const rows = await r.json();
    const tbody = document.getElementById('tabla');
    tbody.innerHTML = rows.map(row => `
      <tr>
        <td>${new Date(row.timestamp).toLocaleString()}</td>
        <td><span class="badge">${row.dispositivo}</span></td>
        <td>${parseFloat(row.temperatura).toFixed(2)} °C</td>
      </tr>`).join('');
  } catch(e) {
    document.getElementById('tabla').innerHTML =
      '<tr><td colspan="3" style="color:#ef4444;text-align:center">No se pudo conectar a la API</td></tr>';
  }
}

actualizarActual();
actualizarHistorial();
setInterval(actualizarActual,   10000);
setInterval(actualizarHistorial, 30000);
</script>
</body>
</html>)";

  webServer.send(200, "text/html", html);
}

// ── Setup ───────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  delay(1000);
  conectarWiFi();

  webServer.on("/",     handleRoot);
  webServer.on("/temp", handleTempJson);
  webServer.begin();
  Serial.println("Servidor web iniciado");
}

// ── Loop (no bloqueante) ────────────────────────────────────────
void loop() {
  webServer.handleClient();

  static unsigned long ultimoEnvio = 0;
  unsigned long ahora = millis();

  if (ahora - ultimoEnvio >= INTERVALO) {
    ultimaTemp    = leerTemperatura();
    primeraLectura = true;
    enviarTemperatura(ultimaTemp);
    ultimoEnvio = ahora;
  }
}
