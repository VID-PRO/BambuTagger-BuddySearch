<p align="center">
  <img src="Logo/klein.png" alt="BambuTagger" width="220">
</p>

<h1 align="center">BambuTagger-BuddySearch</h1>

<p align="center">
  <strong>Spulensuche mit WS2812B-LED-Markierung f&uuml;r den Spulenschrank</strong><br>
  Sunton ESP32-8048S043 mit Touch-Display im SpoolBuddy-Design &middot; Headless-Variante f&uuml;r ESP32-S3 N16R8 &middot; bis zu 4 Regale mit eigenem Raster &middot; React-Web-UI &middot; Bambuddy &middot; GitHub-OTA
</p>

---

## Screenshots

<table>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screenshots/search.png"><img src="docs/screenshots/search.png" alt="Spulensuche mit Schrankraster, LED-Vorschau und Trefferliste" width="420"></a><br>
      <sub><b>Spulensuche</b> &ndash; Schrankraster, LED-Vorschau und Trefferliste (Demo-Modus)</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/screenshots/settings.png"><img src="docs/screenshots/settings.png" alt="Einstellungen mit Regalname, Reihen, Spalten, Pixel pro Spule und GPIO je Regal" width="420"></a><br>
      <sub><b>Regale &amp; Raster</b> &ndash; Regalname, Reihen, Spalten, Pixel pro Spule und GPIO pro Regal</sub>
    </td>
  </tr>
  <tr>
    <td align="center" colspan="2">
      <a href="docs/screenshots/firmware.png"><img src="docs/screenshots/firmware.png" alt="Firmware-Seite mit GitHub-Release-Pr&uuml;fung und Ein-Klick-OTA-Update" width="620"></a><br>
      <sub><b>Firmware &amp; GitHub-OTA</b> &ndash; neuestes Release pr&uuml;fen und Firmware direkt vom Ger&auml;t installieren</sub>
    </td>
  </tr>
</table>

---

## Was macht BuddySearch?

BambuTagger-BuddySearch verbindet sich mit deinem **Bambuddy**-Backend, liest den Spulenbestand inklusive Lagerort ein und l&auml;sst dich nach Spulen suchen. Gefundene Spulen werden am **WS2812B-LED-Band** im Spulenschrank markiert und zus&auml;tzlich auf dem Touch-Display sowie in der Web-Oberfl&auml;che im Schrankraster hervorgehoben.

Die Position einer Spule kommt aus Bambuddy im Format:

```text
Billy-01 Row 4 Col 1
|        |   |   +-- Spalte (1-basiert, Spalte des Regals)
|        |   +------ Zeile (1-basiert, Reihe des Regals)
|        +---------- Row / Col Schluesselwoerter
+------------------- Regalname (pro Regal konfigurierbar, Standard: Billy-01)
```

Das **Location-Format ist frei anpassbar** (Web-UI unter **Einstellungen -> Bambuddy ->
Location-Format** bzw. `PUT /api/config/bambuddy` mit `locationFormat`):

- Platzhalter: `{shelf}`, `{row}`, `{col}` &ndash; jeder genau einmal.
- Reihenfolge, Trennzeichen und feste Texte sind frei w&auml;hlbar; Gro&szlig;-/
  Kleinschreibung und zus&auml;tzliche Leerzeichen spielen keine Rolle.
  `{row}` und `{col}` sind 1-basiert (1&ndash;999).
- Standard: `{shelf} Row {row} Col {col}` (passt z.&nbsp;B. auf
  `Billy-01 Row 4 Col 1`, `billy-01 row4 col3` usw.).
- Beispiele: `{shelf}/{row}/{col}` &rarr; `Billy-01/4/3`,
  `Regal {shelf} Reihe {row} Spalte {col}`, `{row}-{col}@{shelf}` &rarr; `4-3@Billy-01`.
- Nach dem Speichern wird der bereits geladene Bestand sofort lokal neu ausgewertet,
  ohne erneuten Bambuddy-Abruf.

## Hardware

| Bauteil | Empfehlung |
| --- | --- |
| Board (Touch-Variante) | **Sunton ESP32-8048S043** (ESP32-S3, 16 MB Flash, 8 MB OPI-PSRAM, 4,3&quot; 800&times;480 RGB-Display, GT911-Touch) |
| Board (Headless-Variante) | **ESP32-S3 N16R8** (nacktes Modul/Dev-Board wie beim Gateway: 16 MB Flash, 8 MB OPI-PSRAM, **kein Display/Touch**, Bedienung nur &uuml;ber Web-UI) |
| LED-Streifen | WS2812B, 5 V, **pro Regal individuell**: Standard 4 &times; 5 &times; 2 = **40 LEDs** |
| Regale | bis zu **4 Regale**, jedes mit eigenem LED-Streifen, eigenem Daten-GPIO und **eigenem Raster** (Reihen, Spalten, Pixel pro Spule) |
| Statusanzeige | Touch-Variante: Display (SpoolBuddy-Header + Statusleiste); Headless: Onboard-WS2812B (GPIO 48) + Web-UI; keine externe Status-LED |
| Stromversorgung | 5-V-Netzteil passend zur LED-Anzahl (bis zu 60 mA pro LED bei voller Wei&szlig;last) |

> [!NOTE]
> Es gibt zwei Firmware-Varianten mit identischer Web-UI, REST-API, LED-/Regalsteuerung, Inventar-Suche und GitHub-OTA: die **Touch-Variante** f&uuml;r den Sunton ESP32-8048S043 (`esp32-8048s043`) und die **Headless-Variante** f&uuml;r ein ESP32-S3-N16R8-Modul (`esp32-s3-headless`). Details zur Headless-Variante stehen [unten](#headless-variante-esp32-s3-n16r8).

### Freie GPIOs am Sunton ESP32-8048S043

Display, Touch, PSRAM und UART belegen fast alle GPIOs. F&uuml;r LED-Streifen bleiben nutzbar:

| GPIO | Hinweis |
| --- | --- |
| **17** | Header P3/P4, frei &ndash; Standard **Regal 1** |
| **18** | Header P3/P4, frei (R17 zum GT911-INT ist ab Werk offen) &ndash; Standard **Regal 2** |
| **11** | P2 / microSD MOSI &ndash; Standard **Regal 3** (SD-Slot dabei nicht verwenden) |
| **12** | P2 / microSD SCLK &ndash; Standard **Regal 4** (SD-Slot dabei nicht verwenden) |
| **13** | P2 / microSD MISO &ndash; frei, optional f&uuml;r ein weiteres LED-Projekt (SD-Slot dabei nicht verwenden) |
| **10** | microSD CS (nicht herausgef&uuml;hrt, nur mit L&ouml;tpad) |

> [!IMPORTANT]
> Die GPIOs 10&ndash;13 teilen sich den microSD-Slot. BuddySearch nutzt die SD-Karte nicht; bitte keine SD-Karte einsetzen, w&auml;hrend LED-Streifen auf 10&ndash;13 betrieben werden. Display-, Touch-, UART- und PSRAM-Pins sowie doppelte GPIOs werden in der Web-Oberfl&auml;che abgelehnt. Erlaubt sind **10, 11, 12, 13, 17, 18**.

### Verdrahtung (Standardbelegung)

```text
ESP32-S3 GPIO 17 -------- LED-Streifen Regal 1 (Billy-01) DIN
ESP32-S3 GPIO 18 -------- LED-Streifen Regal 2 (Billy-02) DIN
ESP32-S3 GPIO 11 -------- LED-Streifen Regal 3 (Billy-03) DIN
ESP32-S3 GPIO 12 -------- LED-Streifen Regal 4 (Billy-04) DIN

ESP32-S3 GND ------------ LED-Streifen GND (gemeinsame Masse!)
5-V-Netzteil + ---------- LED-Streifen VCC (5 V)
5-V-Netzteil GND -------- LED-Streifen GND / ESP32-S3 GND
```

> [!WARNING]
> Die LED-Streifen nicht direkt aus dem ESP32 versorgen. Pro 40-LED-Streifen k&ouml;nnen bei voller Helligkeit ca. 2,4 A flie&szlig;en. F&uuml;r lange Datenleitungen einen 3,3-V-auf-5-V-Pegelwandler (z.&nbsp;B. 74AHCT125) und einen 330-&Omega;-Widerstand in der Datenleitung verwenden.

## Variables Raster pro Regal

Jedes Regal hat ein **eigenes Raster** aus:

| Feld | Bedeutung | Wertebereich | Standard |
| --- | --- | --- | --- |
| `rows` | Reihen (Zeilen) im Regal | 1&ndash;12 | 4 |
| `cols` | Spalten im Regal | 1&ndash;12 | 5 |
| `pixelsPerSpool` | LEDs/Pixel pro Spule | 1&ndash;8 | 2 |
| `pin` | Daten-GPIO des LED-Streifens | 10, 11, 12, 13, 17, 18 | 17 / 18 / 11 / 12 |

- Maximal **300 LEDs pro Regal** (`rows &times; cols &times; pixelsPerSpool`).
- Die LED-Anzahl pro Regal ergibt sich aus seinem eigenen Raster; die Regale m&uuml;ssen nicht gleich gro&szlig; sein.
- Die Helligkeit, Markierungsfarbe und das Pulsieren gelten gemeinsam f&uuml;r alle LED-Streifen.
- &Auml;nderungen an Regalname, GPIO oder Raster werden gespeichert und der Spulenbestand neu geladen; die Regal-Zuordnung `Billy-01 Row 4 Col 1` wird gegen das Raster des jeweiligen Regals gepr&uuml;ft.

### LED-Zuordnung (Zickzack, pro Regal)

Jeder Streifen startet **oben links** und l&auml;uft reihenweise im Zickzack. F&uuml;r Regal `s` mit `rows_s`, `cols_s` und `pixelsPerSpool_s` gilt:

```text
Reihe 1 (links -> rechts):  R1C1  R1C2  ...  R1C(cols_s)
Reihe 2 (rechts -> links):  R2C(cols_s)  ...  R2C1
Reihe 3 (links -> rechts):  R3C1  ...  R3C(cols_s)
...
```

F&uuml;r Zeile `r` (1-basiert) und Spalte `c` (1-basiert) auf Regal `s`:

```text
c' = (r ist ungerade) ? c - 1 : cols_s - c
z  = (r - 1) * cols_s + c'
LED-Index (0-basiert) = z * pixelsPerSpool_s
```

Beispiele mit Standardraster (4&times;5, 2 Pixel/Spule):

- `Billy-01 Row 1 Col 2` &rarr; `z = 0*5 + 1 = 1` &rarr; LEDs 2 und 3 (0-basiert: 2, 3)
- `Billy-01 Row 2 Col 5` &rarr; `z = 1*5 + 0 = 5` &rarr; LEDs 10 und 11 (0-basiert)
- `Billy-01 Row 4 Col 1` &rarr; `z = 3*5 + 4 = 19` &rarr; LEDs 38 und 39 (0-basiert)

Bei abweichendem Regal-Raster (z.&nbsp;B. Regal 2 mit 3 Reihen &times; 4 Spalten &times; 3 Pixel) werden die Indizes entsprechend mit `rows_2`, `cols_2` und `pixelsPerSpool_2` berechnet.

## Headless-Variante (ESP32-S3 N16R8)

F&uuml;r den Betrieb ohne Display/Touch gibt es die Build-Umgebung
`esp32-s3-headless`:

- **Hardware:** nacktes ESP32-S3-**N16R8**-Modul (16 MB QIO-Flash, 8 MB
  OPI-/Octal-PSRAM), z.&nbsp;B. ein ESP32-S3-DevKit bzw. Modul wie beim
  Gateway. Es werden **kein Display, kein Touch-Controller und kein
  LovyanGFX/LVGL** ben&ouml;tigt; der komplette UI-/Display-Code wird nicht
  einkompiliert (kleinere Firmware, ~1,2 MB App statt ~1,7 MB).
- **Funktionen:** identische Web-UI, REST-API, WLAN-Hotspot-Fallback, bis zu
  4 Regale mit eigenem LED-Streifen/Raster, LED-Optionen, Inventar-Suche,
  SpoolBuddy-Weiterleitung und GitHub-OTA wie die Display-Variante.
  Konfiguration und Bedienung laufen ausschlie&szlig;lich &uuml;ber die
  Web-UI (`http://<hostname>.local` bzw. `http://192.168.4.1` im Hotspot-Modus).
- **LED-GPIOs:** erlaubt sind **10, 11, 12, 13, 14, 17, 18**; die
  Standardregale nutzen **10, 11, 12, 13** (Regal 1 = 10, Regal 2 = 11,
  Regal 3 = 12, Regal 4 = 13). Beim nackten Modul sind diese Pins frei;
  gemeinsame Masse, 5-V-LED-Versorgung und Pegelwandler gelten genauso wie
  oben beschrieben. Die Web-UI zeigt die erlaubten GPIOs passend zur
  Firmware-Variante an.
- **Onboard-Status-LED:** Die Headless-Firmware nutzt die onboard WS2812B des
  ESP32-S3-DevKitC-1 auf **GPIO 48** als Statusanzeige (Build-Flags
  `BUDDYSEARCH_STATUS_LED_PIN=48`, `BUDDYSEARCH_STATUS_LED_BRIGHTNESS=20` in
  `platformio.ini`; f&uuml;r andere Boards Pin anpassen oder Define entfernen).
  Farben:
  - **Orange** solid: Boot/Start
  - **Wei&szlig;** schnell blinkend: OTA-Update l&auml;uft
  - **Blau** atmend: Hotspot-/Setup-Modus (noch kein Heim-WLAN konfiguriert)
  - **Amber** langsam blinkend: Heim-WLAN konfiguriert, Verbindung wird aufgebaut
  - **Cyan** solid: WLAN verbunden, Bambuddy noch nicht konfiguriert (oder Inventar noch nicht geladen)
  - **Blau** schnell blinkend: Inventar wird von Bambuddy geladen
  - **Violett** langsam blinkend: Bambuddy nicht erreichbar / Inventarfehler
  - **Gr&uuml;n** solid: alles verbunden und Bestand geladen
- **Flashen:** `pio run -e esp32-s3-headless -t upload --upload-port COMx`
  oder das Factory-Image `BambuTagger-BuddySearch-headless.bin` per esptool ab
  Offset `0x0`. F&uuml;r OTA/Web-Upload hei&szlig;t das App-Image
  `BambuTagger-BuddySearch-headless-ota.bin`.
- **OTA:** Die Headless-Firmware w&auml;hlt beim GitHub-OTA automatisch nur das
  Headless-OTA-Image aus (nie die Display-Firmware). Ein Display-OTA-Overlay
  gibt es mangels Display nicht; Update-Status und Fortschritt stehen in der
  Web-UI.

## Touch-Display (800&times;480) im SpoolBuddy-Design

> [!NOTE]
> Dieser Abschnitt gilt nur f&uuml;r die Display-Variante (`esp32-8048s043`).
> Die Headless-Variante hat kein Display/Touch und wird komplett &uuml;ber die
> Web-UI bedient.

Die lokale LVGL-Oberfl&auml;che verwendet dasselbe Design wie **BambuTagger-SpoolBuddy**:

- Header mit BambuTagger-Logo, Seitentitel und Status-Icons (WLAN, Bambuddy, LED-Band)
- Statusleiste mit LED-Punkt und Meldung (z.&nbsp;B. &bdquo;System bereit &ndash; 14 Spulen, 4 im Schrank&ldquo;)
- Karten in `#2D2D2D` auf `#1A1A1A`, Bambu-Gr&uuml;n `#00C64D` / `#00AE42`, Rahmen `#3D3D3D`
- Untere Navigation mit Icon und Label (Suche, Status, Netzwerk), aktiver Tab gr&uuml;n auf Seitenhintergrund

| Reiter | Funktionen |
| --- | --- |
| **LED** | Helligkeit (Slider), Markierungsfarbe (8 Presets), Schalter **LED in Spulenfarbe**, Puls-Schalter, Übersicht aller aktiven LED-Streifen mit GPIO/Raster/LED-Anzahl |
| **Netzwerk** | WLAN-Einrichtung direkt am Display (SSID, Passwort, Hostname per Tastatur-Modal), WLAN-Scan mit antippbarer Netzliste, Speichern & Neustart; aktuelle Verbindung, IP, Signal, Web-UI, Hotspot |
| **Suche** | Suchfeld mit Lupen-Fragezeichen-Icon, Regal-Filter-Pills mit Trefferzahl, Schrankraster des gewählten Regals mit dessen eigenem Raster, LED-Streifen-Vorschau, Trefferliste |

Such-Tastatur und WLAN-Felder nutzen dasselbe SpoolBuddy-Bottom-Sheet: halbtransparenter Hintergrund, Eingabefeld und eine eigene Tastatur mit 5 Reihen (Ziffern, A&ndash;Z, Sonderzeichen, Shift, Clear, Space, Done) &ndash; feste H&ouml;he 238&nbsp;px, vollst&auml;ndig innerhalb des 480-px-Displays.

**LED-Optionen auf dem Display:** Im Reiter **LED** lassen sich Helligkeit, Markierungsfarbe, Pulsieren und die Option **LED in Spulenfarbe** direkt per Touch &auml;ndern. Ist &bdquo;LED in Spulenfarbe&ldquo; aktiv, leuchtet jede gefundene Spule in ihrer eigenen Filamentfarbe (`colorHex` aus Bambuddy) statt in der globalen Markierungsfarbe &ndash; auch die LED-Vorschau und das Schrankraster zeigen dann die Spulenfarbe. &Auml;nderungen werden sofort gespeichert.

**WLAN auf dem Display:** Im Reiter **Netzwerk** k&ouml;nnen WLAN-Name, Passwort und Hostname direkt am Touchscreen eingegeben werden. &bdquo;WLAN suchen&ldquo; startet einen asynchronen Scan und zeigt die gefundenen Netze mit Signalst&auml;rke in einer antippbaren Liste. Ein leeres Passwortfeld beh&auml;lt das bisher gespeicherte Passwort. &bdquo;Speichern&ldquo; &uuml;bernimmt die Einstellungen und startet das Ger&auml;t neu.

**Header-Status:** Oben rechts zeigen zwei Indikatoren WLAN (Symbol) und Bambuddy (Symbol); gr&uuml;n = verbunden, gelb = Warnung/l&auml;dt, rot = Fehler, grau = inaktiv.

**Automatische Regalauswahl:** Sobald eine Suche Treffer liefert (oder der Bestand neu geladen wird), zeigt das Display automatisch das Regal mit den **meisten Treffern** an. Ein manueller Tipp auf ein anderes Regal bleibt bis zur n&auml;chsten Suche bzw. zum n&auml;chsten Bestands-Refresh erhalten.

Display- und Touch-Treiber (LovyanGFX, GT911, LVGL 9.5) sowie die Touch-Kalibrierung werden mit **BambuTagger-Console** geteilt. Eine dort gespeicherte Touch-Kalibrierung wird automatisch weiterverwendet; fehlt sie, startet beim ersten Boot der Kalibrier-Assistent. Auch die zuletzt in Console gespeicherten WLAN-Zugangsdaten werden beim ersten Start einmalig &uuml;bernommen.

## Erste Einrichtung

1. Firmware flashen – Touch-Variante (`pio run -e esp32-8048s043 -t upload --upload-port COMx`) oder Headless-Variante (`pio run -e esp32-s3-headless -t upload --upload-port COMx`) – bzw. das passende Factory-Image (`BambuTagger-BuddySearch.bin` oder `BambuTagger-BuddySearch-headless.bin`) per esptool/WebFlasher ab Offset `0x0` schreiben.
2. Nach dem ersten Start (oder Werksreset) &ouml;ffnet das Ger&auml;t den Hotspot:
   - **WLAN:** `BambuTagger-BuddySearch`
   - **Passwort:** `987654321`
   - **Adresse:** `http://192.168.4.1`
3. Unter **Einstellungen -> Netzwerk** dein Heim-WLAN und optional einen eigenen Hostnamen eintragen und speichern. Das Ger&auml;t startet neu.
4. Danach ist es unter `http://bambutagger-buddysearch.local` (bzw. deinem Hostnamen) oder seiner IP erreichbar.
5. Unter **Einstellungen -> Bambuddy** eintragen:
   - **Bambuddy-Adresse:** z.&nbsp;B. `http://192.168.1.100:8000`
   - **API-Key:** aus Bambuddy (Einstellungen -> API-Key)
6. Unter **Einstellungen -> LED-Band & Regale** bis zu 4 Regale konfigurieren:
   - Aktivieren, **Regalname** (Pr&auml;fix aus Bambuddy, z.&nbsp;B. `Billy-01`), **Reihen**, **Spalten**, **Pixel/Spule** und **Daten-GPIO** getrennt pro Regal eintragen.
   - Helligkeit, Markierungsfarbe und Pulsieren gelten gemeinsam f&uuml;r alle Streifen.

## Suche

Gesucht werden kann nach beliebigen Begriffen &ndash; alle Suchbegriffe m&uuml;ssen vorkommen:

- Material / Subtyp (`PLA`, `PETG Basic`, `Matte`)
- Marke (`Sunlu`, `Creality`, ...)
- Farbname / Hex (`Gray`, `572C0F`)
- Spulennummer (`#25` oder `25`)
- Position: `Row 4 Col 1`, `Billy-01 Row 4 Col 1`, `Row 4`, `Col 3`, `row4 col3`

`Row N` und `Col M` werden als echte Positionsfilter gegen das Raster des jeweiligen Regals ausgewertet (nicht als lose Zahlen im Text), damit z.&nbsp;B. `Row 1` nicht versehentlich &uuml;ber die `1` in `Billy-01` alle Spulen trifft.

Gefundene Spulen werden am LED-Streifen ihres Regals (`pixelsPerSpool` Pixel je Spule) in der Markierungsfarbe (oder bei aktiver Option &bdquo;LED in Spulenfarbe&ldquo; in ihrer eigenen Filamentfarbe) pulsierend hervorgehoben. In der Web-UI und auf dem Display wird die passende Zelle im Schrankraster markiert; das Display springt automatisch auf das Regal mit den meisten Treffern. Die Suche bleibt aktiv, bis eine neue Suche gestartet oder geleert wird.

> [!TIP]
> **SpoolBuddy-Integration:** Eine Suche in der Inventar-Seite von BambuTagger-SpoolBuddy (Web-UI oder Touch-Inventory) leitet die gefundenen Spulen-IDs automatisch an alle dort konfigurierten BuddySearch-Geräte weiter (bis zu 8 Geräte, jeweils max. 4 Regale). Jedes BuddySearch markiert nur die Spulen, die auf seinen eigenen konfigurierten Regalen liegen; die leere Suche hebt die Markierung auf allen Geräten wieder auf. Die BuddySearch-Adressen werden in SpoolBuddy unter **System &rarr; BuddySearch** eingetragen (Standard `http://bambutagger-buddysearch.local`). Die BuddySearch-API akzeptiert dafür neben `query` optional auch explizite `ids` (siehe REST-API); explizite Markierungen bleiben über Bestands- und Layout-Aktualisierungen erhalten. Location-Format, LED-Optik (Helligkeit, Markierungsfarbe, Puls, LED in Spulenfarbe) und Regal-Konfiguration (bis zu 4 Regale je Gerät) lassen sich zentral in SpoolBuddy unter **Lagerorte** pflegen, von den Geräten laden und per `PUT /api/config/bambuddy` (Location-Format) sowie `PUT /api/config/led` (LED-Optik + Regale) an alle BuddySearch-Geräte verteilen.

Der Spulenbestand wird **beim Start einmalig** von Bambuddy geladen. Danach wird er nur noch auf Befehl aktualisiert &ndash; &uuml;ber &bdquo;Bestand aktualisieren&ldquo; (Web-UI bzw. Display) oder automatisch nach dem Speichern ge&auml;nderter Regal-/Bambuddy-Einstellungen. Es gibt keinen periodischen 30-Sekunden-Abruf mehr.

## GitHub-OTA & Firmware-Releases

Die Firmware kann direkt aus einem GitHub-Release aktualisiert werden:

1. **Automatischer Release-Build:** Ein Push eines Tags `v*` (z.&nbsp;B. `v1.2.3`) erstellt automatisch ein GitHub-Release und h&auml;ngt die Firmware-Dateien an. Alternativ kann ein Release manuell ver&ouml;ffentlicht werden (dann baut der Workflow die Dateien ebenfalls und l&auml;dt sie ans Release). Jeder Push auf `main`, Pull Requests und manuelle Workflow-Starts erzeugen zus&auml;tzlich das Workflow-Artefakt `BambuTagger-BuddySearch-firmware`.
2. **Release-Dateien:**

| Datei | Verwendung |
| --- | --- |
| `BambuTagger-BuddySearch-ota.bin` | **OTA-Image f&uuml;r die Touch-Display-Variante** (nur App-Partition) &ndash; f&uuml;r GitHub-OTA und Web-Upload |
| `firmware.bin` | gleiches OTA-Image der Display-Variante (Kompatibilit&auml;tsname) |
| `BambuTagger-BuddySearch.bin` | **Factory-Image der Touch-Display-Variante** (Bootloader + Partitionstabelle + `boot_app0` + App, Flash-Offset `0x0`) f&uuml;r USB-Erstinstallation |
| `BambuTagger-BuddySearch-headless-ota.bin` | **OTA-Image f&uuml;r die Headless-Variante** (ESP32-S3 N16R8, nur App-Partition) |
| `BambuTagger-BuddySearch-headless.bin` | **Factory-Image der Headless-Variante** (Bootloader + Partitionstabelle + `boot_app0` + App, Flash-Offset `0x0`) f&uuml;r USB-Erstinstallation |

3. **Update am Ger&auml;t:** Web-UI -> **Firmware** -> **Erneut pr&uuml;fen** -> **Version ... installieren**. Das Ger&auml;t l&auml;dt das OTA-Image vom neuesten GitHub-Release (`VID-PRO/BambuTagger-BuddySearch`), schreibt es in die freie OTA-Partition und startet neu. Die Display-Variante verwendet `BambuTagger-BuddySearch-ota.bin` (Fallback `firmware.bin`), die Headless-Variante ausschlie&szlig;lich `BambuTagger-BuddySearch-headless-ota.bin`. Auf dem Display erscheint ein Fortschritts-Overlay mit Meldung und Balken; die Headless-Variante zeigt den Fortschritt nur in der Web-UI.
4. **Alternativ lokal:** Auf derselben Seite eine `.bin`-Datei (zur jeweiligen Variante passend, also `BambuTagger-BuddySearch-ota.bin` bzw. `BambuTagger-BuddySearch-headless-ota.bin`) per Drag &amp; Drop hochladen. Auf dem Display wird der Fortschritt angezeigt, sofern vorhanden.
5. **Versionierung:** Der Release-Tag wird von `scripts/version.py` als Firmware-Version eingebaut (`v1.2.3` &rarr; `1.2.3`), sodass das Ger&auml;t seinen Versionsstand korrekt meldet und Updates erkennt. Einstellungen in LittleFS bleiben bei OTA-Updates erhalten.

## Web-UI-Funktionen

| Seite | Funktionen |
| --- | --- |
| **Spulensuche** | Suchfeld, Regal-Tabs mit Trefferzahl, Schrankraster mit regalindividuellem Raster, LED-Streifen-Vorschau, Trefferliste mit Position; zeigt automatisch das Regal mit den meisten Treffern |
| **Einstellungen** | Bambuddy-URL/API-Key, **Location-Format** (`{shelf}`, `{row}`, `{col}`); bis zu 4 Regale mit Name, Aktivierung, **Reihen, Spalten, Pixel/Spule, GPIO** einzeln; LED-Helligkeit/Farbe/Puls/**LED in Spulenfarbe**; WLAN-Scan, Hostname, Hotspot |
| **Firmware** | GitHub-Release-Pr&uuml;fung und Ein-Klick-OTA, lokaler Firmware-Upload, Ger&auml;teinfo, Systemprotokoll, Neustart, Werkseinstellungen |

Demo-Modus: `http://<adresse>/?demo=1` oder automatisch, wenn kein Ger&auml;t erreichbar ist.

## REST-API

| Methode | Pfad | Beschreibung |
| --- | --- | --- |
| GET | `/api/meta` | Ger&auml;teinfo (Name, Version, Chip, MAC, Heap ...) |
| GET | `/api/status` | Netzwerk, Spulenbestand, aktive Suche, LED-Konfiguration inkl. Regale/Raster/Anzahl, OTA-Status |
| GET | `/api/config` | Konfiguration (API-Key nur als `apiKeySet`) |
| GET | `/api/logs` | Systemprotokoll |
| POST | `/api/search` | `{"query":"..."}` &ndash; Suche ausf&uuml;hren, Antwort = Status. Optional `{"query":"...","ids":[15,16]}` f&uuml;r explizite Spulen-IDs (SpoolBuddy-Weiterleitung) &ndash; markiert genau diese Spulen; `{"query":"","ids":[]}` leert die Suche |
| POST | `/api/search/clear` | Suche beenden / LEDs aus |
| POST | `/api/inventory/refresh` | Bestand sofort von Bambuddy laden |
| PUT | `/api/config/bambuddy` | Bambuddy-URL, API-Key und `locationFormat` (Platzhalter `{shelf}`, `{row}`, `{col}`) |
| PUT | `/api/config/led` | Helligkeit (0&ndash;100), Farbe (`#RRGGBB`), Puls, `spoolColor` (LED in Spulenfarbe), `shelves:[{name,pin,enabled,rows,cols,pixelsPerSpool}]` |
| PUT | `/api/config/wifi` | WLAN-Zugang, Hostname, Hotspot-Einstellungen (Neustart) |
| POST | `/api/wifi/scan` | WLAN-Scan |
| POST | `/api/ota` | Firmware-Upload (multipart Feld `firmware`, OTA-Image) |
| GET | `/api/ota/check` | Neuestes GitHub-Release pr&uuml;fen (`ok`, `current`, `latest`, `update`, `size`, ggf. `error`) |
| POST | `/api/ota/github` | Neuestes OTA-Image von GitHub laden, schreiben und neu starten |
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

# Touch-Display (Sunton ESP32-8048S043)
pio run -e esp32-8048s043

# Headless (nacktes ESP32-S3-N16R8-Modul: 16 MB Flash, 8 MB OPI-PSRAM, kein Display/Touch)
pio run -e esp32-s3-headless
```

Die Display-Firmware liegt unter `.pio/build/esp32-8048s043/firmware.bin`, die
Headless-Firmware unter `.pio/build/esp32-s3-headless/firmware.bin`. Beide
k&ouml;nnen &uuml;ber die Weboberfl&auml;che (Firmware-Seite) aktualisiert werden.
Die Headless-Variante wird vollst&auml;ndig &uuml;ber die Web-UI eingerichtet
(Hotspot-Fallback mit Captive Portal) und bietet dieselbe REST-API, Regal-/LED-
Steuerung, Inventar-Suche und GitHub-OTA wie die Display-Variante. Im Release
hei&szlig;en die Dateien `BambuTagger-BuddySearch-headless.bin` (Factory) und
`BambuTagger-BuddySearch-headless-ota.bin` (OTA); die Headless-Firmware w&auml;hlt
beim GitHub-OTA gezielt nur das Headless-OTA-Image aus.

## Projektstruktur

```text
src/
  main.cpp            Setup, Loop, LED- und Inventar-Task (Display-Init nur im Touch-Build)
  Settings.*          Konfiguration in LittleFS (/settings.json), Raster pro Regal
  NetworkManager.*    WLAN, Hotspot-Fallback, mDNS, WLAN-Scan
  Inventory.*         Bambuddy-API, Lagerort-Parser, Suche, Platzpruefung je Regal
  BuddyLeds.*         WS2812B-Ansteuerung pro Regal (eigenes Raster, Pulsieren)
  web_server.*        REST-API, lokales OTA, GitHub-OTA, Captive Portal, Assets
  web_assets.*        eingebettete Web-UI (generiert)
  config.h            Display-Konstanten (800x480, Backlight GPIO 2)
  display/            LovyanGFX-RGB-Panel + GT911-Touch + Kalibrierung;
                      backlight.h (No-op-Helfer im Headless-Build)
  ui/
    BuddyUi.*         LVGL-9-Touch-Oberflaeche im SpoolBuddy-Design
                      (im Headless-Build als Inline-No-ops ersetzt)
    logo_small.*      eingebettetes BambuTagger-Logo (Header)
    icon_search_help.* Lupe-mit-Fragezeichen-Icon (Suche)
  lvgl_custom_malloc.c  LVGL-Speicher aus PSRAM (nur Display-Build)
platformio.ini        Envs esp32-8048s043 (Touch) und esp32-s3-headless (N16R8)
include/
  lv_conf.h           LVGL-9.5-Konfiguration (PSRAM-Allocator, Fonts)
web/                  React + Vite Web-Oberflaeche
scripts/
  embed_web.py        bettet web/dist gzip-komprimiert in die Firmware ein
  version.py          erzeugt src/build_version.h aus Git-Tag/Umgebung
docs/screenshots/     Web-UI-Screenshots fuer die README
partitions.csv        16-MB-Partitionierung (2 x 4 MB OTA + 2 MB LittleFS)
.github/workflows/
  firmware.yml        baut OTA-/Factory-Images, Artifact und GitHub-Release
```
