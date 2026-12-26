import { useEffect, useState } from 'react';
import { RefreshCw, Save, Wifi } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card, Slider, TextField, Toggle } from '../components/ui';
import { authLabel } from '../lib/format';
import { useBuddy } from '../lib/store';
import type { ShelfConfig, WifiNetwork } from '../lib/types';

const DEFAULT_ALLOWED_LED_PINS = [10, 11, 12, 13, 17, 18];
const MAX_LEDS_PER_SHELF = 300;

function BambuddyCard() {
  const k = useBuddy();
  const cfg = k.config!.bambuddy;
  const [url, setUrl] = useState(cfg.url);
  const [apiKey, setApiKey] = useState('');
  const [locationFormat, setLocationFormat] = useState(cfg.locationFormat || '{shelf} Row {row} Col {col}');
  const [saving, setSaving] = useState(false);

  useEffect(() => {
    setUrl(cfg.url);
  }, [cfg.url]);

  useEffect(() => {
    if (cfg.locationFormat) setLocationFormat(cfg.locationFormat);
  }, [cfg.locationFormat]);

  const save = async () => {
    setSaving(true);
    try {
      await k.saveBambuddy({
        url: url.trim(),
        apiKey: apiKey.trim() || undefined,
        locationFormat: locationFormat.trim(),
      });
      setApiKey('');
    } finally {
      setSaving(false);
    }
  };

  return (
    <Card
      eyebrow="BAMBUDDY"
      title="Bestand & Verbindung"
      subtitle="Verbindung zu Bambuddy und Zuordnung der Spulenpositionen im Regal."
      action={<Badge tone={cfg.apiKeySet ? 'accent' : 'muted'} dot>{cfg.apiKeySet ? 'API-Key gesetzt' : 'Kein API-Key'}</Badge>}
    >
      <div className="settings-grid">
        <TextField
          label="Bambuddy-Adresse"
          placeholder="http://192.168.1.100:8000"
          value={url}
          onChange={(e) => setUrl(e.target.value)}
          hint="Basis-URL deines Bambuddy-Backends inklusive Port."
          autoComplete="off"
          spellCheck={false}
        />
        <TextField
          label="API-Key"
          type="password"
          placeholder={cfg.apiKeySet ? 'gesetzt – leer lassen zum Behalten' : 'API-Key aus Bambuddy eintragen'}
          value={apiKey}
          onChange={(e) => setApiKey(e.target.value)}
          hint="Wird nur bei Eingabe eines neuen Wertes geändert."
          autoComplete="new-password"
          spellCheck={false}
        />
        <TextField
          label="Location-Format"
          value={locationFormat}
          onChange={(e) => setLocationFormat(e.target.value)}
          placeholder="{shelf} Row {row} Col {col}"
          hint="Platzhalter {shelf}, {row}, {col} (je einmal, 1-basiert). Reihenfolge, Trennzeichen und Texte sind frei wählbar, z. B. {shelf}/{row}/{col} oder {row}-{col}@{shelf}."
          autoComplete="off"
          spellCheck={false}
        />
      </div>
      <p className="field-hint">
        Die Position einer Spule kommt aus Bambuddy im eingestellten <strong>Location-Format</strong> (Standard:{' '}
        <code>{'{shelf} Row {row} Col {col}'}</code>, z. B. <code>Billy-01 Row 4 Col 1</code>). Jedes Regal nutzt
        außerdem sein eigenes Raster (Reihen, Spalten, Pixel pro Spule) unter <strong>LED-Band &amp; Regale</strong>.
      </p>
      <div className="hero-actions">
        <Button icon={<Save size={15} />} onClick={() => void save()} loading={saving}>
          Speichern
        </Button>
        <Button variant="outline" icon={<RefreshCw size={15} />} onClick={() => void k.refreshInventory()}>
          Bestand jetzt laden
        </Button>
      </div>
      {cfg.apiKeySet && (
        <p className="field-hint">
          Der Bestand wird beim Start einmalig geladen und danach nur auf Befehl aktualisiert („Bestand jetzt
          laden“ bzw. „Bestand aktualisieren“).
        </p>
      )}
    </Card>
  );
}

interface ShelfDraft {
  name: string;
  pin: string;
  rows: string;
  cols: string;
  pps: string;
  enabled: boolean;
}

function draftSummary(sh: ShelfDraft): string {
  const r = Number(sh.rows);
  const c = Number(sh.cols);
  const p = Number(sh.pps);
  if (!Number.isInteger(r) || !Number.isInteger(c) || !Number.isInteger(p) || r < 1 || c < 1 || p < 1) {
    return 'Raster unvollständig';
  }
  const leds = r * c * p;
  if (leds > MAX_LEDS_PER_SHELF) return `${r}×${c}×${p} = ${leds} LEDs (zu viele)`;
  return `${r}×${c}×${p} = ${leds} LEDs`;
}

function LedCard() {
  const k = useBuddy();
  const led = k.config!.led;
  const allowedLedPins = led.allowedPins && led.allowedPins.length ? led.allowedPins : DEFAULT_ALLOWED_LED_PINS;
  const [brightness, setBrightness] = useState(led.brightness);
  const [color, setColor] = useState(led.highlightColor);
  const [pulse, setPulse] = useState(led.pulse);
  const [spoolColor, setSpoolColor] = useState(led.spoolColor);
  const [shelves, setShelves] = useState<ShelfDraft[]>(() =>
    led.shelves.map((s) => ({
      name: s.name,
      pin: String(s.pin),
      rows: String(s.rows),
      cols: String(s.cols),
      pps: String(s.pixelsPerSpool),
      enabled: s.enabled,
    })),
  );
  const [saving, setSaving] = useState(false);

  useEffect(() => {
    setBrightness(led.brightness);
    setColor(led.highlightColor);
    setPulse(led.pulse);
    setSpoolColor(led.spoolColor);
    setShelves(
      led.shelves.map((s) => ({
        name: s.name,
        pin: String(s.pin),
        rows: String(s.rows),
        cols: String(s.cols),
        pps: String(s.pixelsPerSpool),
        enabled: s.enabled,
      })),
    );
  }, [led]);

  const updateShelf = (index: number, patch: Partial<ShelfDraft>) => {
    setShelves((prev) => prev.map((s, i) => (i === index ? { ...s, ...patch } : s)));
  };

  const enabledShelves = shelves.filter((s) => s.enabled).length;
  const totalLeds = shelves.reduce((sum, sh) => {
    if (!sh.enabled) return sum;
    const r = Number(sh.rows);
    const c = Number(sh.cols);
    const p = Number(sh.pps);
    if (!Number.isInteger(r) || !Number.isInteger(c) || !Number.isInteger(p)) return sum;
    return sum + r * c * p;
  }, 0);

  const save = async () => {
    if (!/^#[0-9a-fA-F]{6}$/.test(color)) {
      k.toast('Farbe bitte als #RRGGBB eingeben.', 'error');
      return;
    }
    const cleaned: ShelfConfig[] = [];
    const names = new Set<string>();
    const pins = new Set<number>();
    let active = 0;
    for (let i = 0; i < shelves.length; i++) {
      const s = shelves[i];
      const name = s.name.trim();
      const pin = Number(s.pin);
      const rows = Number(s.rows);
      const cols = Number(s.cols);
      const pps = Number(s.pps);
      if (!Number.isInteger(pin) || !allowedLedPins.includes(pin)) {
        k.toast(`Regal ${i + 1}: GPIO muss einer der freien Pins ${allowedLedPins.join(', ')} sein.`, 'error');
        return;
      }
      if (!Number.isInteger(rows) || rows < 1 || rows > 12) {
        k.toast(`Regal ${i + 1}: Reihen müssen zwischen 1 und 12 liegen.`, 'error');
        return;
      }
      if (!Number.isInteger(cols) || cols < 1 || cols > 12) {
        k.toast(`Regal ${i + 1}: Spalten müssen zwischen 1 und 12 liegen.`, 'error');
        return;
      }
      if (!Number.isInteger(pps) || pps < 1 || pps > 8) {
        k.toast(`Regal ${i + 1}: Pixel pro Spule müssen zwischen 1 und 8 liegen.`, 'error');
        return;
      }
      const leds = rows * cols * pps;
      if (leds > MAX_LEDS_PER_SHELF) {
        k.toast(`Regal ${i + 1}: maximal ${MAX_LEDS_PER_SHELF} LEDs pro Regal (${rows}×${cols}×${pps} = ${leds}).`, 'error');
        return;
      }
      if (s.enabled) {
        if (!name) {
          k.toast(`Regal ${i + 1}: Bitte einen Regalnamen eintragen.`, 'error');
          return;
        }
        if (name.length > 31) {
          k.toast(`Regal ${i + 1}: Name darf maximal 31 Zeichen lang sein.`, 'error');
          return;
        }
        const key = name.toLowerCase();
        if (names.has(key)) {
          k.toast(`Regalname „${name}“ wird doppelt verwendet.`, 'error');
          return;
        }
        if (pins.has(pin)) {
          k.toast(`GPIO ${pin} wird bereits von einem anderen Regal verwendet.`, 'error');
          return;
        }
        names.add(key);
        pins.add(pin);
        active++;
      }
      cleaned.push({ name, pin, enabled: s.enabled, rows, cols, pixelsPerSpool: pps });
    }
    if (active === 0) {
      k.toast('Mindestens ein Regal muss aktiviert sein.', 'error');
      return;
    }
    setSaving(true);
    try {
      await k.saveLed({
        brightness,
        highlightColor: color.toUpperCase(),
        pulse,
        spoolColor,
        shelves: cleaned,
      });
    } finally {
      setSaving(false);
    }
  };

  return (
    <Card
      eyebrow="WS2812B"
      title="LED-Band & Regale"
      subtitle="Bis zu 4 Regale mit je einem eigenen WS2812B-Streifen, eigenem GPIO und eigenem Raster."
      action={
        <Badge tone={enabledShelves > 0 && totalLeds <= MAX_LEDS_PER_SHELF ? 'accent' : 'warning'} dot>
          {enabledShelves} {enabledShelves === 1 ? 'Regal' : 'Regale'} · {totalLeds} LEDs
        </Badge>
      }
    >
      <div className="settings-grid">
        <div className="field">
          <span className="field-label">Markierungsfarbe</span>
          <div className="buddy-color-row">
            <input
              type="color"
              className="buddy-color-picker"
              value={color}
              onChange={(e) => setColor(e.target.value.toUpperCase())}
              aria-label="Markierungsfarbe wählen"
            />
            <input
              className="input"
              value={color}
              onChange={(e) => setColor(e.target.value)}
              placeholder="#00E676"
              spellCheck={false}
              autoComplete="off"
            />
          </div>
          <span className="field-hint">
            {spoolColor
              ? 'Wird ignoriert, solange „LED in Spulenfarbe“ aktiv ist.'
              : 'Alle Pixel einer gefundenen Spule leuchten in dieser Farbe.'}
          </span>
        </div>
        <Slider
          label="Helligkeit"
          value={brightness}
          min={0}
          max={100}
          step={1}
          onChange={setBrightness}
          format={(v) => `${v} %`}
          hint="Gilt für alle LED-Streifen gemeinsam."
        />
        <Toggle
          checked={pulse}
          onChange={setPulse}
          label="Fundstellen pulsieren"
          hint="Gefundene Spulen atmen sanft, damit sie im Schrank sofort auffallen."
        />
        <Toggle
          checked={spoolColor}
          onChange={setSpoolColor}
          label="LED in Spulenfarbe"
          hint="Jede gefundene Spule leuchtet in ihrer eigenen Filamentfarbe statt in der Markierungsfarbe."
        />
      </div>

      <div className="buddy-subhead">
        <span className="field-label">Regale · GPIO &amp; Raster</span>
        <p className="field-hint">
          Regalname = Präfix aus Bambuddy (z. B. „Billy-01“ aus „Billy-01 Row 4 Col 1“). Jedes aktive Regal hat einen
          eigenen WS2812B-Streifen, ein eigenes Daten-GPIO und ein eigenes Raster (Reihen × Spalten × Pixel pro Spule,
          maximal {MAX_LEDS_PER_SHELF} LEDs). Erlaubte LED-GPIOs dieses Geräts:{' '}
          <strong>{allowedLedPins.join(', ')}</strong>{' '}
          (Display-Build: 10–13 teilen sich den microSD-Slot, der hier nicht genutzt wird; Headless-Build: zusätzlich
          GPIO 14 frei).
        </p>
      </div>
      <div className="buddy-shelf-list">
        {shelves.map((sh, i) => (
          <div key={i} className={`buddy-shelf-card ${sh.enabled ? 'is-enabled' : ''}`}>
            <div className="buddy-shelf-card-head">
              <label className="buddy-shelf-check">
                <input
                  type="checkbox"
                  checked={sh.enabled}
                  onChange={(e) => updateShelf(i, { enabled: e.target.checked })}
                  aria-label={`Regal ${i + 1} aktivieren`}
                />
                <span>Regal {i + 1}</span>
              </label>
              <span className="buddy-shelf-summary">{draftSummary(sh)}</span>
            </div>
            <div className="buddy-shelf-fields">
              <TextField
                className="buddy-shelf-name"
                label="Regalname"
                value={sh.name}
                onChange={(e) => updateShelf(i, { name: e.target.value })}
                placeholder={`Billy-0${i + 1}`}
                autoComplete="off"
                spellCheck={false}
              />
              <TextField
                label="Reihen"
                type="number"
                min={1}
                max={12}
                value={sh.rows}
                onChange={(e) => updateShelf(i, { rows: e.target.value })}
                autoComplete="off"
              />
              <TextField
                label="Spalten"
                type="number"
                min={1}
                max={12}
                value={sh.cols}
                onChange={(e) => updateShelf(i, { cols: e.target.value })}
                autoComplete="off"
              />
              <TextField
                label="Pixel/Spule"
                type="number"
                min={1}
                max={8}
                value={sh.pps}
                onChange={(e) => updateShelf(i, { pps: e.target.value })}
                autoComplete="off"
              />
              <TextField
                label="Daten-GPIO"
                type="number"
                min={0}
                max={48}
                value={sh.pin}
                onChange={(e) => updateShelf(i, { pin: e.target.value })}
                autoComplete="off"
              />
            </div>
          </div>
        ))}
      </div>

      <div className="hero-actions">
        <Button icon={<Save size={15} />} onClick={() => void save()} loading={saving}>
          LED-Einstellungen speichern
        </Button>
        <span className="muted small">
          {enabledShelves} aktiv · {totalLeds} LEDs gesamt
        </span>
      </div>
    </Card>
  );
}

function NetworkCard() {
  const k = useBuddy();
  const net = k.config!.network;
  const [ssid, setSsid] = useState(net.ssid);
  const [pass, setPass] = useState('');
  const [hostname, setHostname] = useState(net.hostname);
  const [apAlwaysOn, setApAlwaysOn] = useState(net.apAlwaysOn);
  const [apSsid, setApSsid] = useState(net.apSsid);
  const [apPass, setApPass] = useState('');
  const [networks, setNetworks] = useState<WifiNetwork[]>([]);
  const [scanning, setScanning] = useState(false);
  const [saving, setSaving] = useState(false);

  useEffect(() => {
    setSsid(net.ssid);
    setHostname(net.hostname);
    setApAlwaysOn(net.apAlwaysOn);
    setApSsid(net.apSsid);
  }, [net.ssid, net.hostname, net.apAlwaysOn, net.apSsid]);

  const scan = async () => {
    setScanning(true);
    try {
      const list = await k.scanWifi();
      setNetworks(list.filter((n) => n.ssid.length > 0).sort((a, b) => b.rssi - a.rssi));
    } catch (e) {
      k.toast(e instanceof Error ? e.message : String(e), 'error');
    } finally {
      setScanning(false);
    }
  };

  const save = async () => {
    if (!/^[A-Za-z][A-Za-z0-9-]{2,30}$/.test(hostname)) {
      k.toast('Hostname: 3-31 Zeichen, Beginn mit Buchstabe, nur Buchstaben/Ziffern/Bindestriche.', 'error');
      return;
    }
    setSaving(true);
    try {
      await k.saveWifi({
        ssid: ssid.trim(),
        pass: pass || undefined,
        hostname: hostname.toLowerCase(),
        apAlwaysOn,
        apSsid: apSsid.trim(),
        apPass: apPass || undefined,
      });
      setPass('');
      setApPass('');
    } finally {
      setSaving(false);
    }
  };

  return (
    <Card
      eyebrow="NETZWERK"
      title="WLAN & Hotspot"
      subtitle="Heim-WLAN für Bambuddy und Fallback-Hotspot zur Einrichtung."
      action={<Badge tone={k.status?.network.staConnected ? 'accent' : 'warning'} dot>{k.status?.network.staConnected ? 'WLAN verbunden' : 'Hotspot-Modus'}</Badge>}
    >
      <div className="settings-grid">
        <div className="field">
          <span className="field-label">WLAN-SSID</span>
          <div className="buddy-ssid-row">
            <input
              className="input"
              value={ssid}
              onChange={(e) => setSsid(e.target.value)}
              placeholder="Heim-WLAN (2,4 GHz)"
              autoComplete="off"
              spellCheck={false}
            />
            <Button variant="outline" size="sm" icon={<Wifi size={14} />} onClick={() => void scan()} loading={scanning}>
              Suchen
            </Button>
          </div>
          {networks.length > 0 && (
            <div className="buddy-net-list">
              {networks.map((n) => (
                <button
                  type="button"
                  key={`${n.ssid}-${n.channel}`}
                  className={`buddy-net-item ${n.ssid === ssid ? 'is-active' : ''}`}
                  onClick={() => setSsid(n.ssid)}
                >
                  <strong>{n.ssid}</strong>
                  <span className="muted small">
                    {n.rssi} dBm · {authLabel(n.auth)}
                  </span>
                </button>
              ))}
            </div>
          )}
        </div>
        <TextField
          label="WLAN-Passwort"
          type="password"
          placeholder={net.passSet ? 'gesetzt – leer lassen zum Behalten' : 'Passwort'}
          value={pass}
          onChange={(e) => setPass(e.target.value)}
          autoComplete="new-password"
        />
        <TextField
          label="Hostname (mDNS)"
          value={hostname}
          onChange={(e) => setHostname(e.target.value)}
          hint={`Erreichbar unter http://${hostname || 'hostname'}.local`}
          autoComplete="off"
          spellCheck={false}
        />
        <Toggle
          checked={apAlwaysOn}
          onChange={setApAlwaysOn}
          label="Hotspot dauerhaft an"
          hint="Der Einrichtungs-Hotspot bleibt auch bei verbundenem Heim-WLAN aktiv."
        />
        <TextField
          label="Hotspot-Name"
          value={apSsid}
          onChange={(e) => setApSsid(e.target.value)}
          hint="8-32 Zeichen, wird nur bei aktivem Hotspot verwendet."
          autoComplete="off"
        />
        <TextField
          label="Hotspot-Passwort"
          type="password"
          placeholder={net.apPassSet ? 'gesetzt – leer lassen zum Behalten' : 'Mindestens 8 Zeichen'}
          value={apPass}
          onChange={(e) => setApPass(e.target.value)}
          autoComplete="new-password"
        />
      </div>
      <div className="hero-actions">
        <Button icon={<Save size={15} />} onClick={() => void save()} loading={saving}>
          Netzwerk speichern & neu starten
        </Button>
        <span className="muted small">Änderungen an WLAN oder Hostname erfordern einen Neustart.</span>
      </div>
    </Card>
  );
}

export function SettingsPage() {
  const k = useBuddy();
  if (!k.status || !k.config) return <PageLoading />;
  return (
    <>
      <PageHeader
        eyebrow="EINSTELLUNGEN"
        title={
          <>
            BuddySearch <span className="accent">einrichten.</span>
          </>
        }
        lead="Bambuddy-Verbindung, Regale mit eigenem Raster und LED-Band sowie Netzwerk konfigurieren."
      />
      {k.status.inventory.error && (
        <Callout tone="warning" title="Bambuddy-Zugriff prüfen">
          {k.status.inventory.error}
        </Callout>
      )}
      <div className="settings-stack">
        <BambuddyCard />
        <LedCard />
        <NetworkCard />
      </div>
    </>
  );
}
