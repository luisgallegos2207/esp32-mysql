const express = require("express");
const mysql   = require("mysql2/promise");

const app = express();
app.use(express.json());

// CORS: permite que la página del ESP32 consulte esta API
app.use((req, res, next) => {
  res.setHeader("Access-Control-Allow-Origin",  "*");
  res.setHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  res.setHeader("Access-Control-Allow-Headers", "Content-Type");
  if (req.method === "OPTIONS") return res.sendStatus(204);
  next();
});

const pool = mysql.createPool({
  host:     "mysql_temperaturas",
  port:      3306,
  user:     "iot_user",
  password: "iot_pass",
  database: "iot_db",
});

// Guarda una lectura enviada por el ESP32
app.post("/temperatura", async (req, res) => {
  const { dispositivo, temperatura, humedad } = req.body;

  if (!dispositivo || temperatura === undefined) {
    return res.status(400).json({ error: "Faltan campos requeridos" });
  }

  try {
    await pool.execute(
      "INSERT INTO temperaturas (dispositivo, temperatura, humedad) VALUES (?, ?, ?)",
      [dispositivo, temperatura, humedad ?? null]
    );
    console.log(`[${new Date().toISOString()}] ${dispositivo} → ${temperatura}°C`);
    res.json({ ok: true });
  } catch (err) {
    console.error(err);
    res.status(500).json({ error: "Error en base de datos" });
  }
});

// Devuelve las últimas N lecturas (por defecto 20, máximo 100)
app.get("/temperaturas", async (req, res) => {
  const limite = Math.min(parseInt(req.query.limite) || 20, 100);

  try {
    const [rows] = await pool.execute(
      "SELECT id, dispositivo, temperatura, humedad, timestamp FROM temperaturas ORDER BY timestamp DESC LIMIT ?",
      [limite]
    );
    res.json(rows);
  } catch (err) {
    console.error(err);
    res.status(500).json({ error: "Error en base de datos" });
  }
});

// Devuelve solo la lectura más reciente
app.get("/temperatura/ultima", async (req, res) => {
  try {
    const [rows] = await pool.execute(
      "SELECT id, dispositivo, temperatura, humedad, timestamp FROM temperaturas ORDER BY timestamp DESC LIMIT 1"
    );
    if (rows.length === 0) return res.status(404).json({ error: "Sin datos" });
    res.json(rows[0]);
  } catch (err) {
    console.error(err);
    res.status(500).json({ error: "Error en base de datos" });
  }
});

app.listen(3000, () => console.log("API escuchando en puerto 3000"));
