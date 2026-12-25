import { useEffect, useState } from 'react';
import { RefreshCw, Save, Wifi } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card, Slider, TextField, Toggle } from '../components/ui';
import { authLabel } from '../lib/format';
import { useBuddy } from '../lib/store';
import type { ShelfConfig, WifiNetwork } from '../lib/types';

const ALLOWED_LED_PINS = [10, 11, 12, 13, 17, 18];

function BambuddyCard() {
  const k = useBuddy();
  const cfg = k.config!.bambuddy;
  const [url, setUrl] = useState(cfg.url);
  const [apiKey, setApiKey] = useState('');
  const [rows, setRows] = useState(String(cfg.rows));
  const [cols, setCols] = useState(String(cfg.cols));
  const [pps, setPps] = useState(String(cfg.pixelsPerSpool));
  const [saving, setSaving] = useState(false);

  useEffect(() => {
    setUrl(cfg.url);
    setRows(String(cfg.rows));
    setCols(String(cfg.cols));
    setPps(String(cfg.pixelsPerSpool));
  }, [cfg.url, cfg.rows, cfg.cols, cfg.pixelsPerSpool]);

  const ledPerShelf = Math.max(0, Number(rows) * Number(cols) * Number(pps));

  const save = async () => {
    const r = Number(rows);
    const c = Number(cols);
    const p = Number(pps);
    if (!Number.isInteger(r) || !Number.isInteger(c) || !Number.isInteger(p)) {
      k.toast('Bitte ganze Zahlen für Reihen, Spalten und Pixel verwenden.', 'error');
      return;
    }
    setSaving(true);
    try {
      await k.saveBambuddy({
        url: url.trim(),
        apiKey: apiKey.trim() || undefined,
        rows: r,
        cols: c,
        pixelsPerSpool: p,
      });
      setApiKey('');
    } finally {
      setSaving(false);
    }
  };

  return (
    <Card
      eyebrow="BAMBUDDY"
      title="Bestand & Schrankaufbau"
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
        <div className="settings-inline-grid">
          <TextField
            label="Reihen"
            type="number"
            min={1}
            max={12}
            value={rows}
            onChange={(e) => setRows(e.target.value)}
            autoComplete="off"
          />
          <TextField
            label="Spalten"
            type="number"
            min={1}
            max={12}
            value={cols}
            onChange={(e) => setCols(e.target.value)}
            autoComplete="off"
          />
          <TextField
            label="Pixel / Spule"
            type="number"
            min={1}
            max={8}
            value={pps}
            onChange={(e) => setPps(e.target.value)}
            autoComplete="off"
          />
        </div>
      </div>
      <p className="field-hint">
        Aktuelle Geometrie: <strong>{rows} × {cols}</strong> mit <strong>{pps}</strong> Pixeln pro Spule ={' '}
        <strong>{Number.isFinite(ledPerShelf) ? ledPerShelf : '–'} LEDs pro Regal</strong>. Der Streifen startet oben
        links und läuft im Zickzack (Reihe 1 links → rechts, Reihe 2 rechts → links, …). Die Geometrie gilt für alle
        aktiven Regale.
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
          Ein neuer API-Key wird beim Speichern übernommen. Der Bestand wird danach automatisch alle 30 Sekunden
          aktualisiert.
        </p>
      )}
    </Card>
  );
}

interface ShelfDraft {
  name: string;
  pin: string;
  enabled: boolean;
}

function LedCard() {
  const k = useBuddy();
  const led = k.config!.led;
  const [brightness, setBrightness] = useState(led.brightness);
  const [color, setColor] = useState(led.highlightColor);
  const [pulse, setPulse] = useState(led.pulse);
  const [shelves, setShelves] = useState<ShelfDraft[]>(() =>
    led.shelves.map((s) => ({ name: s.name, pin: String(s.pin), enabled: s.enabled })),
  );
  const [statusEnabled, setStatusEnabled] = useState(led.statusLedEnabled);
  const [statusPin, setStatusPin] = useState(String(led.statusLedPin));
  const [saving, setSaving] = useState(false);

  useEffect(() => {
    setBrightness(led.brightness);
    setColor(led.highlightColor);
    setPulse(led.pulse);
    setShelves(led.shelves.map((s) => ({ name: s.name, pin: String(s.pin), enabled: s.enabled })));
    setStatusEnabled(led.statusLedEnabled);
    setStatusPin(String(led.statusLedPin));
  }, [led]);

  const updateShelf = (index: number, patch: Partial<ShelfDraft>) => {
    setShelves((prev) => prev.map((s, i) => (i === index ? { ...s, ...patch } : s)));
  };

  const enabledShelves = shelves.filter((s) => s.enabled).length;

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
      if (!Number.isInteger(pin) || !ALLOWED_LED_PINS.includes(pin)) {
        k.toast(`Regal ${i + 1}: GPIO muss einer der freien Pins ${ALLOWED_LED_PINS.join(', ')} sein.`, 'error');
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
      cleaned.push({ name, pin, enabled: s.enabled });
    }
    if (active === 0) {
      k.toast('Mindestens ein Regal muss aktiviert sein.', 'error');
      return;
    }
    const sPin = Number(statusPin);
    if (!Number.isInteger(sPin) || !ALLOWED_LED_PINS.includes(sPin)) {
      k.toast(`Status-LED: GPIO muss einer der freien Pins ${ALLOWED_LED_PINS.join(', ')} sein.`, 'error');
      return;
    }
    if (statusEnabled && pins.has(sPin)) {
      k.toast(`GPIO ${sPin} ist bereits einem Regal zugewiesen.`, 'error');
      return;
    }
    setSaving(true);
    try {
      await k.saveLed({
        brightness,
        highlightColor: color.toUpperCase(),
        pulse,
        shelves: cleaned,
        statusLedEnabled: statusEnabled,
        statusLedPin: sPin,
      });
    } finally {
      setSaving(false);
    }
  };

  return (
    <Card
      eyebrow="WS2812B"
      title="LED-Band & Regale"
      subtitle="Bis zu 4 Regale mit je einem eigenen WS2812B-Streifen – ein Daten-GPIO pro Regal."
      action={
        <Badge tone={enabledShelves > 0 ? 'accent' : 'warning'} dot>
          {enabledShelves} {enabledShelves === 1 ? 'Regal' : 'Regale'} · {enabledShelves * led.count} LEDs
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
          <span className="field-hint">Beide Pixel einer gefundenen Spule leuchten in dieser Farbe.</span>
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
      </div>

      <div className="buddy-subhead">
        <span className="field-label">Regale &amp; Daten-GPIOs</span>
        <p className="field-hint">
          Regalname = Präfix aus Bambuddy (z. B. „Billy-01“ aus „Billy-01 Row 4 Col 1“). Jedes aktive Regal bekommt
          einen eigenen WS2812B-Streifen mit derselben Geometrie. Freie GPIOs am Sunton ESP32-8048S043:{' '}
          <strong>{ALLOWED_LED_PINS.join(', ')}</strong> (10–13 teilen sich den microSD-Slot, der hier nicht genutzt
          wird).
        </p>
      </div>
      <div className="buddy-shelf-list">
        {shelves.map((sh, i) => (
          <div key={i} className={`buddy-shelf-row ${sh.enabled ? 'is-enabled' : ''}`}>
            <label className="buddy-shelf-check">
              <input
                type="checkbox"
                checked={sh.enabled}
                onChange={(e) => updateShelf(i, { enabled: e.target.checked })}
                aria-label={`Regal ${i + 1} aktivieren`}
              />
              <span>Regal {i + 1}</span>
            </label>
            <input
              className="input"
              value={sh.name}
              onChange={(e) => updateShelf(i, { name: e.target.value })}
              placeholder={`Billy-0${i + 1}`}
              aria-label={`Regalname ${i + 1}`}
              autoComplete="off"
              spellCheck={false}
            />
            <label className="buddy-pin-field">
              <span>GPIO</span>
              <input
                className="input buddy-pin-input"
                type="number"
                min={0}
                max={48}
                value={sh.pin}
                onChange={(e) => updateShelf(i, { pin: e.target.value })}
                aria-label={`Daten-GPIO Regal ${i + 1}`}
                autoComplete="off"
              />
            </label>
          </div>
        ))}
      </div>

      <div className="buddy-status-grid">
        <Toggle
          checked={statusEnabled}
          onChange={setStatusEnabled}
          label="Optionale Status-LED (extern)"
          hint="Der Sunton ESP32-8048S043 hat keine onboard WS2812. Eine externe WS2812B an einem freien GPIO zeigt Betriebszustand und Suchtreffer."
        />
        <TextField
          label="Status-LED GPIO"
          type="number"
          min={0}
          max={48}
          value={statusPin}
          onChange={(e) => setStatusPin(e.target.value)}
          hint="Nur bei aktiver Status-LED relevant."
          autoComplete="off"
        />
      </div>

      <div className="hero-actions">
        <Button icon={<Save size={15} />} onClick={() => void save()} loading={saving}>
          LED-Einstellungen speichern
        </Button>
        <span className="muted small">
          {enabledShelves} aktiv · {led.rows} × {led.cols} Zellen · {led.pixelsPerSpool} Pixel/Spule · {led.count} LEDs
          pro Regal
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
        lead="Bambuddy-Verbindung, Schrank-Geometrie, LED-Band und Netzwerk konfigurieren."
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
