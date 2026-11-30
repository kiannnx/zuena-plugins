// Versiones del launcher ZUENA Plugins: anotar cambios, preparar la versión y publicar lo que probó el CI.
// Ritmo (ver Obsidian-Vault/05-Cliente-Fabrica-VST-Gratis/Plan-de-Actualizaciones.md):
//   fix      martes y viernes   0.2.5 → 0.2.6   errores y ajustes
//   grande   primer lunes       0.2.x → 0.3.0   funciones nuevas
//
// Uso:  node tools/release.mjs nota "Texto que ve el usuario"   anota un cambio para la próxima versión
//       node tools/release.mjs estado                          versión actual, publicada, notas y próximas fechas
//       node tools/release.mjs preparar fix|grande             sube la versión, escribe el historial, prueba,
//                                                              commitea, exporta, sube y espera al CI
//       node tools/release.mjs publicar <corrida> [--si]       simula y publica lo que probó esa corrida
//
// Las notas son lo que ve el usuario en el launcher: frases cortas en castellano, sin marketing (máx. 200
// caracteres cada una y 8 por versión).
import { execFileSync, spawnSync } from 'node:child_process';
import { readFileSync, writeFileSync, existsSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { createInterface } from 'node:readline/promises';
import { fileURLToPath } from 'node:url';

const ROOT = join(dirname(fileURLToPath(import.meta.url)), '..');
const CLIENT = join(ROOT, 'Free-VST-Client');
const PKG = join(CLIENT, 'package.json');
const CHANGELOG = join(CLIENT, 'CHANGELOG.md');
const OSS = join(ROOT, 'publish', 'zuena-plugins');
const SOURCE_REPO = 'kiannnx/zuena-plugins';
const MANIFEST_URL = 'https://raw.githubusercontent.com/kiannnx/zuena-plugins-releases/main/launcher.json';
const MAX_NOTE = 200;
const MAX_NOTES = 8;
const KINDS = { fix: 'arreglos', grande: 'funciones nuevas' };

const run = (cmd, args, opts = {}) => (execFileSync(cmd, args, { encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'], ...opts }) ?? '').trim();
const fail = (msg) => { console.error(`✘ ${msg}`); process.exit(1); };
const readPkg = () => JSON.parse(readFileSync(PKG, 'utf8'));
const writePkg = (pkg) => writeFileSync(PKG, `${JSON.stringify(pkg, null, 2)}\n`);
const today = () => new Date().toISOString().slice(0, 10);

/** Versión siguiente: fix sube el último número; grande sube el del medio y reinicia el último. */
/**
 * Cambios que impiden preparar una versión: los modificados sin commitear. Los archivos sin seguimiento
 * (`??`, p. ej. trabajo de otra sesión) no entran ni al commit ni a la exportación (usa `git ls-files`),
 * así que no cambian lo que prueba el CI. package.json e historial son los que escribe `preparar`.
 */
export function blockingChanges(porcelain) {
  return porcelain.split(/\r?\n/)
    .filter((l) => l && !l.startsWith('??') && !/Free-VST-Client\/(package\.json|CHANGELOG\.md)$/.test(l));
}

export function nextVersion(version, kind) {
  const m = /^(\d+)\.(\d+)\.(\d+)$/.exec(version);
  if (!m) throw new Error(`Versión inválida: ${version}`);
  const [major, minor, patch] = m.slice(1).map(Number);
  if (kind === 'fix') return `${major}.${minor}.${patch + 1}`;
  if (kind === 'grande') return `${major}.${minor + 1}.0`;
  throw new Error('El tipo de versión es «fix» o «grande».');
}

/** Valida una nota para el usuario. Devuelve el motivo si no sirve, o null. */
export function checkNote(text, existing = []) {
  const t = String(text ?? '').trim();
  if (!t) return 'la nota está vacía';
  if (t.length > MAX_NOTE) return `la nota tiene ${t.length} caracteres (máximo ${MAX_NOTE})`;
  if (existing.includes(t)) return 'esa nota ya está anotada';
  if (existing.length >= MAX_NOTES) return `ya hay ${MAX_NOTES} notas para esta versión (el launcher muestra hasta ${MAX_NOTES})`;
  return null;
}

/** Próximas fechas del plan: fix martes y viernes; grande el primer lunes de cada mes. */
export function nextDates(from = new Date()) {
  const d = new Date(from.getFullYear(), from.getMonth(), from.getDate());
  const iso = (x) => `${x.getFullYear()}-${String(x.getMonth() + 1).padStart(2, '0')}-${String(x.getDate()).padStart(2, '0')}`;
  let fix = new Date(d);
  while (![2, 5].includes(fix.getDay())) fix.setDate(fix.getDate() + 1);
  const firstMonday = (y, mo) => { const x = new Date(y, mo, 1); while (x.getDay() !== 1) x.setDate(x.getDate() + 1); return x; };
  let big = firstMonday(d.getFullYear(), d.getMonth());
  if (big < d) big = firstMonday(d.getFullYear(), d.getMonth() + 1);
  return { fix: iso(fix), grande: iso(big) };
}

/** Entrada nueva al principio del historial (después del título). */
export function prependChangelog(text, { version, kind, date, notes }) {
  const head = '# Historial del launcher ZUENA Plugins\n\n';
  const body = text.startsWith(head) ? text.slice(head.length) : text.replace(/^# .*\n+/, '');
  const entry = `## v${version} · ${date} · ${kind === 'grande' ? 'versión grande' : 'arreglos'}\n\n${notes.map((n) => `- ${n}`).join('\n')}\n\n`;
  return `${head}${entry}${body}`;
}

async function publishedVersion() {
  try {
    const res = await fetch(`${MANIFEST_URL}?t=${Date.now()}`, { headers: { 'Cache-Control': 'no-cache' } });
    return res.ok ? (await res.json()).version : null;
  } catch { return null; }
}

function compare(a, b) {
  const pa = a.split('.').map(Number); const pb = b.split('.').map(Number);
  for (let i = 0; i < 3; i += 1) if (pa[i] !== pb[i]) return pa[i] > pb[i] ? 1 : -1;
  return 0;
}

async function cmdNota(text) {
  const pkg = readPkg();
  const notes = pkg.zuena.unreleased ?? [];
  const why = checkNote(text, notes);
  if (why) fail(why);
  pkg.zuena.unreleased = [...notes, String(text).trim()];
  writePkg(pkg);
  console.log(`✔ Anotada (${pkg.zuena.unreleased.length} para la próxima versión). Commiteá package.json junto con el cambio.`);
}

async function cmdEstado() {
  const pkg = readPkg();
  const published = await publishedVersion();
  const dates = nextDates();
  const branch = existsSync(OSS) ? run('git', ['branch', '--show-current'], { cwd: OSS }) : '(sin exportar)';
  console.log(`Versión en el código: v${pkg.version}`);
  console.log(`Versión publicada:    ${published ? `v${published}` : '(no se pudo leer)'}`);
  console.log(`Rama pública:         ${branch}${branch === 'main' ? '' : '  ⚠ las versiones salen de main'}`);
  console.log(`Próximo fix:          ${dates.fix} (v${nextVersion(pkg.version, 'fix')})`);
  console.log(`Próxima grande:       ${dates.grande} (v${nextVersion(pkg.version, 'grande')})`);
  const notes = pkg.zuena.unreleased ?? [];
  console.log(notes.length ? `Notas anotadas (${notes.length}):\n${notes.map((n) => `  - ${n}`).join('\n')}` : 'Notas anotadas: ninguna (node tools/release.mjs nota "…")');
}

async function waitCi(sha) {
  console.log(`Esperando la corrida del CI para ${sha.slice(0, 7)}…`);
  let id = null;
  for (let i = 0; i < 40 && !id; i += 1) {
    const runs = JSON.parse(run('gh', ['api', `repos/${SOURCE_REPO}/actions/runs?head_sha=${sha}`]));
    id = runs.workflow_runs.find((r) => r.name === 'build')?.id ?? null;
    if (!id) await new Promise((r) => setTimeout(r, 5000));
  }
  if (!id) fail('No apareció la corrida del CI. Revisá GitHub Actions.');
  const watch = spawnSync('gh', ['run', 'watch', String(id), '-R', SOURCE_REPO, '--exit-status', '--interval', '30'], { stdio: 'inherit' });
  if (watch.status !== 0) fail(`La corrida ${id} falló: https://github.com/${SOURCE_REPO}/actions/runs/${id}. Arreglá, anotá y prepará de nuevo.`);
  return id;
}

async function cmdPreparar(kind) {
  if (!KINDS[kind]) fail('Usá «preparar fix» o «preparar grande».');
  const pkg = readPkg();
  const notes = pkg.zuena.unreleased ?? [];
  if (!notes.length) fail('No hay notas anotadas: node tools/release.mjs nota "…" por cada cambio que ve el usuario.');
  const version = nextVersion(pkg.version, kind);
  const published = await publishedVersion();
  if (published && compare(version, published) <= 0) fail(`La v${version} no es mayor que la publicada (v${published}).`);
  // Solo entran package.json e historial: cualquier otro cambio del launcher tiene que estar commiteado.
  const dirty = blockingChanges(run('git', ['status', '--porcelain', '--', 'Free-VST-Client', 'tools', '.github'], { cwd: ROOT }));
  if (dirty.length) fail(`Hay cambios sin commitear en el launcher:\n${dirty.join('\n')}`);
  pkg.version = version;
  pkg.zuena.releaseNotes = notes;
  pkg.zuena.unreleased = [];
  writePkg(pkg);
  const previous = existsSync(CHANGELOG) ? readFileSync(CHANGELOG, 'utf8') : '# Historial del launcher ZUENA Plugins\n\n';
  writeFileSync(CHANGELOG, prependChangelog(previous, { version, kind, date: today(), notes }));
  console.log(`Launcher v${version} (${KINDS[kind]}): pruebas unitarias…`);
  const test = spawnSync('npm', ['test'], { cwd: CLIENT, stdio: 'inherit', shell: true });
  if (test.status !== 0) fail('Las pruebas unitarias fallaron: no se commiteó nada (package.json e historial quedaron modificados).');
  const message = `Launcher v${version}: ${KINDS[kind]}`;
  run('git', ['add', 'Free-VST-Client/package.json', 'Free-VST-Client/CHANGELOG.md'], { cwd: ROOT });
  run('git', ['commit', '-m', message], { cwd: ROOT });
  run(process.execPath, [join(ROOT, 'tools', 'oss', 'export.mjs'), '--commit', message], { cwd: ROOT });
  const branch = run('git', ['branch', '--show-current'], { cwd: OSS });
  run('git', ['push', 'origin', branch], { cwd: OSS });
  const sha = run('git', ['rev-parse', 'HEAD'], { cwd: OSS });
  const id = await waitCi(sha);
  console.log(`\n✔ v${version} lista y probada por el CI (corrida ${id}).`);
  console.log(`Publicar exactamente esto:  node tools/release.mjs publicar ${id}`);
}

async function cmdPublicar(id, yes) {
  if (!/^\d+$/.test(id ?? '')) fail('Indicá la corrida: node tools/release.mjs publicar <corrida>');
  const publish = (extra) => spawnSync(process.execPath, [join(ROOT, 'tools', 'publish.mjs'), '--from-ci', id, ...extra], { cwd: ROOT, stdio: 'inherit' });
  console.log('Simulación (no sube nada):');
  if (publish(['--dry-run']).status !== 0) fail('La simulación falló: no se publicó nada.');
  if (!yes) {
    const rl = createInterface({ input: process.stdin, output: process.stdout });
    const answer = (await rl.question(`\n¿Publicar la v${readPkg().version} para todos los usuarios? (si/no) `)).trim().toLowerCase();
    rl.close();
    if (answer !== 'si' && answer !== 'sí') fail('No se publicó nada.');
  }
  if (publish([]).status !== 0) fail('La publicación falló.');
  console.log(`\n✔ Publicada. Los launchers la descargan solos en la próxima revisión (al abrir, al volver a la ventana o cada 2 h).`);
}

// ¿Se ejecuta como comando (no importado por las pruebas)? Rutas resueltas y sin distinguir mayúsculas (EB-52).
const same = (a, b) => resolve(a).toLowerCase() === resolve(b).toLowerCase();
if (process.argv[1] && same(fileURLToPath(import.meta.url), process.argv[1])) {
  const [cmd, arg] = process.argv.slice(2);
  const actions = {
    nota: () => cmdNota(arg),
    estado: () => cmdEstado(),
    preparar: () => cmdPreparar(arg),
    publicar: () => cmdPublicar(arg, process.argv.includes('--si')),
  };
  if (!actions[cmd]) fail('Comandos: nota "…" · estado · preparar fix|grande · publicar <corrida> [--si]');
  actions[cmd]().catch((e) => fail(e.message));
}
