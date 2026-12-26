import React, { createContext, useCallback, useContext, useEffect, useMemo, useRef, useState } from 'react';
import { api, ApiError } from './api';
import type {
  BambuddyUpdate,
  BuddyConfig,
  ConfigEnvelope,
  GithubUpdateResponse,
  LedUpdate,
  LogLine,
  ReleaseInfo,
  SpoolInfo,
  StatusResponse,
  WifiNetwork,
  WifiUpdate,
} from './types';

export interface ToastItem {
  id: number;
  kind: 'ok' | 'error' | 'info';
  text: string;
}

const DEMO_SPOOLS: SpoolInfo[] = [
  { id: 2, material: 'PLA', subtype: 'Basic', brand: 'Sunlu', colorName: 'Gray', colorHex: '808080', location: 'Billy-01 Row 1 Col 2', shelf: 'Billy-01', row: 1, col: 2, placed: true },
  { id: 5, material: 'PLA', subtype: 'Basic', brand: 'Geeetech', colorName: 'Gray', colorHex: '808080', location: 'Billy-01 Row 2 Col 3', shelf: 'Billy-01', row: 2, col: 3, placed: true },
  { id: 25, material: 'PLA', subtype: 'Basic', brand: 'Sunlu', colorName: 'dark wood', colorHex: '572C0F', location: 'Billy-01 Row 2 Col 3', shelf: 'Billy-01', row: 2, col: 3, placed: true },
  { id: 16, material: 'PETG', subtype: 'Basic', brand: 'SUNLU', colorName: 'Black', colorHex: '000000', location: 'Billy-01 Row 3 Col 1', shelf: 'Billy-01', row: 3, col: 1, placed: true },
  { id: 22, material: 'PETG', subtype: 'Basic', brand: 'Sunlu', colorName: 'White', colorHex: 'FFFFFF', location: 'Billy-01 Row 4 Col 5', shelf: 'Billy-01', row: 4, col: 5, placed: true },
  { id: 24, material: 'PLA', subtype: 'Matte', brand: 'Creality', colorName: 'Gray', colorHex: '808080', location: '', shelf: '', row: 0, col: 0, placed: false },
  { id: 15, material: 'PETG', subtype: 'Transparent', brand: 'Giantarm', colorName: 'Transparent', colorHex: 'FFFFFF', location: '', shelf: '', row: 0, col: 0, placed: false },
  { id: 8, material: 'TPU', subtype: 'Basic', brand: 'Kingroon', colorName: 'Black', colorHex: '000000', location: '', shelf: '', row: 0, col: 0, placed: false },
  { id: 14, material: 'PLA', subtype: 'Basic', brand: 'Jayo', colorName: 'Black', colorHex: '000000', location: 'Billy-01 Row 1 Col 4', shelf: 'Billy-01', row: 1, col: 4, placed: true },
  { id: 31, material: 'PETG', subtype: 'HF', brand: 'Elegoo', colorName: 'Blue', colorHex: '0066CC', location: 'Billy-02 Row 1 Col 1', shelf: '', row: 0, col: 0, placed: false },
  { id: 32, material: 'PLA', subtype: 'Silk', brand: 'eSun', colorName: 'Gold', colorHex: 'D4A017', location: 'Billy-03 Row 4 Col 5', shelf: '', row: 0, col: 0, placed: false },
  { id: 33, material: 'ABS', subtype: 'Basic', brand: 'Polymaker', colorName: 'Black', colorHex: '101010', location: 'Billy-04 Row 2 Col 3', shelf: '', row: 0, col: 0, placed: false },
];

function demoConfig(): BuddyConfig {
  return {
    network: {
      ssid: 'Demo-WLAN',
      passSet: true,
      hostname: 'bambutagger-buddysearch',
      apAlwaysOn: false,
      apSsid: 'BambuTagger-BuddySearch',
      apPassSet: true,
    },
    bambuddy: {
      url: 'http://192.168.1.100:8000',
      apiKeySet: true,
      locationFormat: '{shelf} Row {row} Col {col}',
    },
    led: {
      brightness: 75,
      highlightColor: '#00E676',
      pulse: true,
      spoolColor: false,
      shelves: [
        { name: 'Billy-01', pin: 17, enabled: true, rows: 4, cols: 5, pixelsPerSpool: 2 },
        { name: 'Billy-02', pin: 18, enabled: false, rows: 4, cols: 5, pixelsPerSpool: 2 },
        { name: 'Billy-03', pin: 11, enabled: false, rows: 4, cols: 5, pixelsPerSpool: 2 },
        { name: 'Billy-04', pin: 12, enabled: false, rows: 4, cols: 5, pixelsPerSpool: 2 },
      ],
    },
  };
}

function demoPlacedSpools(spools: SpoolInfo[], cfg: BuddyConfig): SpoolInfo[] {
  const shelves = cfg.led.shelves.filter((s) => s.enabled);
  return spools.map((sp) => {
    const m = sp.location.match(/^(.*?)\s+row\s+(\d+)\s+col\s+(\d+)/i);
    if (!m) return { ...sp, shelf: '', row: 0, col: 0, placed: false };
    const name = m[1].trim().toLowerCase();
    const shelf = shelves.find((s) => s.name.trim().toLowerCase() === name);
    const row = Number(m[2]);
    const col = Number(m[3]);
    if (!shelf || row < 1 || row > shelf.rows || col < 1 || col > shelf.cols) {
      return { ...sp, shelf: '', row: 0, col: 0, placed: false };
    }
    return { ...sp, shelf: shelf.name, row, col, placed: true };
  });
}

function demoStatus(cfg: BuddyConfig, query: string, rawSpools: SpoolInfo[]): StatusResponse {
  const spools = demoPlacedSpools(rawSpools, cfg);
  const tokens = query.toLowerCase().split(/\s+/).filter(Boolean);
  const matched = tokens.length === 0
    ? []
    : spools
        .filter((sp) => {
          const hay = `#${sp.id} ${sp.id} ${sp.material} ${sp.subtype} ${sp.brand} ${sp.colorName} ${sp.colorHex} ${sp.location} ${sp.shelf} ${sp.placed ? `row ${sp.row} col ${sp.col}` : ''}`.toLowerCase();
          return tokens.every((t) => hay.includes(t));
        })
        .map((sp) => sp.id);
  return {
    meta: {
      name: 'BambuTagger-BuddySearch',
      version: '1.0.0',
      build: 'Demo-Simulation',
      chip: 'ESP32-S3 (Sunton ESP32-8048S043, Demo)',
      mac: '34:85:18:6F:E3:8C',
      uptimeSec: 3912,
      heapFree: 154320,
      heapTotal: 342636,
      psramFree: 7350000,
      psramTotal: 8388608,
      flashUsed: 1600000,
      flashTotal: 4194304,
    },
    network: {
      mode: 'sta',
      staConnected: true,
      ssid: cfg.network.ssid || 'Demo-WLAN',
      ip: '192.168.1.87',
      rssi: -54,
      hostname: cfg.network.hostname,
      apActive: cfg.network.apAlwaysOn,
      apSsid: cfg.network.apSsid,
      apIp: cfg.network.apAlwaysOn ? '192.168.4.1' : '',
      apClients: cfg.network.apAlwaysOn ? 1 : 0,
    },
    inventory: {
      configured: true,
      loaded: true,
      loading: false,
      error: '',
      updatedAgoSec: 4,
      spoolCount: spools.length,
      placedCount: spools.filter((s) => s.placed).length,
      spools,
      search: {
        query,
        active: query.trim().length > 0,
        matchedIds: matched,
      },
    },
    led: {
      brightness: cfg.led.brightness,
      highlightColor: cfg.led.highlightColor,
      pulse: cfg.led.pulse,
      spoolColor: cfg.led.spoolColor,
      shelves: cfg.led.shelves.map((s) => ({ ...s })),
    },
    ota: { active: false, progress: 0, error: '' },
  };
}

const DEMO_RELEASE_TAG = 'v1.1.0';
const DEMO_RELEASE_SIZE = 1694000;

const DEMO_WIFI: WifiNetwork[] = [
  { ssid: 'Demo-WLAN', rssi: -48, auth: 3, channel: 6 },
  { ssid: 'Werkstatt-2.4G', rssi: -63, auth: 3, channel: 1 },
  { ssid: 'Nachbarn', rssi: -79, auth: 3, channel: 11 },
];

const DEMO_LOGS: LogLine[] = [
  { t: 0.5, level: 'I', msg: 'BambuTagger-BuddySearch 1.0.0 startet (Demo-Modus)' },
  { t: 1.2, level: 'I', msg: 'Hotspot aktiv: BambuTagger-BuddySearch @ 192.168.4.1' },
  { t: 2.1, level: 'I', msg: 'WLAN: verbinde mit Demo-WLAN' },
  { t: 4.4, level: 'I', msg: 'LED-Streifen Regal Billy-01: 40 LEDs an GPIO 17 (4 Reihen x 5 Spalten x 2 Pixel)' },
  { t: 5.0, level: 'I', msg: 'mDNS gestartet: http://bambutagger-buddysearch.local' },
  { t: 5.2, level: 'I', msg: 'Webserver gestartet (Demo)' },
  { t: 7.8, level: 'I', msg: 'Bambuddy: 12 Spulen geladen' },
];

interface BuddyContextValue {
  ready: boolean;
  mode: 'live' | 'demo';
  status: StatusResponse | null;
  config: BuddyConfig | null;
  connected: boolean;
  lastError: string | null;
  toasts: ToastItem[];
  toast(text: string, kind?: ToastItem['kind']): void;
  dismissToast(id: number): void;
  refresh(): Promise<void>;
  search(query: string): Promise<void>;
  clearSearch(): Promise<void>;
  refreshInventory(): Promise<void>;
  saveBambuddy(update: BambuddyUpdate): Promise<boolean>;
  saveLed(update: LedUpdate): Promise<void>;
  checkRelease(): Promise<ReleaseInfo>;
  updateFromGithub(): Promise<GithubUpdateResponse>;
  saveWifi(update: WifiUpdate): Promise<boolean>;
  scanWifi(): Promise<WifiNetwork[]>;
  getLogs(): Promise<LogLine[]>;
  uploadFirmware(file: File, onProgress: (pct: number) => void): Promise<void>;
  reboot(): Promise<void>;
  factoryReset(): Promise<void>;
  switchToDemo(): void;
}

const BuddyContext = createContext<BuddyContextValue | null>(null);

function errText(e: unknown): string {
  return e instanceof Error ? e.message : String(e);
}

export function BuddyProvider({ children }: { children: React.ReactNode }) {
  const [ready, setReady] = useState(false);
  const [mode, setMode] = useState<'live' | 'demo'>('live');
  const [status, setStatus] = useState<StatusResponse | null>(null);
  const [config, setConfig] = useState<BuddyConfig | null>(null);
  const [connected, setConnected] = useState(true);
  const [lastError, setLastError] = useState<string | null>(null);
  const [toasts, setToasts] = useState<ToastItem[]>([]);
  const toastId = useRef(1);
  const demoRef = useRef<{ cfg: BuddyConfig; query: string; spools: SpoolInfo[] } | null>(null);
  const demoUpdatedRef = useRef(false);

  const toast = useCallback((text: string, kind: ToastItem['kind'] = 'info') => {
    const id = toastId.current++;
    setToasts((t) => [...t.slice(-3), { id, kind, text }]);
    window.setTimeout(() => setToasts((t) => t.filter((x) => x.id !== id)), kind === 'error' ? 7000 : 4200);
  }, []);
  const dismissToast = useCallback((id: number) => setToasts((t) => t.filter((x) => x.id !== id)), []);

  const enterDemo = useCallback(() => {
    const cfg = demoConfig();
    demoRef.current = { cfg, query: '', spools: DEMO_SPOOLS };
    setMode('demo');
    setConfig(cfg);
    setStatus(demoStatus(cfg, '', DEMO_SPOOLS));
    setConnected(true);
    setLastError(null);
    setReady(true);
  }, []);

  useEffect(() => {
    let cancelled = false;
    (async () => {
      const params = new URLSearchParams(window.location.search);
      if (params.get('demo') === '1') {
        enterDemo();
        return;
      }
      try {
        await api.status();
        const cfgRes = await api.config();
        const st = await api.status();
        if (cancelled) return;
        setConfig(cfgRes.config);
        setStatus(st);
        setMode('live');
        setConnected(true);
        setReady(true);
      } catch {
        if (!cancelled) enterDemo();
      }
    })();
    return () => {
      cancelled = true;
    };
  }, [enterDemo]);

  useEffect(() => {
    if (mode !== 'live' || !ready) return;
    let stopped = false;
    const tick = async () => {
      if (stopped || document.hidden) return;
      try {
        const s = await api.status();
        if (stopped) return;
        setStatus(s);
        setConnected(true);
        setLastError(null);
      } catch (e) {
        if (!stopped) {
          setConnected(false);
          setLastError(errText(e));
        }
      }
    };
    const timer = window.setInterval(() => void tick(), 1500);
    return () => {
      stopped = true;
      window.clearInterval(timer);
    };
  }, [mode, ready]);

  const refresh = useCallback(async () => {
    if (mode === 'demo' && demoRef.current) {
      setStatus(demoStatus(demoRef.current.cfg, demoRef.current.query, demoRef.current.spools));
      return;
    }
    try {
      const [st, cfgRes] = await Promise.all([api.status(), api.config()]);
      setStatus(st);
      setConfig(cfgRes.config);
      setConnected(true);
      setLastError(null);
    } catch (e) {
      setLastError(errText(e));
    }
  }, [mode]);

  const search = useCallback(
    async (query: string) => {
      if (mode === 'demo' && demoRef.current) {
        demoRef.current.query = query;
        setStatus(demoStatus(demoRef.current.cfg, query, demoRef.current.spools));
        return;
      }
      try {
        const st = await api.search(query);
        setStatus(st);
      } catch (e) {
        toast(errText(e), 'error');
      }
    },
    [mode, toast],
  );

  const clearSearch = useCallback(async () => {
    if (mode === 'demo' && demoRef.current) {
      demoRef.current.query = '';
      setStatus(demoStatus(demoRef.current.cfg, '', demoRef.current.spools));
      return;
    }
    try {
      const st = await api.clearSearch();
      setStatus(st);
    } catch (e) {
      toast(errText(e), 'error');
    }
  }, [mode, toast]);

  const refreshInventory = useCallback(async () => {
    if (mode === 'demo' && demoRef.current) {
      setStatus(demoStatus(demoRef.current.cfg, demoRef.current.query, demoRef.current.spools));
      toast('Demo-Bestand aktualisiert', 'ok');
      return;
    }
    try {
      const st = await api.refreshInventory();
      setStatus(st);
      const inv = st.inventory;
      if (inv.error) toast(inv.error, 'error');
      else toast(`${inv.spoolCount} Spulen geladen (${inv.placedCount} im Schrank)`, 'ok');
    } catch (e) {
      toast(errText(e), 'error');
    }
  }, [mode, toast]);

  const saveBambuddy = useCallback(
    async (update: BambuddyUpdate): Promise<boolean> => {
      if (mode === 'demo' && demoRef.current) {
        const { cfg } = demoRef.current;
        cfg.bambuddy.url = update.url;
        if (update.locationFormat !== undefined) cfg.bambuddy.locationFormat = update.locationFormat;
        setConfig({ ...cfg });
        setStatus(demoStatus(cfg, demoRef.current.query, demoRef.current.spools));
        toast('Einstellungen gespeichert (Demo)', 'ok');
        return false;
      }
      try {
        const res = await api.saveBambuddy(update);
        setConfig(res.config);
        await refresh();
        toast(res.rebootRequired ? 'Gespeichert – Gerät startet neu …' : 'Einstellungen gespeichert', 'ok');
        return res.rebootRequired;
      } catch (e) {
        toast(errText(e), 'error');
        return false;
      }
    },
    [mode, refresh, toast],
  );

  const saveLed = useCallback(
    async (update: LedUpdate) => {
      if (mode === 'demo' && demoRef.current) {
        const { cfg } = demoRef.current;
        cfg.led.brightness = update.brightness;
        cfg.led.highlightColor = update.highlightColor;
        cfg.led.pulse = update.pulse;
        cfg.led.spoolColor = update.spoolColor;
        cfg.led.shelves = update.shelves.map((s) => ({ ...s }));
        setConfig({ ...cfg });
        setStatus(demoStatus(cfg, demoRef.current.query, demoRef.current.spools));
        toast('LED-Einstellungen gespeichert (Demo)', 'ok');
        return;
      }
      try {
        const res = await api.saveLed(update);
        setConfig(res.config);
        await refresh();
        toast('LED-Einstellungen gespeichert', 'ok');
      } catch (e) {
        toast(errText(e), 'error');
      }
    },
    [mode, refresh, toast],
  );

  const checkRelease = useCallback(async (): Promise<ReleaseInfo> => {
    if (mode === 'demo') {
      await new Promise((r) => window.setTimeout(r, 500));
      if (demoUpdatedRef.current) {
        return { ok: true, current: DEMO_RELEASE_TAG, latest: DEMO_RELEASE_TAG, tag: '1.1.0', update: false, size: DEMO_RELEASE_SIZE };
      }
      return { ok: true, current: 'v1.0.0', latest: DEMO_RELEASE_TAG, tag: '1.1.0', update: true, size: DEMO_RELEASE_SIZE };
    }
    return api.checkRelease();
  }, [mode]);

  const updateFromGithub = useCallback(async (): Promise<GithubUpdateResponse> => {
    if (mode === 'demo') {
      await new Promise((r) => window.setTimeout(r, 1500));
      if (demoUpdatedRef.current) throw new ApiError('Bereits aktuell.', 409);
      demoUpdatedRef.current = true;
      return { ok: true, tag: DEMO_RELEASE_TAG, size: DEMO_RELEASE_SIZE };
    }
    return api.updateFromGithub();
  }, [mode]);

  const saveWifi = useCallback(
    async (update: WifiUpdate): Promise<boolean> => {
      if (mode === 'demo' && demoRef.current) {
        const { cfg } = demoRef.current;
        cfg.network.ssid = update.ssid;
        cfg.network.hostname = update.hostname;
        cfg.network.apAlwaysOn = update.apAlwaysOn;
        cfg.network.apSsid = update.apSsid;
        if (update.pass) cfg.network.passSet = true;
        setConfig({ ...cfg });
        setStatus(demoStatus(cfg, demoRef.current.query, demoRef.current.spools));
        toast('Netzwerk gespeichert (Demo)', 'ok');
        return false;
      }
      try {
        const res = await api.saveWifi(update);
        setConfig(res.config);
        toast(res.rebootRequired ? 'Netzwerk gespeichert – Gerät startet neu …' : 'Netzwerk gespeichert', 'ok');
        if (res.rebootRequired) window.setTimeout(() => void refresh(), 2500);
        return res.rebootRequired;
      } catch (e) {
        toast(errText(e), 'error');
        return false;
      }
    },
    [mode, refresh, toast],
  );

  const scanWifi = useCallback(async () => {
    if (mode === 'demo') return DEMO_WIFI;
    return api.scanWifi();
  }, [mode]);

  const getLogs = useCallback(async () => {
    if (mode === 'demo') return DEMO_LOGS;
    return api.logs();
  }, [mode]);

  const uploadFirmware = useCallback(
    async (file: File, onProgress: (pct: number) => void) => {
      if (mode === 'demo') {
        for (let p = 5; p <= 100; p += 5) {
          await new Promise((r) => window.setTimeout(r, 60));
          onProgress(p);
        }
        toast('Firmware hochgeladen (Demo)', 'ok');
        return;
      }
      try {
        await api.uploadFirmware(file, onProgress);
        toast('Firmware erfolgreich geschrieben – Neustart folgt', 'ok');
      } catch (e) {
        toast(errText(e), 'error');
        throw e;
      }
    },
    [mode, toast],
  );

  const reboot = useCallback(async () => {
    if (mode === 'demo') {
      toast('Neustart simuliert', 'info');
      return;
    }
    try {
      await api.reboot();
      toast('Gerät startet neu …', 'info');
    } catch (e) {
      toast(errText(e), 'error');
    }
  }, [mode, toast]);

  const factoryReset = useCallback(async () => {
    if (mode === 'demo') {
      toast('Werkseinstellungen wiederhergestellt (Demo)', 'ok');
      return;
    }
    try {
      await api.reset();
      toast('Werkseinstellungen wiederhergestellt – Neustart folgt', 'ok');
    } catch (e) {
      toast(errText(e), 'error');
    }
  }, [mode, toast]);

  const switchToDemo = useCallback(() => {
    enterDemo();
  }, [enterDemo]);

  const value = useMemo<BuddyContextValue>(
    () => ({
      ready,
      mode,
      status,
      config,
      connected,
      lastError,
      toasts,
      toast,
      dismissToast,
      refresh,
      search,
      clearSearch,
      refreshInventory,
      saveBambuddy,
      saveLed,
      checkRelease,
      updateFromGithub,
      saveWifi,
      scanWifi,
      getLogs,
      uploadFirmware,
      reboot,
      factoryReset,
      switchToDemo,
    }),
    [
      ready,
      mode,
      status,
      config,
      connected,
      lastError,
      toasts,
      toast,
      dismissToast,
      refresh,
      search,
      clearSearch,
      refreshInventory,
      saveBambuddy,
      saveLed,
      checkRelease,
      updateFromGithub,
      saveWifi,
      scanWifi,
      getLogs,
      uploadFirmware,
      reboot,
      factoryReset,
      switchToDemo,
    ],
  );

  return <BuddyContext.Provider value={value}>{children}</BuddyContext.Provider>;
}

export function useBuddy(): BuddyContextValue {
  const ctx = useContext(BuddyContext);
  if (!ctx) throw new Error('useBuddy must be used inside BuddyProvider');
  return ctx;
}
