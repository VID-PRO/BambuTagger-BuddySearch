import type {
  BambuddyUpdate,
  ConfigEnvelope,
  GithubUpdateResponse,
  LedUpdate,
  LogLine,
  ReleaseInfo,
  StatusResponse,
  WifiNetwork,
  WifiUpdate,
} from './types';

export class ApiError extends Error {
  status: number;
  constructor(message: string, status = 0) {
    super(message);
    this.status = status;
  }
}

export async function httpJson<T>(path: string, init: RequestInit = {}, timeoutMs = 12000): Promise<T> {
  const ctrl = new AbortController();
  const timer = window.setTimeout(() => ctrl.abort(), timeoutMs);
  const headers: Record<string, string> = { ...(init.headers as Record<string, string> | undefined) };
  if (typeof init.body === 'string' && !headers['Content-Type']) headers['Content-Type'] = 'application/json';
  try {
    const res = await fetch(path, { ...init, headers, signal: ctrl.signal, cache: 'no-store' });
    const text = await res.text();
    let data: unknown = null;
    try {
      data = text ? JSON.parse(text) : null;
    } catch {
      /* not json */
    }
    if (!res.ok) {
      const msg = (data as { error?: string } | null)?.error || `${res.status} ${res.statusText}`;
      throw new ApiError(msg, res.status);
    }
    return data as T;
  } catch (err) {
    if (err instanceof ApiError) throw err;
    if ((err as Error).name === 'AbortError') throw new ApiError('Zeitüberschreitung – Gerät antwortet nicht.');
    throw new ApiError((err as Error).message || 'Netzwerkfehler');
  } finally {
    window.clearTimeout(timer);
  }
}

export const api = {
  status: () => httpJson<StatusResponse>('/api/status', {}, 5000),
  config: () => httpJson<ConfigEnvelope>('/api/config'),
  search: (query: string) =>
    httpJson<StatusResponse>('/api/search', { method: 'POST', body: JSON.stringify({ query }) }, 8000),
  clearSearch: () => httpJson<StatusResponse>('/api/search/clear', { method: 'POST' }, 8000),
  refreshInventory: () => httpJson<StatusResponse>('/api/inventory/refresh', { method: 'POST' }, 16000),
  checkRelease: () => httpJson<ReleaseInfo>('/api/ota/check', {}, 20000),
  updateFromGithub: () =>
    httpJson<GithubUpdateResponse>('/api/ota/github', { method: 'POST' }, 180000),
  saveBambuddy: (update: BambuddyUpdate) =>
    httpJson<ConfigEnvelope>('/api/config/bambuddy', { method: 'PUT', body: JSON.stringify(update) }, 10000),
  saveLed: (update: LedUpdate) =>
    httpJson<ConfigEnvelope>('/api/config/led', { method: 'PUT', body: JSON.stringify(update) }),
  saveWifi: (update: WifiUpdate) =>
    httpJson<ConfigEnvelope>('/api/config/wifi', { method: 'PUT', body: JSON.stringify(update) }),
  scanWifi: async () => {
    const r = await httpJson<{ networks: WifiNetwork[] }>('/api/wifi/scan', { method: 'POST' }, 20000);
    return r.networks ?? [];
  },
  logs: async () => {
    const r = await httpJson<{ lines: LogLine[] }>('/api/logs');
    return r.lines ?? [];
  },
  uploadFirmware: (file: File, onProgress: (pct: number) => void) =>
    new Promise<void>((resolve, reject) => {
      const xhr = new XMLHttpRequest();
      xhr.open('POST', '/api/ota');
      xhr.timeout = 180000;
      xhr.upload.onprogress = (e) => {
        if (e.lengthComputable) onProgress(Math.min(99, Math.round((e.loaded / e.total) * 100)));
      };
      xhr.onload = () => {
        let data: { error?: string } = {};
        try {
          data = JSON.parse(xhr.responseText || '{}');
        } catch {
          /* ignore */
        }
        if (xhr.status >= 200 && xhr.status < 300) {
          onProgress(100);
          resolve();
        } else {
          reject(new ApiError(data.error || `Update fehlgeschlagen (${xhr.status})`, xhr.status));
        }
      };
      xhr.onerror = () => reject(new ApiError('Verbindung während des Updates unterbrochen.'));
      xhr.ontimeout = () => reject(new ApiError('Zeitüberschreitung beim Update.'));
      const form = new FormData();
      form.append('firmware', file, file.name);
      xhr.send(form);
    }),
  reboot: () => httpJson<{ ok: boolean }>('/api/system/reboot', { method: 'POST' }),
  reset: () =>
    httpJson<{ ok: boolean }>('/api/system/reset', { method: 'POST', body: JSON.stringify({ confirm: 'RESET' }) }),
};
