export function formatBytes(bytes: number): string {
  if (!Number.isFinite(bytes) || bytes <= 0) return '0 B';
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
  return `${(bytes / (1024 * 1024)).toFixed(2)} MB`;
}

export function formatUptime(sec: number): string {
  const s = Math.max(0, Math.floor(sec));
  const d = Math.floor(s / 86400);
  const h = Math.floor((s % 86400) / 3600);
  const m = Math.floor((s % 3600) / 60);
  if (d > 0) return `${d} T ${h} Std`;
  if (h > 0) return `${h} Std ${m} Min`;
  return `${m} Min ${s % 60} Sek`;
}

export function relativeAge(seconds: number): string {
  if (seconds < 0) return '–';
  if (seconds < 2) return 'gerade eben';
  if (seconds < 60) return `vor ${Math.round(seconds)} Sek`;
  const m = Math.floor(seconds / 60);
  if (m < 60) return `vor ${m} Min`;
  return `vor ${Math.floor(m / 60)} Std`;
}

export function authLabel(auth: number): string {
  if (auth === 0) return 'Offen';
  if (auth >= 4) return 'WPA2/WPA3';
  if (auth === 3) return 'WPA2';
  return 'Verschlüsselt';
}

export function hexWithHash(s: string): string {
  const clean = (s || '').replace(/[^0-9a-fA-F]/g, '').slice(0, 6).padEnd(6, '0');
  return `#${clean.toUpperCase()}`;
}
