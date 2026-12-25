<p align="center">
  <img src="Logo/klein.png" alt="BambuTagger" width="220">
</p>

<h1 align="center">BambuTagger-BuddySearch</h1>

<p align="center">
  <strong>Spulensuche mit WS2812B-LED-Markierung für den Spulenschrank</strong><br>
  ESP32-S3 · 4 Reihen × 5 Spalten · 2 Pixel pro Spule · React-Web-UI · Bambuddy-Anbindung
</p>

---

## Was macht BuddySearch?

BambuTagger-BuddySearch verbindet sich mit deinem **Bambuddy**-Backend, liest den Spulenbestand inklusive Lagerort ein und lässt dich nach Spulen suchen. Gefundene Spulen werden am **WS2812B-LED-Band** im Spulenschrank markiert und zusätzlich in der Web-Oberfläche im Schrankraster hervorgehoben.

Die Position einer Spule kommt aus Bambuddy im Format:

```text
Billy-01 Row 4 Col 1
│        │   │   └─ Spalte (1-basiert)
│        │   └───── Zeile (1-basiert)
│        └───────── Row / Col Schlüsselwörter
└────────────────── Regalname (in den Einstellungen konfigurierbar, Standard: Billy-01)
```

## Hardware & Verdrahtung

| Bauteil | Empfehlung |
| --- | --- |
| MCU | ESP32-S3 (4 MB Flash, z. B. DevKitC-1) |
| LED-Streifen | WS2812B, 5 V, **40 LEDs** (4 × 5 × 2) |
| LED-Daten | Standard **GPIO 16** (im Web-UI änderbar) |
| Stromversorgung | 5-V-Netzteil passend zur LED-Anzahl (bis zu 60 mA pro LED bei voller Weißlast) |

```text
ESP32-S3 GPIO16 ────── LED-Streifen DIN
ESP32-S3 GND    ────── LED-Streifen GND
5-V-Netzteil +  ────── LED-Streifen VCC
5-V-Netzteil GND ───── GND (gemeinsame Masse mit ESP32!)
```

> [!WARNING]
> Den LED-Streifen nicht direkt aus dem ESP32 versorgen. Bei 40 LEDs können bei voller Helligkeit ca. 2,4 A fließen.

### LED-Zuordnung (Zickzack)

Der Streifen startet **oben links** und läuft reihenweise im Zickzack:

```text
Reihe 1 (links → rechts):  R1C1  R1C2  R1C3  R1C4  R1C5
Reihe 2 (rechts → links):  R2C5  R2C4  R2C3  R2C2  R2C1
Reihe 3 (links → rechts):  R3C1  R3C2  R3C3  R3C4  R3C5
Reihe 4 (rechts → links):  R4C5  R4C4  R4C3  R4C2  R4C1
```

Jede Spule belegt **2 aufeinanderfolgende Pixel**. Für Zeile `r` (1-basiert) und Spalte `c` (1-basiert) gilt:

```text
Spalte in Reihe r:  c' = (r ist ungerade) ? c - 1 : cols - c
Zellenindex:        z = (r - 1) * cols + c'
Erster LED-Index:   i = z * pixels_per_spool
```

Beispiel: `Billy-01 Row 2 Col 5` → `i = (1 * 5 + 0) * 2 = 10` (LED 10 und 11, nullbasiert).
`Billy-01 Row 4 Col 1` → `i = (3 * 5 + 4) * 2 = 38` (LED 38 und 39).

## Erste Einrichtung

1. Firmware flashen (`pio run -e esp32s3 -t upload --upload-port COMx`).
2. Nach dem ersten Start (oder Werksreset) öffnet das Gerät den Hotspot:
   - **WLAN:** `BambuTagger-BuddySearch`
   - **Passwort:** `987654321`
   - **Adresse:** `http://192.168.4.1`
3. Unter **Einstellungen → Netzwerk** dein Heim-WLAN und optional einen eigenen Hostnamen eintragen und speichern. Das Gerät startet neu.
4. Danach ist es unter `http://bambutagger-buddysearch.local` (bzw. deinem Hostnamen) oder seiner IP erreichbar.
5. Unter **Einstellungen → Bambuddy** eintragen:
   - **Bambuddy-Adresse:** z. B. `http://192.168.1.100:8000`
   - **API-Key:** aus Bambuddy (Einstellungen → API-Key)
   - **Regalname:** z. B. `Billy-01`
   - **Reihen / Spalten / Pixel pro Spule:** standardmäßig `4 / 5 / 2`
6. **LED-Band:** Daten-GPIO (Standard `16`), Helligkeit, Markierungsfarbe und Pulsieren einstellen.

## Suche

Im Reiter **Spulensuche** kann nach beliebigen Begriffen gesucht werden – alle Suchbegriffe müssen vorkommen:

- Material / Subtyp (`PLA`, `PETG Basic`, `Matte`)
- Marke (`Sunlu`, `Creality`, …)
- Farbname / Hex (`Gray`, `572C0F`)
- Spulennummer (`#25` oder `25`)
- Position (`Row 4 Col 1`, `Billy-01`, `Row 2`)

Gefundene Spulen werden am LED-Streifen (2 Pixel je Spule) in der Markierungsfarbe pulsierend hervorgehoben und im Schrankraster der Web-UI markiert. Die Suche bleibt aktiv, bis eine neue Suche gestartet oder geleert wird. Der Bestand wird automatisch alle 30 Sekunden von Bambuddy aktualisiert (zusätzlich manuell über „Bestand aktualisieren“).

## Web-UI-Funktionen

| Seite | Funktionen |
| --- | --- |
| **Spulensuche** | Suchfeld, 4×5-Schrankraster, LED-Streifen-Vorschau in Zickzack-Reihenfolge, Trefferliste mit Position |
| **Einstellungen** | Bambuddy-URL/API-Key/Regalname/Geometrie, LED-Pin/Helligkeit/Farbe/Puls, WLAN-Scan, Hostname, Hotspot |
| **Firmware** | Geräteinfo, OTA-Firmware-Upload, Systemprotokoll, Neustart, Werkseinstellungen |

Demo-Modus: `http://<adresse>/?demo=1` oder automatisch, wenn kein Gerät erreichbar ist.

## REST-API

| Methode | Pfad | Beschreibung |
| --- | --- | --- |
| GET | `/api/meta` | Geräteinfo (Name, Version, Chip, MAC, Heap …) |
| GET | `/api/status` | Netzwerk, Spulenbestand, aktive Suche, LED-Konfiguration, OTA-Status |
| GET | `/api/config` | Konfiguration (API-Key nur als `apiKeySet`) |
| GET | `/api/logs` | Systemprotokoll |
| POST | `/api/search` | `{"query":"..."}` – Suche ausführen, Antwort = Status |
| POST | `/api/search/clear` | Suche beenden / LEDs aus |
| POST | `/api/inventory/refresh` | Bestand sofort von Bambuddy laden |
| PUT | `/api/config/bambuddy` | Bambuddy-URL, API-Key, Regalname, Reihen, Spalten, Pixel/Spule |
| PUT | `/api/config/led` | LED-Pin, Helligkeit (0–100), Farbe (`#RRGGBB`), Puls |
| PUT | `/api/config/wifi` | WLAN-Zugang, Hostname, Hotspot-Einstellungen (Neustart) |
| POST | `/api/wifi/scan` | WLAN-Scan |
| POST | `/api/ota` | Firmware-Upload (multipart Feld `firmware`) |
| POST | `/api/system/reboot` | Neustart |
| POST | `/api/system/reset` | Werkseinstellungen (`{"confirm":"RESET"}`) |

## Selbst bauen

Voraussetzungen: PlatformIO (`pio`) und Node.js.

```bash
cd web
npm install
npm run build
cd ..
python scripts/embed_web.py
pio run -e esp32s3
```

Die Firmware liegt unter `.pio/build/esp32s3/firmware.bin` und kann über die Weboberfläche (Firmware-Seite) per OTA aktualisiert werden.

## Projektstruktur

```text
src/
  main.cpp            Setup, Loop, periodischer Bambuddy-Abruf
  Settings.*          Konfiguration in LittleFS (/settings.json)
  NetworkManager.*    WLAN, Hotspot-Fallback, mDNS, WLAN-Scan
  Inventory.*         Bambuddy-API, Lagerort-Parser, Suche, LED-Mapping
  BuddyLeds.*         WS2812B-Ansteuerung (2 Pixel/Spule, Pulsieren)
  web_server.*        REST-API, OTA, Captive Portal, Asset-Auslieferung
  web_assets.*        eingebettete Web-UI (generiert)
web/                  React + Vite Web-Oberfläche
scripts/
  embed_web.py        bettet web/dist gzip-komprimiert in die Firmware ein
  version.py          erzeugt src/build_version.h aus Git-Tag/Umgebung
partitions.csv        4-MB-Partitionierung (2 × 1,5 MB OTA + LittleFS)
```
