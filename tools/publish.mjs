// Publica ZUENA Plugins en internet para que los launchers de los usuarios lo reciban:
//  1. Sube cada plugin (zip + vídeo + capturas) a una release de GitHub `<id>-v<versión>`.
//  2. Empaqueta el launcher, lo sube a `launcher-v<versión>` y escribe launcher.json (autoactualización).
//  3. Escribe catalog.json con URLs https y lo empuja al repositorio PÚBLICO de publicación,
//     que contiene SOLO binarios y catálogo (el código fuente sigue privado).
//
// Uso:  node tools/publish.mjs                 (publica todo)
//       node tools/publish.mjs --dry-run       (muestra qué haría, sin subir nada)
//       node tools/publish.mjs --plugins-only  (plugins y catálogo; el launcher publicado no cambia)
//       node tools/publish.mjs --web-only      (solo la página de descarga en GitHub Pages)
//       node tools/publish.mjs --installer-only (instalador para el launcher ya publicado)
//       node tools/publish.mjs --from-ci <corrida>  (launcher armado y probado por esa corrida del CI; recomendado)
//       node tools/publish.mjs --from-ci <corrida> --plugins-only  (plugins con versión nueva, empaquetados con
//                                                  los VST3 que compiló y probó esa corrida; el launcher no cambia)
// La página de descarga (web/descarga) se publica siempre en la raíz del repositorio público.
// Requisitos: `gh` autenticado. Antes: tools\build.cmd, `npm run pack:eq -- --all` y el render de vídeos.
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { createRequire } from 'node:module';
import { existsSync, readFileSync, statSync, writeFileSync, mkdirSync, rmSync, renameSync, cpSync } from 'node:fs';
import { basename, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const require = createRequire(import.meta.url);
const ROOT = join(dirname(fileURLToPath(import.meta.url)), '..');
const CLIENT = join(ROOT, 'Free-VST-Client');
const PACKAGES = join(CLIENT, 'catalog', 'packages');
const { RELEASES_REPO: REPO, PRODUCT } = require(join(CLIENT, 'src', 'main', 'core', 'distribution.js'));
const { validateCatalog } = require(join(CLIENT, 'src', 'main', 'core', 'catalog.js'));
const { buildSetup, verifySetup, setupName, zipName } = require(join(CLIENT, 'build', 'setup.js'));
const { buildRelease, checkRelease, OUT: RELEASE_DIR } = require(join(CLIENT, 'build', 'release-launcher.js'));
const PUB = join(ROOT, 'publish', 'zuena-plugins-releases');
// Código abierto exportado (lo que compila y prueba el CI) y su repositorio.
const OSS = join(ROOT, 'publish', 'zuena-plugins');
const SOURCE_REPO = 'kiannnx/zuena-plugins';
const LAUNCHER_JOB = 'Launcher';
// Aviso para quien tiene 0.2.3 o 0.2.4: su actualizador no puede reemplazar la carpeta (EB-50).
const LEGACY_UPDATER_NOTE = 'Si tenés la 0.2.3 o la 0.2.4 y al reiniciar sigue la misma versión, instalá esta con el instalador de kiannnx.github.io/zuena-plugins-releases: va encima, sin desinstalar. Es una sola vez.';
if (LEGACY_UPDATER_NOTE.length > 200) throw new Error('El aviso para 0.2.3 y 0.2.4 supera los 200 caracteres que muestra el launcher.');
const DRY = process.argv.includes('--dry-run');
// --from-ci <corrida>: publica el launcher que armó y probó esa corrida del CI (no se arma nada en este equipo).
const FROM_CI = process.argv.includes('--from-ci') ? (process.argv[process.argv.indexOf('--from-ci') + 1] ?? '') : null;
// Solo plugins y catálogo: no empaqueta ni sube el launcher (útil si el launcher local tiene trabajo sin terminar).
const PLUGINS_ONLY = process.argv.includes('--plugins-only');
const WEB_ONLY = process.argv.includes('--web-only');
const INSTALLER_ONLY = process.argv.includes('--installer-only');
// Solo el README del repositorio público, a partir del launcher.json y catalog.json ya publicados.
const README_ONLY = process.argv.includes('--readme-only');
const WEB = join(ROOT, 'web', 'descarga');
const WEB_FILES = ['index.html', 'site.css', 'site.js', 'assets', '.nojekyll'];
const [OWNER, NAME] = REPO.split('/');
const PAGES_URL = `https://${OWNER.toLowerCase()}.github.io/${NAME}/`;

// Con stdio 'inherit' execFileSync devuelve null: se normaliza a texto vacío.
const run = (cmd, args, opts = {}) => (execFileSync(cmd, args, { encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'], ...opts }) ?? '').trim();
const gh = (...args) => run('gh', args);
const sh = (cmd, args, opts) => (DRY ? console.log(`  [simulado] ${cmd} ${args.join(' ')}`) : run(cmd, args, opts));
const sha256 = (file) => createHash('sha256').update(readFileSync(file)).digest('hex');
const assetUrl = (tag, file) => `https://github.com/${REPO}/releases/download/${tag}/${encodeURIComponent(file)}`;
const releaseExists = (tag) => { try { gh('release', 'view', tag, '-R', REPO, '--json', 'tagName'); return true; } catch { return false; } };

function ensureRepo() {
  try {
    gh('repo', 'view', REPO, '--json', 'name');
  } catch {
    console.log(`Creando el repositorio público ${REPO} (solo binarios y catálogo)…`);
    sh('gh', ['repo', 'create', REPO, '--public', '--description', 'ZUENA Plugins: catálogo y descargas del launcher (solo binarios).']);
  }
  if (!existsSync(join(PUB, '.git'))) {
    mkdirSync(dirname(PUB), { recursive: true });
    if (DRY) { console.log(`  [simulado] gh repo clone ${REPO} ${PUB}`); return; }
    try {
      gh('repo', 'clone', REPO, PUB);
    } catch {
      // Repositorio recién creado y vacío: se inicializa localmente.
      mkdirSync(PUB, { recursive: true });
      run('git', ['init', '-b', 'main'], { cwd: PUB });
      run('git', ['remote', 'add', 'origin', `https://github.com/${REPO}.git`], { cwd: PUB });
    }
  } else if (!DRY) {
    try { run('git', ['pull', '--ff-only'], { cwd: PUB }); } catch { /* repo vacío todavía */ }
  }
  // GitHub no crea releases en un repositorio vacío: hace falta un primer commit para las etiquetas.
  if (!DRY) {
    let hasCommit = true;
    try { run('git', ['rev-parse', '--verify', 'HEAD'], { cwd: PUB }); } catch { hasCommit = false; }
    if (!hasCommit) {
      writeFileSync(join(PUB, 'README.md'), '# ZUENA Plugins · descargas\n\nCatálogo y descargas del launcher de ZUENA Plugins (solo binarios).\n');
      run('git', ['add', 'README.md'], { cwd: PUB });
      run('git', ['-c', 'user.name=ZUENA Plugins', '-c', 'user.email=releases@zuena.invalid', 'commit', '-m', 'Inicio del repositorio de publicación'], { cwd: PUB });
      run('git', ['branch', '-M', 'main'], { cwd: PUB });
      run('git', ['push', '-u', 'origin', 'main'], { cwd: PUB });
    }
  }
}

/** Sube los archivos a la release (la crea si no existe). Archivos con el mismo nombre se reemplazan. */
function upload(tag, title, notes, files) {
  if (!releaseExists(tag)) sh('gh', ['release', 'create', tag, '-R', REPO, '--title', title, '--notes', notes || title]);
  sh('gh', ['release', 'upload', tag, '-R', REPO, '--clobber', ...files]);
}

function publishPlugins(catalog) {
  const remote = structuredClone(catalog);
  for (const p of remote.plugins) {
    const files = new Set();
    const toRemote = (u, tag) => {
      const m = /^bundled:\/\/(.+)$/.exec(u ?? '');
      if (!m) return u;
      files.add(join(PACKAGES, m[1]));
      return assetUrl(tag, m[1]);
    };
    const tag = `${p.id}-v${p.version}`;
    if (p.downloads?.win32) p.downloads.win32.url = toRemote(p.downloads.win32.url, tag);
    if (p.media) for (const k of Object.keys(p.media)) p.media[k] = toRemote(p.media[k], tag);
    if (Array.isArray(p.gallery)) p.gallery = p.gallery.map((g) => ({ ...g, src: toRemote(g.src, tag) }));
    if (!files.size) continue;
    for (const f of files) if (!existsSync(f)) throw new Error(`Falta el archivo ${f}`);
    const notes = (p.changelog?.find((c) => c.version === p.version)?.items ?? []).map((i) => `- ${i}`).join('\n');
    console.log(`Plugin ${p.name} v${p.version} → release ${tag} (${files.size} archivos)`);
    upload(tag, `${p.name} v${p.version}`, notes, [...files]);
  }
  remote.updated = new Date().toISOString().slice(0, 10);
  const { errors } = validateCatalog(remote, { allowBundled: false });
  if (errors.length) throw new Error(`El catálogo publicado no valida:\n${errors.join('\n')}`);
  if (JSON.stringify(remote).includes('bundled://')) throw new Error('Quedaron URLs bundled:// en el catálogo publicado');
  return remote;
}

/**
 * Comprueba que la corrida del CI pasó entera y probó exactamente el código de este repositorio:
 * se vuelve a exportar el código abierto y no puede quedar ninguna diferencia con el commit probado.
 */
function checkCiRun(runId) {
  if (!/^\d+$/.test(runId ?? '')) throw new Error('--from-ci necesita el número de la corrida del CI (por ejemplo --from-ci 46189694266)');
  const r = JSON.parse(gh('run', 'view', runId, '-R', SOURCE_REPO, '--json', 'status,conclusion,headSha,workflowName,jobs,url'));
  if (r.workflowName !== 'build') throw new Error(`La corrida ${runId} no es del flujo «build» (${r.workflowName})`);
  if (r.status !== 'completed' || r.conclusion !== 'success') throw new Error(`La corrida ${runId} no terminó bien (${r.conclusion || r.status}): ${r.url}`);
  const launcherJob = r.jobs.find((j) => j.name === LAUNCHER_JOB);
  if (launcherJob?.conclusion !== 'success') throw new Error(`En la corrida ${runId} el trabajo «${LAUNCHER_JOB}» no pasó: ${r.url}`);
  run(process.execPath, [join(ROOT, 'tools', 'oss', 'export.mjs')], { cwd: ROOT });
  // JUCE y Catch2 son submódulos: el repositorio guarda su commit, no los archivos, y la exportación deja sus
  // carpetas vacías. Lo que cuenta es todo lo demás (los commits de los submódulos ya están en el commit probado).
  const submodules = run('git', ['config', '-f', '.gitmodules', '--get-regexp', '^submodule\\..*\\.path$'], { cwd: OSS })
    .split(/\r?\n/).filter(Boolean).map((l) => l.split(/\s+/)[1]);
  if (!submodules.length) throw new Error('No se encontraron los submódulos en .gitmodules del código exportado');
  const pending = run('git', ['status', '--porcelain', '--', '.', ...submodules.map((p) => `:(exclude)${p}`)], { cwd: OSS });
  if (pending) throw new Error(`El código actual tiene cambios que el CI no probó:\n${pending}\nExportá, subí y esperá una corrida verde.`);
  const head = run('git', ['rev-parse', 'HEAD'], { cwd: OSS });
  if (head !== r.headSha) throw new Error(`La corrida ${runId} probó ${r.headSha.slice(0, 7)}, pero el código actual es ${head.slice(0, 7)}.`);
  return r;
}

/** Archivos del launcher probados por el CI: se descargan y se verifica cada uno contra lo que se probó. */
async function launcherFromCi(runId, version) {
  const r = checkCiRun(runId);
  const dir = join(CLIENT, 'dist', 'release-ci');
  rmSync(dir, { recursive: true, force: true });
  mkdirSync(dir, { recursive: true });
  gh('run', 'download', runId, '-R', SOURCE_REPO, '-n', `zuena-launcher-${version}`, '-D', dir);
  const info = await checkRelease(dir, { version, commit: r.headSha });
  console.log(`  corrida ${runId} (${r.headSha.slice(0, 7)}): ${info.zip.name} y ${info.installer.name} verificados`);
  return { zip: join(dir, info.zip.name), installer: join(dir, info.installer.name), notes: info.notes };
}

/**
 * --from-ci <corrida> --plugins-only: los plugins con versión nueva se empaquetan con los VST3 que compiló y probó
 * esa corrida (artefacto zuena-vst3-<huella>), no con lo compilado en este equipo. Los que ya están publicados con
 * su versión no se tocan. Las capturas del editor que dejó el CI reemplazan la galería de Luma.
 */
function pluginsFromCi(runId) {
  checkCiRun(runId);
  const artifacts = JSON.parse(gh('api', `repos/${SOURCE_REPO}/actions/runs/${runId}/artifacts?per_page=100`)).artifacts;
  const vst3 = artifacts.find((a) => a.name.startsWith('zuena-vst3-') && !a.expired);
  if (!vst3) throw new Error(`La corrida ${runId} no compiló C++ (reusó binarios de otra): no tiene el artefacto zuena-vst3-*.`);
  const dir = join(CLIENT, 'dist', 'vst3-ci');
  rmSync(dir, { recursive: true, force: true });
  mkdirSync(dir, { recursive: true });
  gh('run', 'download', runId, '-R', SOURCE_REPO, '-n', vst3.name, '-D', dir);
  const published = JSON.parse(readFileSync(join(PUB, 'catalog.json'), 'utf8'));
  const targets = { 'zuena-eq': 'ZuenaEQ', 'zuena-luma': 'ZuenaLuma', 'zuena-link': 'ZuenaLink', 'zuena-sirena': 'ZuenaSirena' };
  const changed = Object.entries(targets).filter(([id, target]) => {
    const cmake = readFileSync(join(ROOT, 'plugins', target, 'CMakeLists.txt'), 'utf8');
    const version = /juce_add_plugin\(\s*\w+[\s\S]*?^\s*VERSION\s+(\d+\.\d+\.\d+)\s*$/m.exec(cmake)?.[1];
    const live = published.plugins.find((p) => p.id === id);
    return version && (!live || live.status !== 'available' || live.version !== version);
  });
  if (!changed.length) throw new Error('Ningún plugin tiene una versión nueva respecto del catálogo publicado.');
  // EB-65: la simulación no escribe en el árbol (si no, el código deja de ser el que probó el CI).
  for (const shot of ['zuena-luma-shot-claro.jpg', 'zuena-luma-shot-oscuro.jpg', 'zuena-luma-shot-fet.jpg'])
    if (!DRY && changed.some(([id]) => id === 'zuena-luma') && existsSync(join(dir, 'luma-capturas', shot)))
      cpSync(join(dir, 'luma-capturas', shot), join(PACKAGES, shot));
  for (const [id] of changed) {
    console.log(`  ${id}: empaquetado con los VST3 de la corrida ${runId} (${vst3.name})`);
    if (!DRY)
      run(process.execPath, [join(CLIENT, 'build', 'pack-eq.js'), id], {
        cwd: CLIENT, stdio: 'inherit', env: { ...process.env, ZUENA_BUILD_DIR: join(dir, 'release') },
      });
  }
}

/** Arma el launcher en este equipo (si Smart App Control lo permite) y prueba su autoactualización. */
async function launcherLocal(version, notes) {
  run(process.execPath, [join(CLIENT, 'build', 'package.js')], { cwd: CLIENT, stdio: 'inherit' });
  // EB-50: no se publica un launcher cuya actualización no se probó de punta a punta con este mismo paquete.
  console.log('Probando la autoactualización con el paquete recién armado…');
  run(process.execPath, [join(CLIENT, 'e2e', 'self-update.js'), join(CLIENT, 'dist', `${PRODUCT}-win32-x64`, `${PRODUCT}.exe`)], { cwd: CLIENT, stdio: 'inherit' });
  const info = await buildRelease({ version, notes });
  return { zip: join(RELEASE_DIR, info.zip.name), installer: join(RELEASE_DIR, info.installer.name), notes };
}

async function publishLauncher() {
  const pkg = JSON.parse(readFileSync(join(CLIENT, 'package.json'), 'utf8'));
  const version = pkg.version;
  const tag = `launcher-v${version}`;
  const fromCi = FROM_CI !== null; // «--from-ci» sin número también va por acá y avisa qué falta
  console.log(fromCi ? `Launcher v${version}: archivos probados por el CI…` : `Empaquetando el launcher v${version}…`);
  if (DRY && !fromCi) {
    console.log(`Launcher v${version} → release ${tag}`);
    return { manifest: null, url: assetUrl(tag, setupName(version)), version };
  }
  const files = fromCi ? await launcherFromCi(FROM_CI, version) : await launcherLocal(version, pkg.zuena?.releaseNotes ?? []);
  const fileInfo = (file) => ({ url: assetUrl(tag, basename(file)), sha256: sha256(file), size: statSync(file).size });
  // `changes`: novedades de la versión (las muestra el launcher desde 0.2.5). `notes`: lo que lee el actualizador
  // de 0.2.3 y 0.2.4, que no puede instalar solo (EB-50): primero el aviso de cómo pasar, después las novedades.
  const manifest = {
    schema: 1, version, published: new Date().toISOString().slice(0, 10),
    changes: files.notes, notes: [LEGACY_UPDATER_NOTE, ...files.notes].slice(0, 8),
    downloads: { win32: fileInfo(files.zip) },
    installers: { win32: fileInfo(files.installer) },
  };
  console.log(`Launcher v${version} → release ${tag} (${(manifest.downloads.win32.size / 1048576).toFixed(1)} MB)`);
  upload(tag, `${PRODUCT} ${version}`, files.notes.map((n) => `- ${n}`).join('\n'), [files.zip, files.installer]);
  return { manifest, url: assetUrl(tag, setupName(version)), version };
}

function assetInfo(tag, name) {
  const file = join(CLIENT, 'dist', name);
  return { url: assetUrl(tag, name), sha256: sha256(file), size: statSync(file).size };
}

async function publishInstaller() {
  const manifest = JSON.parse(readFileSync(join(PUB, 'launcher.json'), 'utf8'));
  const catalog = JSON.parse(readFileSync(join(PUB, 'catalog.json'), 'utf8'));
  const { version } = manifest;
  if (!/^\d+\.\d+\.\d+$/.test(version)) throw new Error('Versión de launcher inválida.');
  const tag = `launcher-v${version}`;
  const name = setupName(version);
  const zip = assetInfo(tag, zipName(version));
  if (zip.sha256 !== manifest.downloads.win32.sha256 || zip.size !== manifest.downloads.win32.size)
    throw new Error('El ZIP local debe coincidir con el ZIP del launcher publicado.');
  const installer = join(CLIENT, 'dist', name);
  if (!existsSync(installer)) {
    throw new Error('Compilá primero el instalador con npm run package:setup.');
  }
  await verifySetup(installer, zip);
  sh('gh', ['release', 'upload', tag, '-R', REPO, '--clobber', installer]);
  publishWeb();
  if (DRY) { console.log('\nSimulación terminada: no se subió nada.'); return; }
  manifest.installers = { ...manifest.installers, win32: assetInfo(tag, name) };
  writeFileSync(join(PUB, 'launcher.json'), `${JSON.stringify(manifest, null, 2)}\n`);
  writeFileSync(join(PUB, 'README.md'), readme({ manifest, version }, catalog));
  commitAndPush(['launcher.json', 'README.md', ...WEB_FILES], `Instalador de ${PRODUCT} ${version}`);
  console.log(`Instalador publicado: ${manifest.installers.win32.url}`);
}

function readme(launcher, catalog) {
  // README del repositorio público de descargas: se regenera en cada publicación con las versiones,
  // tamaños y huellas reales de launcher.json y catalog.json.
  const setup = launcher.manifest.installers?.win32;
  const zip = launcher.manifest.downloads.win32;
  const mb = (b) => (b ? `${(b / 1048576).toFixed(b >= 10 * 1048576 ? 0 : 1)} MB` : '—');
  const file = (u) => decodeURIComponent(String(u).split('/').pop());
  const cell = (t) => String(t ?? '').replace(/\|/g, '/').replace(/\s+/g, ' ').trim();
  const vt = (sha) => `[Ver en VirusTotal](https://www.virustotal.com/gui/file/${sha})`;
  const RAW = `https://raw.githubusercontent.com/${REPO}/main`;
  const SRC = `https://github.com/${SOURCE_REPO}`;
  const available = catalog.plugins.filter((p) => p.status === 'available' && p.downloads?.win32);
  const files = [
    ...(setup ? [{ name: file(setup.url), url: setup.url, sha: setup.sha256, size: setup.size, what: `Instalador del launcher ${launcher.version}` }] : []),
    { name: file(zip.url), url: zip.url, sha: zip.sha256, size: zip.size, what: `Launcher ${launcher.version}, ZIP portátil` },
    ...available.map((p) => ({ name: file(p.downloads.win32.url), url: p.downloads.win32.url, sha: p.downloads.win32.sha256, size: p.downloads.win32.size, what: `${p.name} ${p.version}` })),
  ];
  const main = setup ?? zip;
  const steps = setup
    ? `1. Descargá el **instalador** y abrilo.
2. Si Windows muestra «Windows protegió tu PC», tocá **Más información › Ejecutar de todas formas**. Aparece porque los archivos no llevan una firma digital de editor (un certificado pago), no porque Windows haya encontrado algo.
3. Seguí la guía de inicio. Desde el launcher instalás, actualizás y desinstalás cada plugin. El launcher aparece en Aplicaciones instaladas de Windows y se desinstala desde ahí.`
    : `1. Descomprimí el ZIP y abrí **ZUENA Plugins.exe**.
2. Si Windows muestra «Windows protegió tu PC», tocá **Más información › Ejecutar de todas formas**. Aparece porque los archivos no llevan una firma digital de editor, no porque Windows haya encontrado algo.
3. Seguí la guía de inicio para instalarlo en el equipo y elegir tus plugins.`;
  return `<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/logo-invertido.svg">
    <img src="assets/logo.svg" alt="ZUENA" width="72" height="72">
  </picture>
</p>

<h1 align="center">ZUENA Plugins</h1>

<p align="center">
  Descargas oficiales: el launcher para Windows y los plugins de audio VST3, gratis.<br>
  Código abierto bajo GNU AGPL v3 en <a href="${SRC}">${SOURCE_REPO}</a>.
</p>

<p align="center">
  <a href="${PAGES_URL}"><img alt="Launcher" src="https://img.shields.io/badge/launcher-${encodeURIComponent(launcher.version)}-181a1c"></a>
  <a href="https://github.com/${REPO}/releases"><img alt="Descargas" src="https://img.shields.io/github/downloads/${REPO}/total?label=descargas&color=181a1c"></a>
  <a href="${SRC}"><img alt="Código abierto, AGPL v3" src="https://img.shields.io/badge/c%C3%B3digo%20abierto-AGPL%20v3-181a1c"></a>
  <img alt="Windows 10 y 11, 64 bits" src="https://img.shields.io/badge/Windows-10%20%7C%2011%20x64-181a1c">
  <img alt="Acceso anticipado" src="https://img.shields.io/badge/estado-acceso%20anticipado-ffd28a">
</p>

<h3 align="center">
  <a href="${main.url}">Descargar ${setup ? 'el instalador' : 'ZUENA Plugins'} ${launcher.version}</a> · ${mb(main.size)}
</h3>

<p align="center">
  ${setup ? `<a href="${zip.url}">ZIP portátil</a> · ` : ''}<a href="${PAGES_URL}">Página de descarga</a> · <a href="#comprobar-cada-archivo">Comprobar cada archivo</a> · <a href="https://github.com/${REPO}/releases">Todas las versiones</a>
</p>

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/launcher-oscuro.jpg">
    <img src="assets/launcher-claro.jpg" alt="El launcher de ZUENA Plugins" width="900">
  </picture>
</p>

> [!WARNING]
> **Acceso anticipado.** ZUENA Plugins ya se puede usar en tus sesiones, pero está en desarrollo activo: salen versiones seguido, algunas funciones pueden cambiar y **puede tener errores**. Guardá copias de tus proyectos y, si algo falla, [contanos qué pasó](${SRC}/issues/new/choose).

## Instalar

${steps}

Requisitos: Windows 10 u 11 de 64 bits y un DAW que cargue VST3.

## Plugins

| Plugin | Versión | Qué es | Descarga |
|---|---|---|---|
${catalog.plugins.map((p) => `| **${cell(p.name)}** | ${p.status === 'available' ? cell(p.version) : 'Próximamente'} | ${cell(p.tagline ?? p.category)} | ${p.status === 'available' && p.downloads?.win32 ? `[ZIP](${p.downloads.win32.url}) · ${mb(p.downloads.win32.size)}` : '—'} |`).join('\n')}

Lo más cómodo es instalarlos desde el launcher: los descarga, comprueba su huella y los deja en \`C:\\Program Files\\Common Files\\VST3\`.

## Comprobar cada archivo

> [!IMPORTANT]
> ZUENA Plugins no contiene virus, malware, publicidad ni rastreadores. No hace falta creernos: estas son las huellas SHA-256 de cada archivo publicado, con un enlace a su análisis en VirusTotal. Ningún análisis da una garantía absoluta, por eso te damos las herramientas para comprobarlo vos.

| Archivo | Qué es | Tamaño | SHA-256 | Análisis |
|---|---|---|---|---|
${files.map((f) => `| [\`${f.name}\`](${f.url}) | ${cell(f.what)} | ${mb(f.size)} | \`${f.sha}\` | ${vt(f.sha)} |`).join('\n')}

1. **Huella.** En PowerShell, en la carpeta de la descarga: \`Get-FileHash .\\${file(main.url)} -Algorithm SHA256\`. Tiene que dar exactamente la huella de la tabla. Si cambia un solo byte, no coincide.
2. **VirusTotal.** El enlace de cada fila muestra el análisis de más de 70 antivirus. Si dice que no encontró el archivo, todavía nadie lo subió: [subilo vos](https://www.virustotal.com/gui/home/upload).
3. **Microsoft Defender.** Clic derecho sobre el archivo › **Analizar con Microsoft Defender**.
4. **El código.** Todo sale de [${SOURCE_REPO}](${SRC}): plugins en C++, launcher en JavaScript e instalador en C#. Podés leerlo y compilarlo vos.

El launcher hace la comprobación de huella con cada plugin y con cada actualización de sí mismo antes de instalarlos.

## Código abierto

El código fuente está en [${SOURCE_REPO}](${SRC}) bajo la GNU AGPL v3: podés estudiarlo, auditarlo, modificarlo y redistribuirlo. Cada cambio se compila y se prueba en público en [GitHub Actions](${SRC}/actions). El nombre ZUENA y el logo no forman parte de la licencia.

## Qué hay en este repositorio

| Archivo | Para qué |
|---|---|
| [Releases](https://github.com/${REPO}/releases) | Los binarios: launcher, instalador y cada plugin, con sus capturas y vídeos |
| [\`launcher.json\`](launcher.json) | Versión actual del launcher, con URL, tamaño y SHA-256. El launcher lo lee para actualizarse |
| [\`catalog.json\`](catalog.json) | Catálogo de plugins, con URL, tamaño y SHA-256 de cada uno. El launcher lo lee para instalar |
| \`index.html\`, \`assets/\` | La [página de descarga](${PAGES_URL}) |

Acá no hay código fuente: está en [${SOURCE_REPO}](${SRC}).

## Errores y seguridad

- **Un error o una idea:** [abrí un issue](${SRC}/issues/new/choose) con el producto, la versión y tu DAW.
- **Un problema de seguridad:** no lo publiques; [reportalo en privado](${SRC}/security/advisories/new).

---

Hecho por **Luciano Bengolea · k1anN** ([@kiannnx](https://github.com/kiannnx)). © ${String(catalog.updated ?? '').slice(0, 4) || new Date().getFullYear()}. Código bajo AGPL v3; el nombre y la marca ZUENA, con todos los derechos reservados.

**English.** Official downloads of ZUENA Plugins: a free Windows launcher and VST3 audio plugins, open source under the GNU AGPL v3 at [${SOURCE_REPO}](${SRC}). Early access: usable today, under active development, and it may have bugs. Every file above lists its SHA-256 and a VirusTotal link so you can verify it yourself.

Actualizado: ${catalog.updated}
`;
}

/** Copia la página de descarga a la raíz del repositorio público y activa GitHub Pages (rama main, raíz). */
function publishWeb() {
  if (DRY) { console.log(`  [simulado] página de descarga → ${PAGES_URL}`); return; }
  for (const f of ['index.html', 'site.css', 'site.js']) cpSync(join(WEB, f), join(PUB, f));
  rmSync(join(PUB, 'assets'), { recursive: true, force: true });
  cpSync(join(WEB, 'assets'), join(PUB, 'assets'), { recursive: true });
  writeFileSync(join(PUB, '.nojekyll'), '');
  let enabled = true;
  try { gh('api', `repos/${REPO}/pages`); } catch { enabled = false; }
  if (!enabled) gh('api', '-X', 'POST', `repos/${REPO}/pages`, '-f', 'source[branch]=main', '-f', 'source[path]=/');
}

function commitAndPush(files, message) {
  run('git', ['add', ...files], { cwd: PUB });
  if (!run('git', ['status', '--porcelain'], { cwd: PUB })) return;
  run('git', ['-c', 'user.name=ZUENA Plugins', '-c', 'user.email=releases@zuena.invalid', 'commit', '-m', message], { cwd: PUB });
  run('git', ['push', '-u', 'origin', 'main'], { cwd: PUB });
}

(async () => {
  if ([PLUGINS_ONLY, WEB_ONLY, INSTALLER_ONLY].filter(Boolean).length > 1)
    throw new Error('Elegí un solo modo de publicación.');
  if (FROM_CI !== null && (WEB_ONLY || INSTALLER_ONLY))
    throw new Error('--from-ci publica lo que probó el CI: se combina solo con --plugins-only.');
  if (INSTALLER_ONLY && DRY) { await publishInstaller(); return; }
  try { gh('auth', 'status'); } catch { throw new Error('gh no está autenticado: ejecutá `gh auth login`'); }
  ensureRepo();
  if (INSTALLER_ONLY) { await publishInstaller(); return; }
  if (README_ONLY) {
    const published = JSON.parse(readFileSync(join(PUB, 'launcher.json'), 'utf8'));
    const current = JSON.parse(readFileSync(join(PUB, 'catalog.json'), 'utf8'));
    const text = readme({ manifest: published, version: published.version }, current);
    if (DRY) { console.log(text); return; }
    writeFileSync(join(PUB, 'README.md'), text);
    commitAndPush(['README.md'], 'README: descargas, verificación de cada archivo y código abierto');
    console.log(`\nREADME publicado en https://github.com/${REPO}`);
    return;
  }
  if (WEB_ONLY) {
    publishWeb();
    if (DRY) { console.log('\nSimulación terminada: no se subió nada.'); return; }
    const published = JSON.parse(readFileSync(join(PUB, 'launcher.json'), 'utf8'));
    const current = JSON.parse(readFileSync(join(PUB, 'catalog.json'), 'utf8'));
    writeFileSync(join(PUB, 'README.md'), readme({ manifest: published, version: published.version }, current));
    commitAndPush(['README.md', ...WEB_FILES], 'Página de descarga');
    console.log(`\nPágina de descarga: ${PAGES_URL} (la primera vez GitHub Pages tarda 1–2 minutos)`);
    return;
  }
  if (FROM_CI !== null && PLUGINS_ONLY) pluginsFromCi(FROM_CI);
  const catalog = JSON.parse(readFileSync(join(CLIENT, 'catalog', 'catalog.json'), 'utf8'));
  const remote = publishPlugins(catalog);
  let launcher;
  if (PLUGINS_ONLY) {
    // Se mantiene el launcher ya publicado: su manifiesto sigue igual y el README apunta a él.
    const published = JSON.parse(readFileSync(join(PUB, 'launcher.json'), 'utf8'));
    launcher = { manifest: published, url: published.installers?.win32?.url ?? published.downloads.win32.url, version: published.version };
    console.log(`Launcher: se mantiene v${launcher.version} publicado (--plugins-only)`);
  } else {
    launcher = await publishLauncher();
  }
  publishWeb();
  if (DRY) { console.log('\nSimulación terminada: no se subió nada.'); return; }
  writeFileSync(join(PUB, 'catalog.json'), `${JSON.stringify(remote, null, 2)}\n`);
  if (!PLUGINS_ONLY) writeFileSync(join(PUB, 'launcher.json'), `${JSON.stringify(launcher.manifest, null, 2)}\n`);
  writeFileSync(join(PUB, 'README.md'), readme(launcher, remote));
  commitAndPush(['catalog.json', 'launcher.json', 'README.md', ...WEB_FILES], `Catálogo ${remote.updated} · launcher ${launcher.version}`);
  console.log(`\nPublicado en https://github.com/${REPO}`);
  console.log(`Página de descarga: ${PAGES_URL}`);
  console.log(`Descarga del launcher: ${launcher.url}`);
})().catch((e) => { console.error(e.message); process.exit(1); });
