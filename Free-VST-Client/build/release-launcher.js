'use strict';
// Archivos de publicación del launcher a partir de la app ya empaquetada (dist/ZUENA Plugins-win32-x64):
//   dist/release/ZUENA-Plugins-<v>-win-x64.zip        ZIP portátil (carpeta «ZUENA Plugins» adentro)
//   dist/release/ZUENA-Plugins-<v>-Setup-x64.exe      instalador con el ZIP verificable
//   dist/release/launcher-build.json                  versión, commit, notas y SHA-256 de cada archivo
// Lo usan el CI (arma y prueba la versión candidata) y tools/publish.mjs (publica exactamente eso).
// Uso:  node build/release-launcher.js            (después de node build/package.js)

const { execFileSync } = require('node:child_process');
const { createHash } = require('node:crypto');
const fs = require('node:fs/promises');
const { createReadStream } = require('node:fs');
const path = require('node:path');
const { buildSetup, verifySetup, setupName, zipName } = require('./setup');

const ROOT = path.join(__dirname, '..');
const PRODUCT = 'ZUENA Plugins';
const DIST = path.join(ROOT, 'dist');
const APP_DIR = path.join(DIST, `${PRODUCT}-win32-x64`);
const OUT = path.join(DIST, 'release');
const INFO = 'launcher-build.json';

async function sha256(file) {
  const hash = createHash('sha256');
  for await (const chunk of createReadStream(file)) hash.update(chunk);
  return hash.digest('hex');
}

async function describe(file) {
  return { name: path.basename(file), sha256: await sha256(file), size: (await fs.stat(file)).size };
}

/** Arma el ZIP y el instalador de `version` en dist/release y devuelve la descripción (launcher-build.json). */
async function buildRelease({ version, notes, commit = null }) {
  if (!/^\d+\.\d+\.\d+$/.test(version)) throw new Error(`Versión de launcher inválida: ${version}`);
  await fs.access(path.join(APP_DIR, `${PRODUCT}.exe`)).catch(() => {
    throw new Error(`Falta la app empaquetada en ${APP_DIR}: ejecutá antes node build/package.js`);
  });
  await fs.rm(OUT, { recursive: true, force: true });
  await fs.mkdir(OUT, { recursive: true });
  const zip = path.join(OUT, zipName(version));
  const installer = path.join(OUT, setupName(version));
  // Carpeta «ZUENA Plugins» dentro del ZIP: al descomprimir queda lista para abrir. El tar de Windows (bsdtar)
  // crea ZIP con -a y no admite -s: se renombra la carpeta un momento y se restaura siempre.
  const named = path.join(DIST, PRODUCT);
  await fs.rm(named, { recursive: true, force: true });
  await fs.rename(APP_DIR, named);
  try {
    const winTar = path.join(process.env.SystemRoot || 'C:\\Windows', 'System32', 'tar.exe');
    execFileSync(winTar, ['-a', '-c', '-f', zip, '-C', DIST, PRODUCT], { stdio: 'inherit' });
  } finally {
    await fs.rename(named, APP_DIR);
  }
  await buildSetup(zip, installer, version);
  await verifySetup(installer, await describe(zip));
  const info = {
    schema: 1, product: PRODUCT, version, commit, notes, built: new Date().toISOString(),
    zip: await describe(zip), installer: await describe(installer),
  };
  await fs.writeFile(path.join(OUT, INFO), `${JSON.stringify(info, null, 2)}\n`);
  return info;
}

/**
 * Comprueba una carpeta de publicación descargada del CI: la descripción coincide con la versión pedida y el
 * commit probado, y cada archivo tiene exactamente el tamaño y el SHA-256 registrados.
 */
async function checkRelease(dir, { version, commit }) {
  const info = JSON.parse(await fs.readFile(path.join(dir, INFO), 'utf8'));
  if (info.schema !== 1 || info.product !== PRODUCT) throw new Error(`${INFO} no es de ${PRODUCT}`);
  if (info.version !== version) throw new Error(`El CI armó la v${info.version}, no la v${version}`);
  if (commit && info.commit !== commit) throw new Error(`El CI armó el commit ${info.commit}, no ${commit}`);
  for (const key of ['zip', 'installer']) {
    const expected = info[key];
    const actual = await describe(path.join(dir, expected.name));
    if (actual.size !== expected.size || actual.sha256 !== expected.sha256) throw new Error(`${expected.name} no coincide con lo que probó el CI`);
  }
  await verifySetup(path.join(dir, info.installer.name), info.zip);
  return info;
}

module.exports = { buildRelease, checkRelease, INFO, OUT };

if (require.main === module) {
  const pkg = require('../package.json');
  buildRelease({ version: pkg.version, notes: pkg.zuena?.releaseNotes ?? [], commit: process.env.GITHUB_SHA || null })
    .then((info) => {
      console.log(`Launcher v${info.version}: ${info.zip.name} (${(info.zip.size / 1048576).toFixed(1)} MB) · ${info.installer.name}`);
    })
    .catch((e) => { console.error(e.message); process.exit(1); });
}
