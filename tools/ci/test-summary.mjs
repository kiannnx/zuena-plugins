#!/usr/bin/env node
// Resume los informes JUnit de una carpeta (Catch2 y node --test) en una tabla para el resumen del CI.
// Uso: node tools/ci/test-summary.mjs <carpeta> "<título>"
// Escribe la tabla en $GITHUB_STEP_SUMMARY (o en la consola fuera del CI). Sale con 1 si no hay informes,
// para que una prueba que no llegó a correr no pase como «sin fallas».
import { readdirSync, readFileSync, appendFileSync, existsSync } from 'node:fs';
import { join, basename } from 'node:path';

const [dir, title = 'Pruebas'] = process.argv.slice(2);
if (!dir) { console.error('Uso: test-summary.mjs <carpeta> "<título>"'); process.exit(2); }

const files = existsSync(dir) ? readdirSync(dir).filter((f) => f.endsWith('.xml')).sort() : [];
if (!files.length) { console.error(`No hay informes JUnit en ${dir}`); process.exit(1); }

/** Cuenta casos, fallas y omitidos de un informe JUnit (los dos formatos usan <testcase>, <failure>, <error>, <skipped>). */
function summarize(xml) {
  // Los atributos van entre comillas y pueden tener «>» (un nombre como «archivos grandes (> 64 KB)»).
  const cases = xml.match(/<testcase\b(?:[^>"]|"[^"]*")*?(\/>|>[\s\S]*?<\/testcase>)/g) ?? [];
  let failed = 0; let skipped = 0; let seconds = 0;
  for (const c of cases) {
    if (/<(failure|error)\b/.test(c)) failed++;
    else if (/<skipped\b/.test(c)) skipped++;
    const t = /\btime="([\d.]+)"/.exec(c);
    if (t) seconds += Number(t[1]);
  }
  return { total: cases.length, failed, skipped, passed: cases.length - failed - skipped, seconds };
}

const rows = files.map((f) => ({ name: basename(f, '.xml'), ...summarize(readFileSync(join(dir, f), 'utf8')) }));
const sum = rows.reduce((a, r) => ({ total: a.total + r.total, failed: a.failed + r.failed, skipped: a.skipped + r.skipped, passed: a.passed + r.passed }), { total: 0, failed: 0, skipped: 0, passed: 0 });
const lines = [
  `### ${title}: ${sum.failed ? `${sum.failed} con fallas` : 'sin fallas'} (${sum.passed} de ${sum.total})`,
  '| Informe | Pasaron | Fallaron | Omitidas | Tiempo |', '|---|---:|---:|---:|---:|',
  ...rows.map((r) => `| ${r.name} | ${r.passed} | ${r.failed} | ${r.skipped} | ${r.seconds.toFixed(1)} s |`),
  '',
];
const out = lines.join('\n') + '\n';
if (process.env.GITHUB_STEP_SUMMARY) appendFileSync(process.env.GITHUB_STEP_SUMMARY, out, 'utf8');
console.log(out);
const empty = rows.filter((r) => r.total === 0).map((r) => r.name);
if (empty.length) { console.error(`Informes sin pruebas: ${empty.join(', ')}`); process.exit(1); }
