'use strict';
// E2E de la AUTOACTUALIZACIÓN con la app empaquetada, tal como la usa una persona (EB-50):
//   1. ZUENA Plugins instalado en %LOCALAPPDATA%\Programs y abierto DESDE SU CARPETA (como el acceso directo).
//   2. Un servidor local publica una versión nueva (9.9.9) con su launcher.json, como el repositorio real.
//   3. Ajustes › Buscar ahora → la tarjeta dice qué versión tenés y cuál se instala.
//   4. Descarga: el panel se puede desplazar y no salta mientras avanza la barra.
//   5. «Reiniciar y actualizar» → la app se cierra, se reemplaza la carpeta y se abre la versión nueva,
//      que avisa «se actualizó a la v9.9.9». Sin carpetas .nuevo/.anterior sobrantes.
// LOCALAPPDATA, APPDATA, USERPROFILE y la entrada de Windows apuntan a lugares de prueba: no toca el sistema.
// Uso:  node e2e/self-update.js ["dist\ZUENA Plugins-win32-x64\ZUENA Plugins.exe"]   (antes: npm run package)

const { _electron: electron } = require('playwright-core');
const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const fs = require('node:fs/promises');
const fss = require('node:fs');
const http = require('node:http');
const os = require('node:os');
const path = require('node:path');
const { execFileSync, spawnSync } = require('node:child_process');

const exe = path.resolve(process.argv[2] || path.join(__dirname, '..', 'dist', 'ZUENA Plugins-win32-x64', 'ZUENA Plugins.exe'));
const NEW = '9.9.9';
const CURRENT = require('../package.json').version;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const ok = (m) => console.log(`✔ ${m}`);
const killUnder = (root) => {
  try {
    execFileSync('powershell.exe', ['-NoProfile', '-Command',
      `Get-Process 'ZUENA Plugins' -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '${root.replace(/'/g, "''")}*' } | Stop-Process -Force`]);
  } catch { /* ya cerrada */ }
};
const procsUnder = (root) => execFileSync('powershell.exe', ['-NoProfile', '-Command',
  "Get-Process 'ZUENA Plugins' -ErrorAction SilentlyContinue | ForEach-Object { $_.Path }"], { encoding: 'utf8' })
  .split(/\r?\n/).filter((p) => p && p.toLowerCase().startsWith(`${root.toLowerCase()}\\`));

/** Servidor de publicación de prueba: launcher.json, catálogo vacío y el zip (a ~25 MB/s, para ver la descarga). */
function serve(files) {
  return new Promise((resolve) => {
    const server = http.createServer((req, res) => {
      const f = files.get(new URL(req.url, 'http://x').pathname);
      if (!f) { res.writeHead(404); res.end(); return; }
      if (typeof f === 'string' || Buffer.isBuffer(f)) { res.writeHead(200, { 'Content-Type': 'application/json' }); res.end(f); return; }
      res.writeHead(200, { 'Content-Type': 'application/zip', 'Content-Length': f.size });
      const stream = fss.createReadStream(f.path, { highWaterMark: 256 * 1024 });
      stream.on('data', (chunk) => { if (!res.write(chunk)) stream.pause(); stream.pause(); setTimeout(() => stream.resume(), 10); });
      res.on('drain', () => stream.resume());
      stream.on('end', () => res.end());
      res.on('close', () => stream.destroy());
    });
    server.listen(0, '127.0.0.1', () => resolve({ base: `http://127.0.0.1:${server.address().port}`, close: () => server.close() }));
  });
}

(async () => {
  if (process.platform !== 'win32') { console.log('- solo Windows'); return; }
  await fs.access(exe);
  const asar = await import('@electron/asar');
  const base = await fs.mkdtemp(path.join(os.tmpdir(), 'zuena-e2e-update-'));
  const fake = { LOCALAPPDATA: path.join(base, 'Local'), APPDATA: path.join(base, 'Roaming'), USERPROFILE: path.join(base, 'Usuario') };
  for (const d of Object.values(fake)) await fs.mkdir(d, { recursive: true });
  const regEnv = { FREEVST_UNINSTALL_KEY: 'Software\\ZUENA-Pruebas\\Uninstall\\ZUENA Plugins' };
  const installed = path.join(fake.LOCALAPPDATA, 'Programs', 'ZUENA Plugins');
  const userData = path.join(base, 'perfil');
  let server = null;
  let app = null;
  let win = null;
  try {
    // 1. Instalación actual (la versión del repositorio) y versión nueva (la misma app declarando 9.9.9).
    await fs.cp(path.dirname(exe), installed, { recursive: true });
    const next = path.join(base, 'publicacion', 'ZUENA Plugins');
    await fs.cp(path.dirname(exe), next, { recursive: true });
    const unpacked = path.join(base, 'asar');
    asar.extractAll(path.join(next, 'resources', 'app.asar'), unpacked);
    const pkg = JSON.parse(await fs.readFile(path.join(unpacked, 'package.json'), 'utf8'));
    pkg.version = NEW;
    await fs.writeFile(path.join(unpacked, 'package.json'), JSON.stringify(pkg, null, 2));
    await fs.rm(path.join(next, 'resources', 'app.asar.unpacked'), { recursive: true, force: true });
    await asar.createPackageWithOptions(unpacked, path.join(next, 'resources', 'app.asar'), { unpack: '**/catalog/packages/**' });
    const zip = path.join(base, `ZUENA-Plugins-${NEW}-win32-x64.zip`);
    execFileSync(path.join(process.env.SystemRoot || 'C:\\Windows', 'System32', 'tar.exe'), ['-a', '-c', '-f', zip, '-C', path.dirname(next), 'ZUENA Plugins']);
    const zipBuf = await fs.readFile(zip);
    const sha = crypto.createHash('sha256').update(zipBuf).digest('hex');
    const files = new Map();
    server = await serve(files);
    files.set('/catalog.json', JSON.stringify({ schema: 1, plugins: [] }));
    files.set('/launcher.json', JSON.stringify({ schema: 1, version: NEW, notes: ['Versión de prueba de la autoactualización.'],
      downloads: { win32: { url: `${server.base}/z.zip`, sha256: sha, size: zipBuf.length } } }));
    files.set('/z.zip', { path: zip, size: zipBuf.length });
    ok(`instalada v${CURRENT}; publicada v${NEW} (${(zipBuf.length / 1048576).toFixed(0)} MB)`);

    await fs.mkdir(userData, { recursive: true });
    await fs.writeFile(path.join(userData, 'settings.json'), JSON.stringify({
      onboarded: true, online: true, desktopNotify: false, stats: false, statsAsked: true, catalogUrl: `${server.base}/catalog.json`,
    }));

    // 2. Abierta desde su propia carpeta, como el acceso directo («Iniciar en»).
    const env = { ...process.env, ...fake, ...regEnv, FREEVST_USER_DATA: userData, FREEVST_LAUNCHER_MANIFEST_URL: `${server.base}/launcher.json` };
    app = await electron.launch({ executablePath: path.join(installed, 'ZUENA Plugins.exe'), cwd: installed, args: [], env });
    win = await app.firstWindow();
    await win.locator('.tile').first().waitFor({ timeout: 20000 });
    await app.evaluate(({ BrowserWindow }) => { const w = BrowserWindow.getAllWindows()[0]; w.unmaximize(); w.setContentSize(1100, 700); });
    await win.locator('.tile[data-section="settings"]').click();
    const lu = win.locator('.scene.is-active .lu');
    await win.locator('.scene.is-active [data-a="check"]').click();
    await lu.locator('[data-a="launcher-download"]', { hasText: `Descargar la v${NEW}` }).waitFor({ timeout: 20000 });
    assert.equal(await lu.locator('.lu__ver').textContent(), `Tenés la v${CURRENT}`);
    assert.equal(await lu.locator('.chip--update').textContent(), `v${NEW} disponible`);
    assert.equal(await lu.locator('.lu__head').textContent(), `Novedades de la v${NEW}`);
    ok('la tarjeta dice qué versión tenés y cuál se instala');

    // Ícono de conexión: conectado, catálogo en línea y el launcher nuevo como pendiente.
    assert.match(await win.locator('#net').getAttribute('class'), /is-ok/);
    assert.equal(await win.locator('#net .sys__net-dot').count(), 1, 'marca que hay algo para actualizar');
    await win.locator('#net').click();
    await win.locator('#net-pop.is-open .net__line').first().waitFor();
    assert.equal(await win.locator('#net-pop .net__state').textContent(), 'Conectado · hay actualizaciones');
    const values = await win.locator('#net-pop .net__value').allTextContents();
    assert.equal(values[0], 'Conectado');
    assert.match(values[1], /^En línea/);
    assert.equal(values[2], `Launcher v${NEW}`);
    assert.ok(await win.locator('#net-pop [data-net="launcher"]').count(), 'lleva a actualizar el launcher');
    await win.keyboard.press('Escape');
    ok('conexión: conectado, catálogo en línea y launcher pendiente');

    // 3. Durante la descarga el panel se desplaza y se queda donde lo deja el usuario.
    const body = win.locator('.scene.is-active .panel__body');
    await lu.locator('[data-a="launcher-download"]').click();
    await lu.locator('.lu__pct').waitFor({ timeout: 10000 });
    const scrollable = await body.evaluate((b) => b.scrollHeight - b.clientHeight);
    assert.ok(scrollable > 100, `el panel tiene para desplazar (${scrollable} px)`);
    await body.hover();
    await win.mouse.wheel(0, 2000);
    await sleep(300);
    const samples = [];
    for (let i = 0; i < 8; i += 1) {
      const s = await win.evaluate(() => ({
        top: document.querySelector('.scene.is-active .panel__body').scrollTop,
        pct: document.querySelector('.scene.is-active .lu__pct')?.textContent ?? 'listo',
      }));
      samples.push(s);
      await sleep(250);
    }
    const tops = [...new Set(samples.map((s) => s.top))];
    assert.equal(tops.length, 1, `el desplazamiento no salta durante la descarga: ${JSON.stringify(samples)}`);
    assert.ok(tops[0] > 100, `quedó desplazado (${tops[0]} px)`);
    assert.ok(new Set(samples.map((s) => s.pct)).size > 1, `la barra avanza: ${samples.map((s) => s.pct).join(', ')}`);
    ok(`descarga: el panel queda en ${tops[0]} px mientras avanza (${samples[0].pct} → ${samples.at(-1).pct})`);

    // 4. Reiniciar y actualizar: se cierra, se reemplaza y se abre la versión nueva.
    const restart = lu.locator('[data-a="launcher-restart"]', { hasText: `Reiniciar y actualizar a la v${NEW}` });
    await restart.waitFor({ timeout: 120000 });
    await restart.click();
    await app.waitForEvent('close', { timeout: 30000 }).catch(() => {});
    app = null;
    let version = null;
    for (let i = 0; i < 60 && version !== NEW; i += 1) {
      await sleep(500);
      try { version = JSON.parse(asar.extractFile(path.join(installed, 'resources', 'app.asar'), 'package.json').toString()).version; } catch { version = null; }
    }
    assert.equal(version, NEW, 'la carpeta instalada tiene la versión nueva');
    let running = [];
    for (let i = 0; i < 30 && !running.length; i += 1) { await sleep(500); running = procsUnder(installed); }
    assert.ok(running.length, 'la versión nueva se abre sola');
    let notes = [];
    for (let i = 0; i < 30 && !notes.some((n) => n.text.includes(`se actualizó a la v${NEW}`)); i += 1) {
      await sleep(500);
      try { notes = JSON.parse(await fs.readFile(path.join(userData, 'settings.json'), 'utf8')).notifications ?? []; } catch { notes = []; }
    }
    assert.ok(notes.some((n) => n.text === `ZUENA Plugins se actualizó a la v${NEW}.`), 'avisa que se actualizó');
    const left = (await fs.readdir(path.dirname(installed))).filter((n) => /\.(nuevo|anterior)$/.test(n));
    assert.deepEqual(left, [], 'sin carpetas sobrantes');
    ok(`actualizada a la v${NEW}: se reemplazó, se abrió sola y avisó`);
    console.log('\nE2E autoactualización OK');
  } catch (e) {
    // Diagnóstico: captura (artefacto e2e-capturas del CI) y el estado real de la app en el momento de la falla.
    if (win) {
      await fs.mkdir(path.join(__dirname, 'shots'), { recursive: true }).catch(() => {});
      await win.screenshot({ path: path.join(__dirname, 'shots', 'zz-self-update-fallo.png') }).catch(() => {});
      const st = await win.evaluate(() => window.hub.getState()).catch((er) => ({ error: er.message }));
      const brief = st.error ? st : {
        appVersion: st.appVersion, onboarded: st.onboarded, online: st.online, demo: st.demo, catalogUrl: st.catalogUrl,
        catalogSource: st.catalogSource, launcher: st.launcher, lastCheck: st.lastCheck,
        notifications: (st.notifications ?? []).slice(0, 5).map((n) => n.text),
      };
      console.error(`Estado de la app al fallar: ${JSON.stringify(brief, null, 2)}`);
      const saved = await fs.readFile(path.join(userData, 'settings.json'), 'utf8').catch((er) => `(no se pudo leer: ${er.message})`);
      console.error(`settings.json: ${saved.slice(0, 1500)}`);
    }
    throw e;
  } finally {
    if (app) await app.close().catch(() => {});
    server?.close();
    killUnder(base);
    spawnSync('reg.exe', ['delete', 'HKCU\\Software\\ZUENA-Pruebas', '/f'], { stdio: 'ignore' });
    await sleep(1500);
    await fs.rm(base, { recursive: true, force: true }).catch(() => {});
  }
})().catch((e) => { console.error(`✘ ${e.message}`); process.exit(1); });
