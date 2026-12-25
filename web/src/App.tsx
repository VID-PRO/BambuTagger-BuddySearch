import { useCallback, useEffect, useState } from 'react';
import { Check, Cpu, Info, LayoutGrid, Link2, Search as SearchIcon, Settings as SettingsIcon, TriangleAlert, Wifi, WifiOff, X } from 'lucide-react';
import logoUrl from './assets/bambutagger.png';
import { Badge, Button } from './components/ui';
import { useBuddy } from './lib/store';
import { FirmwarePage } from './pages/FirmwarePage';
import { SearchPage } from './pages/SearchPage';
import { SettingsPage } from './pages/SettingsPage';

type Route = 'search' | 'settings' | 'firmware';

const ROUTES: { id: Route; label: string; icon: React.ReactNode; hash: string }[] = [
  { id: 'search', label: 'Spulensuche', icon: <SearchIcon size={18} />, hash: '#/' },
  { id: 'settings', label: 'Einstellungen', icon: <SettingsIcon size={18} />, hash: '#/settings' },
  { id: 'firmware', label: 'Firmware', icon: <Cpu size={18} />, hash: '#/firmware' },
];

function parseHash(): Route {
  const raw = window.location.hash.replace(/^#\/?/, '').split('?')[0].toLowerCase();
  const found = ROUTES.find((r) => r.id === raw);
  return found ? found.id : 'search';
}

function useRoute(): Route {
  const [route, setRoute] = useState<Route>(() => parseHash());
  useEffect(() => {
    const onChange = () => {
      setRoute(parseHash());
      window.scrollTo({ top: 0, behavior: 'instant' as ScrollBehavior });
    };
    window.addEventListener('hashchange', onChange);
    return () => window.removeEventListener('hashchange', onChange);
  }, []);
  return route;
}

function ConnectionPill() {
  const k = useBuddy();
  if (k.mode === 'demo') return <Badge tone="warning" dot>DEMO-MODUS</Badge>;
  if (!k.connected) return <Badge tone="danger" dot>GETRENNT</Badge>;
  return <Badge tone="accent" dot>GERÄT ONLINE</Badge>;
}

function Sidebar({ route }: { route: Route }) {
  const k = useBuddy();
  const s = k.status;
  return (
    <aside className="sidebar">
      <a className="brand" href="#/">
        <img src={logoUrl} className="brand-logo" alt="BambuTagger Logo" />
        <span className="brand-copy">
          <span className="brand-name">BambuTagger</span>
          <span className="brand-sub">BUDDYSEARCH</span>
        </span>
      </a>

      <nav className="nav" aria-label="Hauptnavigation">
        {ROUTES.map((r) => (
          <a key={r.id} href={r.hash} className={`nav-item ${route === r.id ? 'is-active' : ''}`}>
            {r.icon}
            <span>{r.label}</span>
          </a>
        ))}
      </nav>

      <div className="sidebar-foot">
        <div className="device-card">
          <div className="device-card-top">
            <span className={`conn-dot ${k.mode === 'demo' ? 'is-demo' : k.connected ? 'is-on' : 'is-off'}`} />
            <span className="device-card-title">
              {k.mode === 'demo' ? 'Browser-Demo' : k.connected ? 'BuddySearch online' : 'Gerät getrennt'}
            </span>
          </div>
          {k.mode === 'demo' ? (
            <>
              <span className="device-card-sub">Simulation ohne Hardware</span>
              <Button variant="outline" size="sm" icon={<Link2 size={14} />} onClick={() => { window.location.href = window.location.pathname; }}>
                Gerät verbinden
              </Button>
            </>
          ) : (
            <>
              <span className="device-card-sub">
                v{s?.meta.version ?? '–'} · {s?.network.ip || s?.network.apIp || '–'}
              </span>
              <span className="device-card-sub">
                {s?.network.staConnected ? <Wifi size={12} /> : <WifiOff size={12} />} {s?.network.staConnected ? s.network.ssid : 'Hotspot-Modus'}
              </span>
              <button type="button" className="link-btn subtle" onClick={() => { window.location.href = '?demo=1'; }}>
                Demo-Modus testen
              </button>
            </>
          )}
        </div>
        <div className="sidebar-credit">
          by <a href="https://www.bambutagger.de" target="_blank" rel="noreferrer">BambuTagger</a>
        </div>
      </div>
    </aside>
  );
}

function ToastHost() {
  const k = useBuddy();
  return (
    <div className="toast-host" aria-live="polite">
      {k.toasts.map((t) => (
        <div key={t.id} className={`toast toast-${t.kind}`}>
          <span className="toast-icon">
            {t.kind === 'ok' ? <Check size={16} /> : t.kind === 'error' ? <TriangleAlert size={16} /> : <Info size={16} />}
          </span>
          <span className="toast-text">{t.text}</span>
          <button type="button" className="toast-close" onClick={() => k.dismissToast(t.id)} aria-label="Schließen">
            <X size={14} />
          </button>
        </div>
      ))}
    </div>
  );
}

export default function App() {
  const k = useBuddy();
  const route = useRoute();

  if (!k.ready) {
    return (
      <div className="splash">
        <img src={logoUrl} className="splash-logo" alt="BambuTagger Logo" />
        <div className="splash-title">BambuTagger <span>BUDDYSEARCH</span></div>
        <div className="splash-sub">Verbinde mit deiner Spulensuche …</div>
        <div className="splash-bar"><i /></div>
      </div>
    );
  }

  if (!k.status || !k.config) {
    return (
      <div className="splash">
        <img src={logoUrl} className="splash-logo" alt="BambuTagger Logo" />
        <div className="splash-title">Keine Verbindung</div>
        <div className="splash-sub">{k.lastError || 'Das Gerät antwortet nicht.'}</div>
        <div className="inline-flex gap-sm">
          <Button onClick={() => location.reload()}>Neu laden</Button>
          <Button variant="ghost" onClick={() => k.switchToDemo()}>Demo-Modus</Button>
        </div>
      </div>
    );
  }

  const page =
    route === 'settings' ? <SettingsPage /> : route === 'firmware' ? <FirmwarePage /> : <SearchPage />;

  return (
    <div className="app">
      <Sidebar route={route} />

      <div className="main-col">
        <header className="mobile-bar">
          <a className="brand" href="#/">
            <img src={logoUrl} className="brand-logo" alt="BambuTagger Logo" />
            <span className="brand-copy">
              <span className="brand-name">BambuTagger</span>
              <span className="brand-sub">BUDDYSEARCH</span>
            </span>
          </a>
          <ConnectionPill />
        </header>

        <nav className="mobile-nav" aria-label="Navigation">
          {ROUTES.map((r) => (
            <a key={r.id} href={r.hash} className={`mobile-nav-item ${route === r.id ? 'is-active' : ''}`}>
              {r.icon}
              <span>{r.label}</span>
            </a>
          ))}
        </nav>

        {k.mode === 'demo' && (
          <div className="demo-banner">
            <span className="demo-banner-dot" />
            <span className="demo-banner-text">
              <strong>Demo-Modus:</strong> Simulation im Browser – kein Gerät verbunden.
            </span>
            <button type="button" className="demo-banner-btn" onClick={() => { window.location.href = window.location.pathname; }}>
              <Link2 size={14} /> Mit Gerät verbinden
            </button>
          </div>
        )}
        {k.mode !== 'demo' && !k.connected && (
          <div className="demo-banner is-offline">
            <span className="demo-banner-dot" />
            <span className="demo-banner-text">
              <strong>Verbindung unterbrochen:</strong> {k.lastError || 'Das Gerät antwortet nicht.'} Die Seite verbindet sich automatisch wieder.
            </span>
          </div>
        )}

        <div className="content-wrap">
          <main className="content" key={route} data-page={route}>
            {page}
          </main>
        </div>

        <footer className="site-footer">
          <span>© 2026 BambuTagger · BambuTagger-BuddySearch v{k.status.meta.version}</span>
          <span className="footer-sep">·</span>
          <a href="https://www.bambutagger.de" target="_blank" rel="noreferrer">bambutagger.de</a>
          <span className="footer-sep">·</span>
          <span>Kein offizielles Produkt von Bambu Lab.</span>
        </footer>
      </div>

      <ToastHost />
    </div>
  );
}
