export interface BuddyMeta {
  name: string;
  version: string;
  build: string;
  chip: string;
  mac: string;
  uptimeSec: number;
  heapFree: number;
  heapTotal: number;
  psramFree: number;
  psramTotal: number;
  flashUsed: number;
  flashTotal: number;
}

export interface NetworkInfo {
  mode: 'sta' | 'ap' | 'ap_sta' | 'offline';
  staConnected: boolean;
  ssid: string;
  ip: string;
  rssi: number;
  hostname: string;
  apActive: boolean;
  apSsid: string;
  apIp: string;
  apClients: number;
}

export interface SpoolInfo {
  id: number;
  material: string;
  subtype: string;
  brand: string;
  colorName: string;
  colorHex: string;
  location: string;
  shelf: string;
  row: number;
  col: number;
  placed: boolean;
}

export interface SearchInfo {
  query: string;
  active: boolean;
  matchedIds: number[];
}

export interface InventoryInfo {
  configured: boolean;
  loaded: boolean;
  loading: boolean;
  error: string;
  updatedAgoSec: number;
  spoolCount: number;
  placedCount: number;
  spools: SpoolInfo[];
  search: SearchInfo;
}

export interface ShelfConfig {
  name: string;
  pin: number;
  enabled: boolean;
  rows: number;
  cols: number;
  pixelsPerSpool: number;
}

export interface LedInfo {
  brightness: number;
  highlightColor: string;
  pulse: boolean;
  spoolColor: boolean;
  allowedPins?: number[];
  shelves: ShelfConfig[];
}

export interface OtaInfo {
  active: boolean;
  progress: number;
  error: string;
}

export interface StatusResponse {
  meta: BuddyMeta;
  network: NetworkInfo;
  inventory: InventoryInfo;
  led: LedInfo;
  ota: OtaInfo;
}

export interface NetworkConfig {
  ssid: string;
  passSet: boolean;
  hostname: string;
  apAlwaysOn: boolean;
  apSsid: string;
  apPassSet: boolean;
}

export interface BambuddyConfig {
  url: string;
  apiKeySet: boolean;
  locationFormat: string;
}

export interface LedConfig extends LedInfo {}

export interface BuddyConfig {
  network: NetworkConfig;
  bambuddy: BambuddyConfig;
  led: LedConfig;
}

export interface ConfigEnvelope {
  config: BuddyConfig;
  rebootRequired: boolean;
}

export interface WifiNetwork {
  ssid: string;
  rssi: number;
  auth: number;
  channel: number;
}

export interface LogLine {
  t: number;
  level: 'I' | 'W' | 'E';
  msg: string;
}

export interface BambuddyUpdate {
  url: string;
  apiKey?: string;
  locationFormat?: string;
}

export interface LedUpdate {
  brightness: number;
  highlightColor: string;
  pulse: boolean;
  spoolColor: boolean;
  shelves: ShelfConfig[];
}

export interface ReleaseInfo {
  ok: boolean;
  current: string;
  latest?: string;
  tag?: string;
  update?: boolean;
  size?: number;
  error?: string;
}

export interface GithubUpdateResponse {
  ok: boolean;
  tag: string;
  size?: number;
}

export interface WifiUpdate {
  ssid: string;
  pass?: string;
  hostname: string;
  apAlwaysOn: boolean;
  apSsid: string;
  apPass?: string;
}
