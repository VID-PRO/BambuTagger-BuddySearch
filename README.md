<p align="center">
  <img src="Logo/klein.png" alt="BambuTagger" width="220">
</p>

<h1 align="center">BambuTagger-BuddySearch</h1>

<p align="center">
  <strong>Spulensuche mit WS2812B-LED-Markierung f&uuml;r den Spulenschrank</strong><br>
  Sunton ESP32-8048S043 &middot; 4,3&quot; Touch-Display &middot; bis zu 4 Regale &middot; 4&times;5-Raster &middot; 2 Pixel pro Spule &middot; React-Web-UI &middot; Bambuddy
</p>

---

## Screenshots

<table>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screenshots/search.png"><img src="docs/screenshots/search.png" alt="Spulensuche mit Schrankraster, LED-Vorschau und Trefferliste" width="380"></a><br>
      <sub><b>Spulensuche</b> &ndash; Schrankraster, LED-Vorschau und Trefferliste (Demo-Modus)</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/screenshots/settings.png"><img src="docs/screenshots/settings.png" alt="Einstellungen f&uuml;r Bambuddy, Regale und LED-Band" width="380"></a><br>
      <sub><b>Einstellungen</b> &ndash; Bambuddy, bis zu 4 Regale mit eigenem GPIO und LED-Band</sub>
    </td>
  </tr>
</table>

---

## Was macht BuddySearch?

BambuTagger-BuddySearch verbindet sich mit deinem **Bambuddy**-Backend, liest den Spulenbestand inklusive Lagerort ein und l&auml;sst dich nach Spulen suchen. Gefundene Spulen werden am **WS2812B-LED-Band** im Spulenschrank markiert und zus&auml;tzlich auf dem Touch-Display sowie in der Web-Oberfl&auml;che im Schrankraster hervorgehoben.

Die Position einer Spule kommt aus Bambuddy im Format:

```text
Billy-01 Row 4 Col 1
|        |   |   +-- Spalte (1-basiert)
|        |   +------ Zeile (1-basiert)
|        +---------- Row / Col Schluesselwoerter
+------------------- Regalname (im Web-UI konfigurierbar, Standard: Billy-01)
```

## Hardware

| Bauteil | Empfehlung |
| --- | --- |
| Board | **Sunton ESP32-8048S043** (ESP32-S3, 16 MB Flash, 8 MB OPI-PSRAM, 4,3&quot; 800&times;480 RGB-Display, GT911-Touch) |
| LED-Streifen | WS2812B, 5 V, **40 LEDs pro Regal** (4 &times; 5 &times; 2) |
| Regale | bis zu **4 Regale**, jedes mit eigenem LED-Streifen und eigenem Daten-GPIO |
| Status-LED | optional: externe WS2812B (kein onboard RGB-LED auf dem Sunton-Board); Display zeigt den Status zus&auml;tzlich an |
| Stromversorgung | 5-V-Netzteil passend zur LED-Anzahl (bis zu 60 mA pro LED bei voller Wei&szlig;last) |

### Freie GPIOs am Sunton ESP32-8048S043

Display, Touch, PSRAM und UART belegen fast alle GPIOs. F&uuml;r LED-Streifen bleiben nutzbar:

| GPIO | Hinweis |
| --- | --- |
| **17** | Header P3/P4, frei &ndash; Standard **Regal 1** |
| **18** | Header P3/P4, frei (R17 zum GT911-INT ist ab Werk offen) &ndash; Standard **Regal 2** |
| **11** | P2 / microSD MOSI &ndash; Standard **Regal 3** (SD-Slot dabei nicht verwenden) |
| **12** | P2 / microSD SCLK &ndash; Standard **Regal 4** (SD-Slot dabei nicht verwenden) |
| **13** | P2 / microSD MISO &ndash; Standard **optionale Status-LED** (deaktiviert) |
| **10** | microSD CS (nicht herausgef&uuml;hrt, nur mit L&ouml;tpad) |

> [!IMPORTANT]
> Die GPIOs 10&ndash;13 teilen sich den microSD-Slot. BuddySearch nutzt die SD-Karte nicht; bitte keine SD-Karte einsetzen, w&auml;hrend LED-Streifen auf 11/12/13 betrieben werden. Display-, Touch-, UART- und PSRAM-Pins werden in der Web-Oberfl&auml;che abgelehnt.

### Verdrahtung

```text
ESP32-S3 GPIO 17 -------- LED-Streifen Regal 1 (Billy-01) DIN
ESP32-S3 GPIO 18 -------- LED-Streifen Regal 2 (Billy-02) DIN
ESP32-S3 GPIO 11 -------- LED-Streifen Regal 3 (Billy-03) DIN
ESP32-S3 GPIO 12 -------- LED-Streifen Regal 4 (Billy-04) DIN
ESP32-S3 GPIO 13 -------- optionale externe Status-LED (WS2812B) DIN

ESP32-S3 GND ------------ LED-Streifen GND (gemeinsame Masse!)
5-V-Netzteil + ---------- LED-Streifen VCC (5 V)
5-V-Netzteil GND -------- LED-Streifen GND / ESP32-S3 GND
```

> [!WARNING]
> Die LED-Streifen nicht direkt aus dem ESP32 versorgen. Pro 40-LED-Streifen k&ouml;nnen bei voller Helligkeit ca. 2,4 A flie&szlig;en. F&uuml;r lange Datenleitungen einen 3,3-V-auf-5-V-Pegelwandler (z.&nbsp;B. 74AHCT125) und einen 330-&Omega;-Widerstand in der Datenleitung verwenden.

### LED-Zuordnung (Zickzack)

Jeder Streifen startet **oben links** und l&auml;uft reihenweise im Zickzack:

```text
Reihe 1 (links -> rechts):  R1C1  R1C2  R1C3  R1C4  R1C5
Reihe 2 (rechts -> links):  R2C5  R2C4  R2C3  R2C2  R2C1
Reihe 3 (links -> rechts):  R3C1  R3C2  R3C3  R3C4  R3C5
Reihe 4 (rechts -> links):  R4C5  R4C4  R4C3  R4C2  R4C1
```

Jede Spule belegt **2 aufeinanderfolgende Pixel**. F&uuml;r Zeile `r` (1-basiert) und Spalte `c` (1-basiert) gilt:

```text
Spalte in Reihe r:  c' = (r ist ungerade) ? c - 1 : cols - c
Zellenindex:        z = (r - 1) * cols + c'
Erster LED-Index:   i = z * pixels_per_spool
```

Beispiel: `Billy-01 Row 2 Col 5` -> `i = (1 * 5 + 0) * 2 = 10` (LED 10 und 11, nullbasiert, auf dem Streifen von Regal 1).
`Billy-01 Row 4 Col 1` -> `i = (3 * 5 + 4) * 2 = 38` (LED 38 und 39).

## Touch-Display (800&times;480)

Das Ger&auml;t bringt eine eigene LVGL-Oberfl&auml;che mit:

| Reiter | Funktionen |
| --- | --- |
| **Suche** | Suchfeld (&ouml;ffnet die Bildschirmtastatur), Regal-Tabs mit Trefferzahl, 4&times;5-Schrankraster, LED-Streifen-Vorschau in Zickzack-Reihenfolge, Trefferliste mit Position |
| **Status** | Bambuddy-Status, Bestand, aktive Suche, Laufzeit, LED-Konfiguration und Treffer pro Regal, Button &bdquo;Bestand aktualisieren&ldquo; |
| **Netzwerk** | WLAN/Modus, IP, Signal, Hostname/mDNS, Hotspot-Daten und Web-UI-Adresse |

Die komplette Konfiguration (WLAN, Bambuddy, Regale/GPIOs, LED-Band, OTA) bleibt in der responsive aufgebauten **Web-UI** unter *Einstellungen*. Auf dem Display &ouml;ffnet ein Tipp auf das Suchfeld eine Vollbild-Suche mit Tastatur; mehrere Begriffe werden wie in der Web-UI per UND kombiniert.

Display- und Touch-Treiber (LovyanGFX, GT911, LVGL 9.5) sowie die Touch-Kalibrierung werden mit **BambuTagger-Console** geteilt. Eine dort gespeicherte Touch-Kalibrierung wird automatisch weiterverwendet; fehlt sie, startet beim ersten Boot der Kalibrier-Assistent. Auch die zuletzt in Console gespeicherten WLAN-Zugangsdaten werden beim ersten Start einmalig &uuml;bernommen.

## Erste Einrichtung

1. Firmware flashen (`pio run -e esp32-8048s043 -t upload --upload-port COMx`).
2. Nach dem ersten Start (oder Werksreset) &ouml;ffnet das Ger&auml;t den Hotspot:
   - **WLAN:** `BambuTagger-BuddySearch`
   - **Passwort:** `987654321`
   - **Adresse:** `http://192.168.4.1`
3. Unter **Einstellungen -> Netzwerk** dein Heim-WLAN und optional einen eigenen Hostnamen eintragen und speichern. Das Ger&auml;t startet neu.
4. Danach ist es unter `http://bambutagger-buddysearch.local` (bzw. deinem Hostnamen) oder seiner IP erreichbar.
5. Unter **Einstellungen -> Bambuddy** eintragen:
   - **Bambuddy-Adresse:** z.&nbsp;B. `http://192.168.1.100:8000`
   - **API-Key:** aus Bambuddy (Einstellungen -> API-Key)
   - **Reihen / Spalten / Pixel pro Spule:** standardm&auml;&szlig;ig `4 / 5 / 2`
6. Unter **Einstellungen -> LED-Band & Regale** bis zu 4 Regale aktivieren, Namen (Pr&auml;fix aus Bambuddy) und GPIOs pr&uuml;fen sowie Helligkeit, Markierungsfarbe und Puls einstellen.
7. Optional eine externe Status-LED aktivieren und ihren GPIO w&auml;hlen.

## Suche

Gesucht werden kann nach beliebigen Begriffen &ndash; alle Suchbegriffe m&uuml;ssen vorkommen:

- Material / Subtyp (`PLA`, `PETG Basic`, `Matte`)
- Marke (`Sunlu`, `Creality`, ...)
- Farbname / Hex (`Gray`, `572C0F`)
- Spulennummer (`#25` oder `25`)
- Position (`Row 4 Col 1`, `Billy-01`, `Row 2`)

Gefundene Spulen werden am LED-Streifen ihres Regals (2 Pixel je Spule) in der Markierungsfarbe pulsierend hervorgehoben. In der Web-UI und auf dem Display wird zus&auml;tzlich die passende Zelle im Schrankraster markiert. Die Suche bleibt aktiv, bis eine neue Suche gestartet oder geleert wird. Der Bestand wird automatisch alle 30 Sekunden von Bambuddy aktualisiert (zudem manuell &uuml;ber &bdquo;Bestand aktualisieren&ldquo;).

## Status-LED (optional, extern)

Das Sunton ESP32-8048S043 hat keine onboard WS2812B. Optional kann eine einzelne WS2812B an einem freien GPIO (Standard GPIO 13) angeschlossen und in der Web-UI aktiviert werden. Sie zeigt:

| Zustand | Anzeige |
| --- | --- |
| Hotspot/Setup (kein WLAN) | Bernstein, langsames Atmen |
| Bestand wird geladen | Blau, schnelles Atmen |
| Bambuddy nicht konfiguriert / nicht erreichbar | Bernstein/Rot, Doppelblinken |
| Suche aktiv, keine Treffer | Rot, Puls |
| Suche aktiv, Treffer vorhanden | Markierungsfarbe, schneller Puls |
| Bereit / verbunden | Gr&uuml;n, sanftes Atmen |
| OTA-Update | Wei&szlig;, schnelles Blinken |

## Web-UI-Funktionen

| Seite | Funktionen |
| --- | --- |
| **Spulensuche** | Suchfeld, Regal-Tabs, Schrankraster, LED-Streifen-Vorschau in Zickzack-Reihenfolge, Trefferliste mit Position |
| **Einstellungen** | Bambuddy-URL/API-Key/Geometrie, bis zu 4 Regale mit Name/GPIO/Aktivierung, LED-Helligkeit/Farbe/Puls, optionale Status-LED, WLAN-Scan, Hostname, Hotspot |
| **Firmware** | Ger&auml;teinfo, OTA-Firmware-Upload (bis 4 MB), Systemprotokoll, Neustart, Werkseinstellungen |

Demo-Modus: `http://<adresse>/?demo=1` oder automatisch, wenn kein Ger&auml;t erreichbar ist.

## REST-API

| Methode | Pfad | Beschreibung |
| --- | --- | --- |
| GET | `/api/meta` | Ger&auml;teinfo (Name, Version, Chip, MAC, Heap ...) |
| GET | `/api/status` | Netzwerk, Spulenbestand, aktive Suche, LED-/Regal-Konfiguration, OTA-Status |
| GET | `/api/config` | Konfiguration (API-Key nur als `apiKeySet`) |
| GET | `/api/logs` | Systemprotokoll |
| POST | `/api/search` | `{"query":"..."}` &ndash; Suche ausf&uuml;hren, Antwort = Status |
| POST | `/api/search/clear` | Suche beenden / LEDs aus |
| POST | `/api/inventory/refresh` | Bestand sofort von Bambuddy laden |
| PUT | `/api/config/bambuddy` | Bambuddy-URL, API-Key, Reihen, Spalten, Pixel/Spule |
| PUT | `/api/config/led` | Helligkeit (0&ndash;100), Farbe (`#RRGGBB`), Puls, `shelves:[{name,pin,enabled}]`, `statusLedEnabled`, `statusLedPin` |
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
pio run -e esp32-8048s043
```

Die Firmware liegt unter `.pio/build/esp32-8048s043/firmware.bin` und kann &uuml;ber die Weboberfl&auml;che (Firmware-Seite) per OTA aktualisiert werden.

## Projektstruktur

```text
src/
  main.cpp            Setup, Loop, Display-Init, LED- und Inventar-Task
  Settings.*          Konfiguration in LittleFS (/settings.json)
  NetworkManager.*    WLAN, Hotspot-Fallback, mDNS, WLAN-Scan
  Inventory.*         Bambuddy-API, Lagerort-Parser, Suche, LED-Mapping
  BuddyLeds.*         WS2812B-Ansteuerung (2 Pixel/Spule, Pulsieren, Status-LED)
  web_server.*        REST-API, OTA, Captive Portal, Asset-Auslieferung
  web_assets.*        eingebettete Web-UI (generiert)
  config.h            Display-Konstanten (800x480, Backlight GPIO 2)
  display/            LovyanGFX-RGB-Panel + GT911-Touch + Kalibrierung
  ui/BuddyUi.*        LVGL-9-Touch-Oberflaeche (Suche, Status, Netzwerk)
include/
  lv_conf.h           LVGL-9.5-Konfiguration (PSRAM-Allocator, Fonts)
web/                  React + Vite Web-Oberflaeche
scripts/
  embed_web.py        bettet web/dist gzip-komprimiert in die Firmware ein
  version.py          erzeugt src/build_version.h aus Git-Tag/Umgebung
partitions.csv        16-MB-Partitionierung (2 x 4 MB OTA + 2 MB LittleFS)
```
