# PowerOne / ABB Aurora zu Fronius Solar API Emulator

Ein eigenständiges C++ Programm, das deinen **PowerOne / ABB Aurora Wechselrichter** über RS485 liest und als **echten Fronius Wechselrichter** (Fronius Solar API v1) im Netzwerk bereitstellt.

Dadurch erkennt **Victron Energy Venus OS** (Cerbo GX, Raspberry Pi mit Venus OS, Ekrano GX) den PowerOne Wechselrichter **nativ ohne Node-RED, MQTT oder Zusatz-Treiber**.

---

## 🎯 Warum hing die alte Lösung (Node-RED + MQTT)?

In der bisherigen Kette:
`PowerOne Inverter` ➔ `RS485` ➔ `solarmeter` ➔ `MQTT Broker` ➔ `Node-RED` ➔ `dbus-mqtt-devices` ➔ `Victron D-Bus`

1. **Zu viele Abfrage-Befehle pro Sekunde**: `solarmeter` hat in jeder Schleife ca. 15 serielle RS485-Befehle gesendet (Seriennummer, Firmware, Teilenummer, etc.).
2. **Ausfälle bei Dämmerung / Nacht**: Wenn der Wechselrichter abends in den Standby schaltet oder die RS485-Schnittstelle stromlos wird, liefen serielle Befehle in Timeouts, was Puffer blockierte und Node-RED stottern oder hängen ließ.
3. **Komplexitätskette**: 5 voneinander abhängige Dienste. Fällt einer aus, hängt das gesamte System.

---

## 🚀 Die Lösung: PowerOne Fronius Emulator

Mit diesem Programm läuft die Anbindung direkt:
`PowerOne Inverter` ➔ `RS485` ➔ `powerone_fronius (C++ Emulator)` ➔ *(HTTP Fronius Solar API)* ➔ `Victron Venus OS`

### Highlights & Vorteile:
- ❌ **Kein Node-RED erforderlich!**
- ❌ **Kein MQTT Broker erforderlich!**
- ❌ **Kein `dbus-mqtt-devices` Skript erforderlich!**
- ✅ **Native Victron Einbindung**: Victron's integrierter `dbus-fronius` Treiber erkennt den Wechselrichter automatisch über das Netzwerk.
- ✅ **Threaded & Caching**: Seriennummer & Firmware werden nur 1x beim Start abgefragt. Messwerte werden im Hintergrund aktualisiert.
- ✅ **Sofortige HTTP-Antworten (< 1ms)**: Victron erhält HTTP-Antworten direkt aus dem Arbeitsspeicher, selbst wenn RS485 gerade liest.
- ✅ **Robustes Nacht-Handling**: Geht der Wechselrichter nachts aus, liefert der Emulator sauber `0 Watt` an Victron und schaltet RS485 in den schonenden Retry-Modus. Victron zeigt den Wechselrichter als Standby/Nacht an, ohne Fehlermeldungen oder Hänger.
- ✅ **Integriertes Web-Dashboard**: Status-Webseite zur einfachen Diagnose im Browser.

---

## 🛠️ Installation & Kompilierung (auf dem Raspberry Pi)

### 1. Voraussetzungen installieren
```bash
sudo apt update
sudo apt install build-essential g++ make
```

### 2. Emulator kompilieren
Im Ordner `powerone_fronius` einfach `make` ausführen:
```bash
cd powerone_fronius
make
```
Das Programm kompiliert `libabbaurora` statisch in die Datei `powerone_fronius`.

---

## ⚙️ Konfiguration (`powerone_fronius.conf`)

Passe die Datei `powerone_fronius.conf` an deine Gegebenheiten an:

```ini
# Serielles Gerät für den RS485 USB-Adapter (z. B. /dev/ttyUSB0)
serial_device = /dev/ttyUSB0

# RS485 Adresse des PowerOne Wechselrichters (Standard: 2)
rs485_address = 2

# Fronius Geräte-ID (Standard: 1)
device_id = 1

# Fronius Solar API HTTP Server aktivieren (Standard: true, empfohlen)
enable_fronius_api = true
http_port = 80

# SunSpec Modbus TCP Server aktivieren (Standard: false)
# Hinweis: Auf false lassen, wenn Fronius API genutzt wird, um Duplikate in Venus OS zu vermeiden
enable_sunspec = false
sunspec_port = 502

# Phasenanzahl des Wechselrichters (1 = 1-phasig z. B. Aurora 3.0/3.6/4.2, 3 = 3-phasig)
phase_count = 1

# Abfrage-Intervall über RS485 in Sekunden
poll_interval_sec = 2

# Name im Victron Venus OS / VRM Portal
custom_name = PowerOne Aurora 3.0

# Nennleistung der PV-Anlage in Watt
pv_power_watt = 3000
```

---

## 🚦 Installation & Systemd-Dienst einrichten (Autostart)

Damit das Programm automatisch beim Booten startet und dauerhaft im Hintergrund läuft:

### 1. Verzeichnis anlegen & Dateien ablegen
```bash
# Zielordner erstellen
sudo mkdir -p /opt/powerone_fronius

# Binary und Konfigurationsdatei kopieren
sudo cp powerone_fronius /opt/powerone_fronius/
sudo cp powerone_fronius.conf /opt/powerone_fronius/

# Ausführungsrechte für das Binary setzen
sudo chmod +x /opt/powerone_fronius/powerone_fronius
```

### 2. Systemd-Service installieren und aktivieren
```bash
# Service-Datei nach /etc/systemd/system kopieren
sudo cp powerone_fronius.service /etc/systemd/system/

# Systemd neu laden
sudo systemctl daemon-reload

# Autostart beim Booten aktivieren
sudo systemctl enable powerone_fronius

# Dienst sofort starten
sudo systemctl start powerone_fronius
```

### 3. Dienst-Status & Live-Logs prüfen
```bash
# Aktuellen Status anzeigen
sudo systemctl status powerone_fronius

# Live-Logs mitverfolgen (Journalctl)
sudo journalctl -u powerone_fronius -f
```

### 4. Dienst steuern (Neustart / Stopp)
```bash
# Dienst neu starten (z. B. nach Änderung der Konfiguration)
sudo systemctl restart powerone_fronius

# Dienst stoppen
sudo systemctl stop powerone_fronius
```

---

## 🌐 Anbindung & Konfiguration in Victron Venus OS

1. Öffne die **Victron Remote Console** (oder das GX Touch Display).
2. Gehe zu **Einstellungen ➔ PV-Wechselrichter ➔ Erkannte PV-Wechselrichter**.
3. Falls er nicht automatisch per Auto-Scan gefunden wird:
   * Klicke auf **IP-Adresse hinzufügen**.
   * Gib die IP-Adresse des Raspberry Pi ein (Port 80 wird standardmäßig genutzt).
4. **Phase & Position konfigurieren**:
   * Gehe in die **Geräteliste ➔ [Dein PV-Wechselrichter] ➔ Setup**.
   * **Phase:** Wähle die Phase aus, an der der Wechselrichter physikalisch angeschlossen ist (**L1**, **L2** oder **L3**).
   * **Position:** Wähle **AC-Eingang 1 (AC-In)** (Standard vor dem MultiPlus) oder **AC-Ausgang 1 (AC-Out)** (am Notstromausgang des MultiPlus).
5. **Fertig!** Der Wechselrichter liefert Live-Erträge in das Victron Dashboard, die Phasenanzeige und das VRM Portal.

---

## 📊 Live Web-Dashboard & API Endpunkte

Öffne im Browser: `http://<IP-des-Raspberry-Pi>/` (oder Port 8080, falls konfiguriert)

Dort siehst du ein Übersichts-Dashboard mit:
- Aktueller AC-Leistung (W)
- Gesamtertrag (kWh) & Tagesertrag (kWh)
- AC Spannung, Strom, Frequenz
- DC String 1 & String 2 Spannungen und Ströme
- Wechselrichter-Temperatur & Online/Nachtmodus Status

### Emulierte Fronius Solar API v1 Endpunkte:
- `GET /solar_api/v1/GetActiveDeviceInfo.cgi?DeviceClass=Inverter`
- `GET /solar_api/v1/GetActiveDeviceInfo.cgi?DeviceClass=System`
- `GET /solar_api/v1/GetInverterInfo.cgi`
- `GET /solar_api/v1/GetLoggerInfo.cgi`
- `GET /solar_api/v1/GetInverterRealtimeData.cgi?Scope=Device&DeviceId=1&DataCollection=CommonInverterData`
- `GET /solar_api/v1/GetInverterRealtimeData.cgi?Scope=Device&DeviceId=1&DataCollection=3PInverterData`
- `GET /solar_api/v1/GetInverterRealtimeData.cgi?Scope=System`

