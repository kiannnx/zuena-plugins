'use strict';
// Herramienta de versiones (tools/release.mjs): número de versión, notas, fechas del plan e historial.
const test = require('node:test');
const assert = require('node:assert/strict');
const path = require('node:path');
const { pathToFileURL } = require('node:url');

const load = () => import(pathToFileURL(path.join(__dirname, '..', '..', 'tools', 'release.mjs')).href);

test('versiones: fix sube el último número; grande sube el del medio y reinicia el último', async () => {
  const { nextVersion } = await load();
  assert.equal(nextVersion('0.2.5', 'fix'), '0.2.6');
  assert.equal(nextVersion('0.2.9', 'fix'), '0.2.10');
  assert.equal(nextVersion('0.2.5', 'grande'), '0.3.0');
  assert.equal(nextVersion('1.9.3', 'grande'), '1.10.0');
  assert.throws(() => nextVersion('0.2', 'fix'), /Versión inválida/);
  assert.throws(() => nextVersion('0.2.5', 'mayor'), /fix.*grande/);
});

test('preparar: frenan los cambios sin commitear, no los archivos sin seguimiento ni package.json/historial', async () => {
  const { blockingChanges } = await load();
  const porcelain = [
    '?? tools/laboratorio-sintesis.py',
    ' M Free-VST-Client/package.json',
    ' M Free-VST-Client/CHANGELOG.md',
    ' M Free-VST-Client/src/renderer/js/app.js',
    'A  tools/nuevo.mjs',
    '',
  ].join('\r\n');
  assert.deepEqual(blockingChanges(porcelain), [' M Free-VST-Client/src/renderer/js/app.js', 'A  tools/nuevo.mjs']);
  assert.deepEqual(blockingChanges('?? tools/x.py\n'), []);
});

test('notas: cortas, sin repetir y como mucho 8 por versión (lo que muestra el launcher)', async () => {
  const { checkNote } = await load();
  assert.equal(checkNote('Corrige el botón de grabar.', []), null);
  assert.match(checkNote('   ', []), /vacía/);
  assert.match(checkNote('x'.repeat(201), []), /201 caracteres/);
  assert.match(checkNote('Igual', ['Igual']), /ya está anotada/);
  assert.match(checkNote('Novena', Array.from({ length: 8 }, (_, i) => `n${i}`)), /ya hay 8/);
});

test('plan: fix el próximo martes o viernes; grande el primer lunes del mes', async () => {
  const { nextDates } = await load();
  // Domingo 29 de noviembre de 2026.
  assert.deepEqual(nextDates(new Date(2026, 10, 29, 15)), { fix: '2026-12-01', grande: '2026-12-07' });
  // Martes 1 de diciembre: el fix es ese mismo día; el primer lunes de diciembre todavía no pasó.
  assert.deepEqual(nextDates(new Date(2026, 11, 1, 9)), { fix: '2026-12-01', grande: '2026-12-07' });
  // Lunes 7 de diciembre (primer lunes): la grande es hoy; el fix, el martes.
  assert.deepEqual(nextDates(new Date(2026, 11, 7, 9)), { fix: '2026-12-08', grande: '2026-12-07' });
  // Martes 8: la próxima grande es el primer lunes de enero.
  assert.deepEqual(nextDates(new Date(2026, 11, 8, 9)), { fix: '2026-12-08', grande: '2027-01-04' });
});

test('historial: la versión nueva va arriba, debajo del título', async () => {
  const { prependChangelog } = await load();
  const base = '# Historial del launcher ZUENA Plugins\n\n## v0.2.5 · 2026-11-29 · arreglos\n\n- Viejo\n';
  const out = prependChangelog(base, { version: '0.2.6', kind: 'fix', date: '2026-12-01', notes: ['Uno', 'Dos'] });
  assert.equal(out, '# Historial del launcher ZUENA Plugins\n\n## v0.2.6 · 2026-12-01 · arreglos\n\n- Uno\n- Dos\n\n## v0.2.5 · 2026-11-29 · arreglos\n\n- Viejo\n');
  const big = prependChangelog('# Historial del launcher ZUENA Plugins\n\n', { version: '0.3.0', kind: 'grande', date: '2027-01-04', notes: ['X'] });
  assert.match(big, /## v0\.3\.0 · 2027-01-04 · versión grande\n\n- X\n/);
});
