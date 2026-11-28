'use strict';
// Novedades de Destacado: tipo (nuevo, actualización, próximamente), orden, fechas, relación con lo
// instalado, qué ya vio el usuario y avisos de plugins nuevos en el catálogo.
const test = require('node:test');
const assert = require('node:assert/strict');

const { validateCatalog } = require('../src/main/core/catalog');
const { buildNews, markSeen, catalogChanges, relativeDay, parseDay, MAX_ITEMS } = require('../src/main/core/news');

// Mediodía local del 28 de noviembre de 2026: «hoy» es 2026-11-28 en cualquier huso horario.
const NOW = new Date(2026, 10, 28, 12, 0, 0).getTime();
const DL = { win32: { url: 'https://x.test/p.zip', sha256: 'a'.repeat(64), size: 10 } };

function plugin(id, version, changelog, extra = {}) {
  return { id, name: id.toUpperCase(), version, status: 'available', downloads: DL, changelog, ...extra };
}
const catalogOf = (plugins, featured = null) => validateCatalog({ schema: 1, featured, plugins }).catalog;

test('novedades: fechas reales y relativas al día local', () => {
  assert.equal(parseDay('2026-11-28'), Date.UTC(2026, 10, 28));
  assert.equal(parseDay('2026-02-30'), null, 'día que no existe');
  assert.equal(parseDay('28/11/2026'), null);
  assert.equal(parseDay(undefined), null);
  const d = (s) => relativeDay(parseDay(s), NOW);
  assert.equal(d('2026-11-28'), 'hoy');
  assert.equal(d('2026-11-27'), 'ayer');
  assert.equal(d('2026-11-23'), 'hace 5 días');
  assert.equal(d('2026-11-07'), 'hace 3 semanas');
  assert.equal(d('2026-08-28'), 'hace 3 meses');
  assert.equal(d('2025-11-01'), '1 nov 2025', 'más de un año: la fecha');
  assert.equal(d('2026-12-02'), '2 dic', 'fecha futura: la fecha, nunca «hace -4 días»');
});

test('novedades: tipo, orden por fecha, cambios de la versión y relación con lo instalado', () => {
  const catalog = catalogOf([
    plugin('eq', '0.3.5', [
      { version: '0.3.5', date: '2026-11-20', items: ['a', 'b', 'c', 'd'] },
      { version: '0.3.4', date: '2026-11-01', items: ['viejo'] },
    ]),
    plugin('link', '0.1.0', [{ version: '0.1.0', date: '2026-11-28', items: ['primera'] }]),
    plugin('luma', '0.4.0', [{ version: '0.4.0', date: '2026-11-25', items: ['x'] }, { version: '0.3.0', date: '2026-11-10', items: ['y'] }]),
    { id: 'vox', name: 'VOX', version: '0.1.0', status: 'coming-soon', changelog: [{ version: '0.1.0', items: ['plan'] }] },
  ], 'eq');
  const installed = { eq: { version: '0.3.4' }, luma: { version: '0.4.0' } };
  const { items, unseen } = buildNews({ catalog, installed, seen: {}, platform: 'win32', now: NOW });
  assert.deepEqual(items.map((i) => i.key), ['link@0.1.0', 'luma@0.4.0', 'eq@0.3.5', 'vox@0.1.0'], 'más reciente primero; sin fecha al final');
  const by = Object.fromEntries(items.map((i) => [i.id, i]));
  assert.equal(by.link.kind, 'new', 'primera versión publicada: nuevo');
  assert.equal(by.eq.kind, 'update', 'hay versiones anteriores: actualización');
  assert.equal(by.vox.kind, 'soon');
  assert.equal(by.link.when, 'hoy');
  assert.equal(by.eq.when, 'hace 8 días');
  assert.equal(by.vox.when, '');
  assert.deepEqual(by.eq.changes, ['a', 'b', 'c'], 'como mucho tres cambios, de la versión actual');
  assert.deepEqual(by.eq.mine, { state: 'update', from: '0.3.4' }, 'tenés una versión anterior');
  assert.deepEqual(by.luma.mine, { state: 'installed' });
  assert.equal(by.luma.unseen, false, 'si ya tenés esta versión instalada, no es nuevo para vos');
  assert.equal(by.link.mine, null);
  assert.equal(unseen, 3);
});

test('novedades: lo visto deja de contar y vuelve a contar con la versión siguiente', () => {
  const v1 = catalogOf([plugin('eq', '0.3.4', [{ version: '0.3.4', date: '2026-11-20', items: ['a'] }])]);
  let seen = {};
  assert.equal(buildNews({ catalog: v1, seen, platform: 'win32', now: NOW }).unseen, 1);
  ({ seen } = markSeen(seen, v1, ['eq@0.3.4']));
  assert.deepEqual(seen, { eq: '0.3.4' });
  assert.equal(buildNews({ catalog: v1, seen, platform: 'win32', now: NOW }).unseen, 0);
  const v2 = catalogOf([plugin('eq', '0.3.5', [{ version: '0.3.5', date: '2026-11-27', items: ['b'] }, { version: '0.3.4', date: '2026-11-20', items: ['a'] }])]);
  const after = buildNews({ catalog: v2, seen, platform: 'win32', now: NOW });
  assert.equal(after.unseen, 1, 'la versión nueva es una novedad otra vez');
  assert.equal(after.items[0].kind, 'update');
});

test('novedades: marcar como visto solo acepta versiones del catálogo actual', () => {
  const catalog = catalogOf([plugin('eq', '0.3.5', [])]);
  const r = markSeen({ eq: '0.3.4' }, catalog, ['eq@0.3.4', 'nope@1.0.0', 'eq', '@0.3.5', 42, 'eq@0.3.5']);
  assert.deepEqual(r, { seen: { eq: '0.3.5' }, changed: true });
  assert.deepEqual(markSeen(r.seen, catalog, ['eq@0.3.5']), { seen: { eq: '0.3.5' }, changed: false }, 'repetir no cambia nada');
  assert.deepEqual(markSeen({}, catalog, 'eq@0.3.5'), { seen: {}, changed: false }, 'sin lista: nada');
});

test('novedades: recientes primero, se completa hasta tres y nunca más de seis', () => {
  const old = (id, date) => plugin(id, '1.0.0', [{ version: '1.0.0', date, items: ['x'] }]);
  const seenAll = (cat) => Object.fromEntries(cat.plugins.map((p) => [p.id, p.version]));
  // Todo visto y viejo: igual muestra las tres últimas versiones (Destacado nunca queda vacío).
  const ancient = catalogOf([old('pa', '2024-01-01'), old('pb', '2024-02-01'), old('pc', '2024-03-01'), old('pd', '2024-04-01')]);
  const r1 = buildNews({ catalog: ancient, seen: seenAll(ancient), platform: 'win32', now: NOW });
  assert.deepEqual(r1.items.map((i) => i.id), ['pd', 'pc', 'pb']);
  assert.equal(r1.unseen, 0);
  // Lo viejo y ya visto no entra si hay suficientes novedades recientes.
  const mixed = catalogOf([old('pa', '2026-11-01'), old('pb', '2026-11-02'), old('pc', '2026-11-03'), old('pz', '2024-01-01')]);
  const r2 = buildNews({ catalog: mixed, seen: seenAll(mixed), platform: 'win32', now: NOW });
  assert.deepEqual(r2.items.map((i) => i.id), ['pc', 'pb', 'pa']);
  // Lo que se muestra no depende de lo visto: nada desaparece mientras el usuario lo mira.
  const r3 = buildNews({ catalog: mixed, seen: {}, platform: 'win32', now: NOW });
  assert.deepEqual(r3.items.map((i) => i.id), ['pc', 'pb', 'pa'], 'lo viejo no es novedad aunque no lo hayas visto');
  assert.equal(r3.unseen, 3);
  // Sin fecha y próximos lanzamientos: siguen en la lista después de vistos.
  const undated = catalogOf([old('pa', '2026-11-01'), plugin('nd', '1.0.0', []), { id: 'soon', name: 'SOON', version: '0.1.0', status: 'coming-soon' }]);
  const keys = (seen) => buildNews({ catalog: undated, seen, platform: 'win32', now: NOW }).items.map((i) => i.key);
  assert.deepEqual(keys({}), keys({ pa: '1.0.0', nd: '1.0.0', soon: '0.1.0' }));
  // Una actualización pendiente de algo instalado entra aunque sea vieja.
  const r4 = buildNews({ catalog: mixed, installed: { pz: { version: '0.9.0' } }, platform: 'win32', now: NOW });
  assert.ok(r4.items.some((i) => i.id === 'pz' && i.mine?.state === 'update'));
  const many = catalogOf(Array.from({ length: 9 }, (_, i) => old(`p${i}`, `2026-11-${String(10 + i).padStart(2, '0')}`)));
  assert.equal(buildNews({ catalog: many, platform: 'win32', now: NOW }).items.length, MAX_ITEMS);
});

test('novedades: un plugin sin descarga para este sistema no aparece', () => {
  const catalog = catalogOf([
    plugin('mac', '1.0.0', [{ version: '1.0.0', date: '2026-11-27', items: ['x'] }], { downloads: { darwin: DL.win32 } }),
    plugin('win', '1.0.0', [{ version: '1.0.0', date: '2026-11-26', items: ['x'] }]),
  ]);
  assert.deepEqual(buildNews({ catalog, platform: 'win32', now: NOW }).items.map((i) => i.id), ['win']);
  assert.deepEqual(buildNews({ catalog: { plugins: [] }, platform: 'win32', now: NOW }), { items: [], unseen: 0 });
});

test('catálogo: avisos de plugins nuevos y de los que dejan de ser «Próximamente»', () => {
  const first = catalogOf([plugin('eq', '1.0.0', []), { id: 'vox', name: 'VOX', version: '0.1.0', status: 'coming-soon' }]);
  const c0 = catalogChanges(null, first);
  assert.deepEqual(c0.known, { eq: 'available', vox: 'coming-soon' });
  assert.deepEqual(c0.messages, [], 'la primera revisión solo guarda el punto de partida');
  const second = catalogOf([plugin('eq', '1.0.0', []), plugin('vox', '0.1.0', []), plugin('link', '0.1.0', []),
    { id: 'wave', name: 'WAVE', version: '0.1.0', status: 'coming-soon' }]);
  const c1 = catalogChanges(c0.known, second);
  assert.deepEqual(c1.added.map((p) => p.id), ['link', 'wave']);
  assert.deepEqual(c1.released.map((p) => p.id), ['vox']);
  assert.deepEqual(c1.messages, [
    { text: 'Nuevo plugin: LINK. Miralo en Destacado.', pluginId: 'link' },
    { text: 'Próximamente: WAVE. Podés pedir que te avisemos cuando salga.', pluginId: 'wave' },
  ], 'cada aviso lleva su plugin');
  assert.deepEqual(catalogChanges(c1.known, second).messages, [], 'sin cambios, sin avisos');
  const burst = catalogOf(Array.from({ length: 5 }, (_, i) => plugin(`n${i}`, '1.0.0', [])));
  assert.deepEqual(catalogChanges({ eq: 'available' }, burst).messages,
    [{ text: '5 plugins nuevos en el catálogo. Miralos en Destacado.', pluginId: null }], 'muchos de golpe: un solo aviso');
});
