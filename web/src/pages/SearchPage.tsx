import { useEffect, useMemo, useRef, useState } from 'react';
import type { CSSProperties } from 'react';
import { MapPin, RefreshCw, Search, Sparkles, X } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card } from '../components/ui';
import { hexWithHash } from '../lib/format';
import { useBuddy } from '../lib/store';
import type { SpoolInfo } from '../lib/types';

function spoolTitle(sp: SpoolInfo): string {
  return [sp.material, sp.subtype].filter(Boolean).join(' ') || `Spule #${sp.id}`;
}

function spoolSub(sp: SpoolInfo): string {
  return [sp.brand, sp.colorName].filter(Boolean).join(' · ') || '–';
}

export function SearchPage() {
  const k = useBuddy();
  const s = k.status;
  const [query, setQuery] = useState(s?.inventory.search.query ?? '');
  const [shelfName, setShelfName] = useState('');
  const debounceRef = useRef<number | null>(null);
  const firstRun = useRef(true);

  useEffect(() => {
    if (firstRun.current) {
      firstRun.current = false;
      return;
    }
    if (debounceRef.current) window.clearTimeout(debounceRef.current);
    debounceRef.current = window.setTimeout(() => {
      void k.search(query.trim());
    }, 180);
    return () => {
      if (debounceRef.current) window.clearTimeout(debounceRef.current);
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [query]);

  const inv = s?.inventory;
  const led = s?.led;

  const shelves = useMemo(() => (led?.shelves ?? []).filter((sh) => sh.enabled), [led?.shelves]);
  const activeShelf = shelves.find((sh) => sh.name === shelfName)?.name ?? shelves[0]?.name ?? '';
  const activeCfg = shelves.find((sh) => sh.name === activeShelf);

  useEffect(() => {
    if (activeShelf && activeShelf !== shelfName) setShelfName(activeShelf);
  }, [activeShelf, shelfName]);

  const matchedIds = useMemo(() => new Set(inv?.search.matchedIds ?? []), [inv?.search.matchedIds]);
  const matchedSpools = useMemo(
    () => (inv?.spools ?? []).filter((sp) => matchedIds.has(sp.id)),
    [inv?.spools, matchedIds],
  );
  const placedMatched = matchedSpools.filter((sp) => sp.placed);
  const matchedOnShelf = placedMatched.filter((sp) => sp.shelf === activeShelf);

  const cellMap = useMemo(() => {
    const map = new Map<string, SpoolInfo[]>();
    for (const sp of inv?.spools ?? []) {
      if (!sp.placed) continue;
      const key = `${sp.shelf}|${sp.row}-${sp.col}`;
      const list = map.get(key);
      if (list) list.push(sp);
      else map.set(key, [sp]);
    }
    return map;
  }, [inv?.spools]);

  if (!s || !inv || !led) return <PageLoading />;

  const rows = Math.max(1, led.rows);
  const cols = Math.max(1, led.cols);
  const pixels = Math.max(1, led.pixelsPerSpool);
  const perShelfCount = rows * cols * pixels;
  const searchActive = inv.search.active;
  const highlight = hexWithHash(led.highlightColor);

  const clear = () => {
    setQuery('');
    void k.clearSearch();
  };

  return (
    <>
      <PageHeader
        eyebrow="SPULENSUCHE"
        title={
          <>
            Finde deine <span className="accent">Spule im Schrank.</span>
          </>
        }
        lead="Suche in deinem Bambuddy-Bestand und markiere alle Treffer direkt am Spulenschrank mit dem WS2812B-LED-Band."
        action={
          <Button
            variant="outline"
            icon={<RefreshCw size={15} />}
            onClick={() => void k.refreshInventory()}
            loading={inv.loading}
          >
            Bestand aktualisieren
          </Button>
        }
      />

      {!inv.configured && (
        <Callout tone="warning" title="Bambuddy ist noch nicht verbunden">
          Hinterlege unter <a className="inline-link" href="#/settings">Einstellungen</a> die Bambuddy-Adresse und den API-Key,
          damit der Spulenbestand geladen werden kann.
        </Callout>
      )}
      {inv.error && (
        <Callout tone="danger" title="Bestand konnte nicht geladen werden">
          {inv.error}
        </Callout>
      )}

      <div className="buddy-hero">
        <div className="buddy-search-box">
          <Search size={22} className="buddy-search-icon" />
          <input
            className="buddy-search-input"
            value={query}
            onChange={(e) => setQuery(e.target.value)}
            placeholder="Material, Marke, Farbe, Spule #25 oder Ort (z. B. Row 4 Col 1) …"
            autoComplete="off"
            spellCheck={false}
            aria-label="Spulen suchen"
          />
          {query.length > 0 && (
            <button type="button" className="buddy-search-clear" onClick={clear} aria-label="Suche löschen">
              <X size={18} />
            </button>
          )}
        </div>
        <div className="buddy-search-hint">
          <Sparkles size={14} />
          <span>
            {query.trim() === ''
              ? 'Tippe einen Suchbegriff ein – Treffer leuchten am LED-Band und im Schrankraster.'
              : `${matchedSpools.length} Treffer · ${placedMatched.length} im Schrank markiert`}
          </span>
          {inv.loaded && (
            <span className="buddy-search-meta">
              {inv.spoolCount} Spulen · {inv.placedCount} im Schrank · {rows}×{cols} · {shelves.length}{' '}
              {shelves.length === 1 ? 'Regal' : 'Regale'}
            </span>
          )}
        </div>
      </div>

      <div className="buddy-layout">
        <div className="buddy-left">
          <Card
            eyebrow={`REGAL ${activeShelf || '–'}`}
            title="Spulenschrank"
            subtitle={`${rows} Reihen × ${cols} Spalten · ${pixels} Pixel pro Spule${activeCfg ? ` · GPIO ${activeCfg.pin}` : ''} · Start oben links im Zickzack`}
            action={
              <Badge tone={searchActive ? 'accent' : 'neutral'} dot>
                {searchActive ? `${placedMatched.length} markiert` : 'bereit'}
              </Badge>
            }
          >
            {shelves.length > 1 && (
              <div className="cabinet-tabs" role="tablist" aria-label="Regal wählen">
                {shelves.map((sh) => {
                  const hits = placedMatched.filter((sp) => sp.shelf === sh.name).length;
                  return (
                    <button
                      key={sh.name}
                      type="button"
                      role="tab"
                      aria-selected={sh.name === activeShelf}
                      className={`cabinet-tab ${sh.name === activeShelf ? 'is-active' : ''}`}
                      onClick={() => setShelfName(sh.name)}
                    >
                      <span>{sh.name}</span>
                      <small>GPIO {sh.pin}</small>
                      {searchActive && <i className="cabinet-tab-hit">{hits}</i>}
                    </button>
                  );
                })}
              </div>
            )}

            {!activeShelf && (
              <Callout tone="warning" title="Kein Regal aktiviert">
                Aktiviere unter <a className="inline-link" href="#/settings">Einstellungen</a> mindestens ein Regal.
              </Callout>
            )}

            <div className="cabinet-grid" style={{ gridTemplateColumns: `repeat(${cols}, minmax(0, 1fr))` }}>
              {Array.from({ length: rows }, (_, r) => r + 1).map((row) =>
                Array.from({ length: cols }, (_, c) => c + 1).map((col) => {
                  const cellSpools = cellMap.get(`${activeShelf}|${row}-${col}`) ?? [];
                  const first = cellSpools[0];
                  const isMatched = cellSpools.some((sp) => matchedIds.has(sp.id));
                  return (
                    <div
                      key={`${row}-${col}`}
                      className={`cabinet-cell ${first ? 'is-occupied' : ''} ${isMatched ? 'is-match' : ''}`}
                      style={isMatched ? ({ ['--glow' as string]: highlight } as CSSProperties) : undefined}
                    >
                      <div className="cabinet-cell-top">
                        <span className="cabinet-coord">
                          R{row} · C{col}
                        </span>
                        {first && (
                          <span className="cabinet-id">
                            #{first.id}
                            {cellSpools.length > 1 ? ` +${cellSpools.length - 1}` : ''}
                          </span>
                        )}
                      </div>
                      {first ? (
                        <>
                          <div className="cabinet-spool-line">
                            <span
                              className="spool-dot"
                              style={{ background: hexWithHash(first.colorHex) }}
                              aria-hidden="true"
                            />
                            <strong>{spoolTitle(first)}</strong>
                          </div>
                          <div className="cabinet-spool-sub">{spoolSub(first)}</div>
                          {cellSpools.length > 1 && (
                            <div className="cabinet-extra">+{cellSpools.length - 1} weitere</div>
                          )}
                        </>
                      ) : (
                        <div className="cabinet-empty">leer</div>
                      )}
                    </div>
                  );
                }),
              )}
            </div>

            <div className="strip-preview-wrap">
              <div className="strip-preview-head">
                <span className="field-label">
                  LED-Streifen · {activeShelf || '–'}
                  {activeCfg ? ` · GPIO ${activeCfg.pin}` : ''} · {perShelfCount} LEDs
                </span>
                <span className="muted small">Start oben links · Zickzack · {pixels} Pixel je Spule</span>
              </div>
              <div className="strip-preview">
                {Array.from({ length: rows }, (_, r) => r + 1).flatMap((row) => {
                  const colOrder =
                    row % 2 === 1
                      ? Array.from({ length: cols }, (_, c) => c + 1)
                      : Array.from({ length: cols }, (_, c) => cols - c);
                  return colOrder.map((col) => {
                    const cellSpools = cellMap.get(`${activeShelf}|${row}-${col}`) ?? [];
                    const on = cellSpools.some((sp) => matchedIds.has(sp.id));
                    return (
                      <div key={`${row}-${col}`} className={`strip-cell ${on ? 'is-on' : ''}`}>
                        {Array.from({ length: pixels }, (_, p) => (
                          <i
                            key={p}
                            className="strip-led"
                            style={
                              on
                                ? ({ ['--glow' as string]: highlight } as CSSProperties)
                                : undefined
                            }
                          />
                        ))}
                      </div>
                    );
                  });
                })}
              </div>
            </div>
          </Card>
        </div>

        <div className="buddy-right">
          <Card
            eyebrow="TREFFER"
            title={searchActive ? `${matchedSpools.length} passende Spule${matchedSpools.length === 1 ? '' : 'n'}` : 'Suchergebnisse'}
            subtitle={
              searchActive
                ? `Suchbegriff: „${inv.search.query}“`
                : 'Die Treffer werden am LED-Streifen im Schrank markiert.'
            }
            action={
              searchActive ? (
                <Button variant="ghost" size="sm" icon={<X size={14} />} onClick={clear}>
                  Leeren
                </Button>
              ) : undefined
            }
          >
            {!searchActive ? (
              <div className="buddy-empty-state">
                <Search size={30} />
                <strong>Noch keine Suche aktiv</strong>
                <span className="muted small">
                  Suche nach Material, Marke, Farbe, Spulennummer oder Regalposition. Die gefundenen Spulen leuchten
                  am Schrank und werden hier aufgelistet.
                </span>
              </div>
            ) : matchedSpools.length === 0 ? (
              <div className="buddy-empty-state">
                <X size={30} />
                <strong>Keine Spule gefunden</strong>
                <span className="muted small">Versuche einen anderen Begriff oder prüfe den Spulenbestand.</span>
              </div>
            ) : (
              <ul className="buddy-result-list">
                {matchedSpools.map((sp) => (
                  <li key={sp.id} className={`buddy-result ${sp.placed ? 'is-placed' : ''}`}>
                    <span className="spool-dot spool-dot-lg" style={{ background: hexWithHash(sp.colorHex) }} />
                    <div className="buddy-result-copy">
                      <div className="buddy-result-title">
                        <strong>{spoolTitle(sp)}</strong>
                        <span className="spool-id-chip">#{sp.id}</span>
                      </div>
                      <div className="buddy-result-sub">{spoolSub(sp)}</div>
                      <div className="buddy-result-loc">
                        <MapPin size={13} />
                        {sp.placed ? (
                          <span>
                            {sp.shelf} · Reihe {sp.row} · Spalte {sp.col}
                          </span>
                        ) : (
                          <span className="muted">Kein Schrankplatz zugeordnet</span>
                        )}
                      </div>
                    </div>
                  </li>
                ))}
              </ul>
            )}
          </Card>

          <Card eyebrow="SCHRANK" title="Belegung auf einen Blick">
            <div className="buddy-mini-stats">
              <div>
                <span className="mini-stat-label">Spulen gesamt</span>
                <strong>{inv.spoolCount}</strong>
              </div>
              <div>
                <span className="mini-stat-label">Im Schrank</span>
                <strong>{inv.placedCount}</strong>
              </div>
              <div>
                <span className="mini-stat-label">Markiert</span>
                <strong className="accent">{placedMatched.length}</strong>
              </div>
            </div>
            <p className="field-hint">
              Jede belegte Zelle belegt {pixels} LEDs. Das Raster folgt der realen Kabelführung: Reihe 1 von links nach
              rechts, Reihe 2 von rechts nach links, usw. Jedes aktive Regal hat einen eigenen LED-Streifen
              ({matchedOnShelf.length} Treffer auf {activeShelf || '–'}).
            </p>
          </Card>
        </div>
      </div>
    </>
  );
}
