import { useCallback, useEffect, useRef, useState } from 'react';
import { Cpu, FileUp, RefreshCw, RotateCcw, ShieldAlert, Terminal } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Button, Callout, Card, MetaRow, Modal, ProgressBar, TextField } from '../components/ui';
import { formatBytes, formatUptime } from '../lib/format';
import { useBuddy } from '../lib/store';
import type { LogLine } from '../lib/types';

const MAX_FW_BYTES = 1.5 * 1024 * 1024;

export function FirmwarePage() {
  const k = useBuddy();
  const s = k.status;
  const [file, setFile] = useState<File | null>(null);
  const [fileError, setFileError] = useState<string | null>(null);
  const [uploading, setUploading] = useState(false);
  const [progress, setProgress] = useState(0);
  const [otaError, setOtaError] = useState<string | null>(null);
  const [phase, setPhase] = useState<'idle' | 'uploading' | 'installing' | 'done' | 'error'>('idle');
  const fileRef = useRef<HTMLInputElement>(null);
  const [rebootOpen, setRebootOpen] = useState(false);
  const [resetOpen, setResetOpen] = useState(false);
  const [resetText, setResetText] = useState('');
  const [logs, setLogs] = useState<LogLine[] | null>(null);
  const [logsLoading, setLogsLoading] = useState(false);
  const logsRef = useRef<HTMLPreElement>(null);

  const loadLogs = useCallback(async () => {
    setLogsLoading(true);
    try {
      setLogs(await k.getLogs());
    } catch {
      setLogs([]);
    } finally {
      setLogsLoading(false);
    }
  }, [k]);

  useEffect(() => {
    void loadLogs();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  useEffect(() => {
    const t = window.setInterval(() => {
      if (!document.hidden) void loadLogs();
    }, 3000);
    return () => window.clearInterval(t);
  }, [loadLogs]);

  useEffect(() => {
    if (logsRef.current) logsRef.current.scrollTop = logsRef.current.scrollHeight;
  }, [logs]);

  if (!s) return <PageLoading />;
  const m = s.meta;
  const heapUsed = Math.max(0, m.heapTotal - m.heapFree);
  const psramUsed = Math.max(0, m.psramTotal - m.psramFree);

  const pickFile = (f: File | null | undefined) => {
    setFileError(null);
    setOtaError(null);
    if (!f) {
      setFile(null);
      return;
    }
    if (!f.name.toLowerCase().endsWith('.bin')) {
      setFileError('Bitte eine Firmware-Datei im .bin-Format auswählen.');
      setFile(null);
      return;
    }
    if (f.size > MAX_FW_BYTES) {
      setFileError(`Die Datei ist ${formatBytes(f.size)} groß – maximal ${formatBytes(MAX_FW_BYTES)} sind möglich.`);
      setFile(null);
      return;
    }
    setFile(f);
    setPhase('idle');
    setProgress(0);
  };

  const startOta = async () => {
    if (!file) return;
    setUploading(true);
    setPhase('uploading');
    setProgress(0);
    setOtaError(null);
    try {
      await k.uploadFirmware(file, (p) => setProgress(p));
      setProgress(100);
      setPhase('installing');
      setFile(null);
      window.setTimeout(() => void k.refresh(), 5000);
    } catch (e) {
      setOtaError(e instanceof Error ? e.message : String(e));
      setPhase('error');
    } finally {
      setUploading(false);
    }
  };

  return (
    <>
      <PageHeader
        eyebrow="FIRMWARE & WARTUNG"
        title={
          <>
            Gerät aktuell <span className="accent">halten.</span>
          </>
        }
        lead="Firmware-Updates per OTA, Systeminformationen, Protokoll und Neustart."
      />

      <div className="two-col">
        <Card eyebrow="SYSTEM" title="Geräteinfo">
          <div className="meta-grid">
            <MetaRow label="Name" value={m.name} />
            <MetaRow label="Version" value={`v${m.version}`} mono />
            <MetaRow label="Build" value={m.build} mono />
            <MetaRow label="Chip" value={m.chip} />
            <MetaRow label="MAC-Adresse" value={m.mac} mono />
            <MetaRow label="Laufzeit" value={formatUptime(m.uptimeSec)} />
            <MetaRow label="IP-Adresse" value={s.network.ip || s.network.apIp || '–'} mono />
            <MetaRow label="Hostname" value={`${s.network.hostname}.local`} mono />
            <MetaRow label="Web-Build" value="eingebettet" />
            <MetaRow label="Freier Heap" value={`${formatBytes(m.heapFree)} / ${formatBytes(m.heapTotal)}`} />
            <MetaRow label="PSRAM" value={`${formatBytes(m.psramTotal - m.psramFree)} / ${formatBytes(m.psramTotal)}`} />
          </div>
          <div className="res-list">
            <div className="res-row">
              <div className="res-head">
                <span>Heap</span>
                <span className="mono small">{formatBytes(heapUsed)} / {formatBytes(m.heapTotal)}</span>
              </div>
              <ProgressBar value={heapUsed} max={m.heapTotal} tone={heapUsed / m.heapTotal > 0.8 ? 'warning' : 'accent'} />
            </div>
            <div className="res-row">
              <div className="res-head">
                <span>PSRAM</span>
                <span className="mono small">{formatBytes(psramUsed)} / {formatBytes(m.psramTotal)}</span>
              </div>
              <ProgressBar value={psramUsed} max={Math.max(1, m.psramTotal)} tone="accent" />
            </div>
            <div className="res-row">
              <div className="res-head">
                <span>Flash</span>
                <span className="mono small">{formatBytes(m.flashUsed)} / {formatBytes(m.flashTotal)}</span>
              </div>
              <ProgressBar value={m.flashUsed} max={Math.max(1, m.flashTotal)} tone="accent" />
            </div>
          </div>
        </Card>

        <Card eyebrow="UPDATE" title="Firmware per OTA aktualisieren">
          <div
            className="ota-drop"
            onDragOver={(e) => e.preventDefault()}
            onDrop={(e) => {
              e.preventDefault();
              pickFile(e.dataTransfer.files?.[0]);
            }}
            onClick={() => fileRef.current?.click()}
          >
            <FileUp size={28} />
            <strong>{file ? file.name : 'Firmware-.bin hier ablegen oder auswählen'}</strong>
            <span className="muted small">{file ? formatBytes(file.size) : 'maximal 1,5 MB'}</span>
            <input
              ref={fileRef}
              type="file"
              accept=".bin,application/octet-stream"
              className="visually-hidden"
              onChange={(e) => pickFile(e.target.files?.[0])}
            />
          </div>
          {fileError && <Callout tone="danger" title="Ungültige Datei">{fileError}</Callout>}
          {otaError && <Callout tone="danger" title="Update fehlgeschlagen">{otaError}</Callout>}
          {phase === 'done' && <Callout tone="success" title="Update abgeschlossen">Das Gerät startet neu.</Callout>}
          {(phase === 'uploading' || phase === 'installing') && (
            <div className="ota-progress">
              <div className="slider-head">
                <span className="field-label">{phase === 'uploading' ? 'Wird übertragen …' : 'Wird installiert, Gerät startet neu …'}</span>
                <span className="slider-value">{progress}%</span>
              </div>
              <ProgressBar value={progress} max={100} />
            </div>
          )}
          <ul className="ota-notes">
            <li>Bitte während des Updates nicht vom Strom trennen.</li>
            <li>Das Gerät startet nach erfolgreichem Schreiben automatisch neu.</li>
            <li>Einstellungen und WLAN-Zugangsdaten bleiben erhalten.</li>
          </ul>
          <div className="hero-actions">
            <Button icon={<FileUp size={15} />} onClick={() => void startOta()} disabled={!file || uploading} loading={uploading}>
              Firmware hochladen
            </Button>
            <Button variant="outline" icon={<RotateCcw size={15} />} onClick={() => setRebootOpen(true)}>
              Neu starten
            </Button>
          </div>
        </Card>
      </div>

      <Card
        eyebrow="SYSTEMPROTOKOLL"
        title="Protokoll"
        action={
          <Button variant="outline" size="sm" icon={<RefreshCw size={14} />} onClick={() => void loadLogs()} loading={logsLoading}>
            Aktualisieren
          </Button>
        }
      >
        <pre className="log-box" ref={logsRef}>
          {logs && logs.length > 0
            ? logs
                .map((l) => {
                  const sec = Math.max(0, l.t);
                  const mm = Math.floor(sec / 60);
                  const ss = (sec % 60).toFixed(1).padStart(4, '0');
                  return `[${String(mm).padStart(2, '0')}:${ss}] ${l.level} ${l.msg}`;
                })
                .join('\n')
            : logsLoading
              ? 'Lade Protokoll …'
              : 'Keine Einträge vorhanden.'}
        </pre>
      </Card>

      <Card eyebrow="WARTUNG" title="Neustart & Werkseinstellungen" className="danger-zone">
        <div className="danger-actions">
          <Button variant="outline" icon={<RotateCcw size={15} />} onClick={() => setRebootOpen(true)}>
            Gerät neu starten
          </Button>
          <Button variant="danger-ghost" icon={<ShieldAlert size={15} />} onClick={() => setResetOpen(true)}>
            Werkseinstellungen wiederherstellen
          </Button>
        </div>
        <p className="field-hint">Beim Zurücksetzen werden WLAN, Bambuddy-Zugang, Schrank-Geometrie und LED-Einstellungen gelöscht.</p>
      </Card>

      <Modal
        open={rebootOpen}
        title="Gerät neu starten?"
        onClose={() => setRebootOpen(false)}
        footer={
          <>
            <Button variant="ghost" onClick={() => setRebootOpen(false)}>Abbrechen</Button>
            <Button
              icon={<RotateCcw size={15} />}
              onClick={() => {
                setRebootOpen(false);
                void k.reboot();
              }}
            >
              Jetzt neu starten
            </Button>
          </>
        }
      >
        <p className="card-text">Das Gerät trennt kurz die Verbindung und ist nach wenigen Sekunden wieder erreichbar.</p>
      </Modal>

      <Modal
        open={resetOpen}
        title="Werkseinstellungen wiederherstellen?"
        onClose={() => setResetOpen(false)}
        footer={
          <>
            <Button variant="ghost" onClick={() => setResetOpen(false)}>Abbrechen</Button>
            <Button
              variant="danger"
              icon={<ShieldAlert size={15} />}
              disabled={resetText.trim().toUpperCase() !== 'RESET'}
              onClick={() => {
                setResetOpen(false);
                void k.factoryReset();
              }}
            >
              Alles zurücksetzen
            </Button>
          </>
        }
      >
        <p className="card-text">Diese Aktion löscht alle Einstellungen und startet das Gerät im Hotspot-Modus neu.</p>
        <TextField
          label="Bestätigung"
          placeholder="RESET eingeben"
          value={resetText}
          onChange={(e) => setResetText(e.target.value)}
          autoComplete="off"
          spellCheck={false}
        />
      </Modal>
    </>
  );
}
