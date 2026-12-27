'use strict';
// Autoactualización del launcher: lee launcher.json del repositorio de publicación, compara versiones,
// descarga el .zip verificado con SHA-256, lo extrae junto a la instalación y reemplaza la carpeta
// cuando la app se cierra (un script de PowerShell espera a que termine el proceso).

const { fsp } = require('./real-fs'); // sin intercepción de .asar
const path = require('node:path');
const os = require('node:os');
const { spawn } = require('node:child_process');
const { compareVersions, isAllowedUrl } = require('./catalog');
const { download } = require('./downloader');
const { extractZip } = require('./unzip');

const VERSION_RE = /^\d+\.\d+\.\d+$/;
const SHA_RE = /^[a-f0-9]{64}$/i;

const cleanNotes = (list) => (Array.isArray(list) ? list.filter((n) => typeof n === 'string').slice(0, 8).map((n) => n.slice(0, 200)) : []);

/**
 * Valida el manifiesto publicado. Devuelve null si no es utilizable.
 * `changes` son las novedades de la versión. `notes` las lee también el actualizador de 0.2.3 y 0.2.4, así que
 * puede llevar además un aviso para esas versiones: desde 0.2.5 se muestran `changes` (o `notes` si no hay).
 */
function parseManifest(raw) {
  if (!raw || raw.schema !== 1 || !VERSION_RE.test(raw.version)) return null;
  const w = raw.downloads?.win32;
  if (!w || !isAllowedUrl(w.url) || !SHA_RE.test(w.sha256) || !Number.isInteger(w.size) || w.size <= 0) return null;
  const notes = Array.isArray(raw.changes) ? cleanNotes(raw.changes) : cleanNotes(raw.notes);
  return { version: raw.version, published: typeof raw.published === 'string' ? raw.published.slice(0, 20) : null, notes, win32: { url: w.url, sha256: w.sha256.toLowerCase(), size: w.size } };
}

async function fetchManifest(url, timeoutMs = 8000) {
  const ctrl = new AbortController();
  const t = setTimeout(() => ctrl.abort(), timeoutMs);
  try {
    const res = await fetch(url, { signal: ctrl.signal, headers: { 'Cache-Control': 'no-cache' } });
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    return parseManifest(await res.json());
  } finally {
    clearTimeout(t);
  }
}

/** Hay actualización si el manifiesto trae una versión mayor que la actual. */
function isNewer(manifest, current) {
  return !!manifest && compareVersions(manifest.version, current) > 0;
}

/** Busca la carpeta de la app (la que contiene `exeName`) dentro de lo extraído. */
async function findAppRoot(dir, exeName, depth = 0) {
  const items = await fsp.readdir(dir, { withFileTypes: true });
  if (items.some((d) => d.isFile() && d.name.toLowerCase() === exeName.toLowerCase())) return dir;
  if (depth >= 2) return null;
  for (const d of items) {
    if (!d.isDirectory()) continue;
    const r = await findAppRoot(path.join(dir, d.name), exeName, depth + 1);
    if (r) return r;
  }
  return null;
}

/**
 * Descarga y prepara la versión nueva junto a `appRoot` (`<appRoot>.nuevo`). Devuelve la ruta preparada.
 * No reemplaza nada mientras la app sigue abierta.
 */
async function prepareUpdate({ manifest, appRoot, exeName, workDir, signal, onProgress }) {
  const zip = path.join(workDir, `launcher-${manifest.version}.zip`);
  await fsp.mkdir(workDir, { recursive: true });
  await download({ url: manifest.win32.url, dest: zip, sha256: manifest.win32.sha256, size: manifest.win32.size, signal, onProgress });
  const unpack = path.join(workDir, `launcher-${manifest.version}`);
  await fsp.rm(unpack, { recursive: true, force: true });
  try {
    await extractZip(zip, unpack);
  } finally {
    await fsp.rm(zip, { force: true }).catch(() => {});
  }
  const found = await findAppRoot(unpack, exeName);
  if (!found) throw new Error('El paquete del launcher no contiene la aplicación');
  const staged = `${appRoot}.nuevo`;
  await fsp.rm(staged, { recursive: true, force: true });
  // Mover es instantáneo; copiar (otro disco, o un archivo tomado) son cientos de operaciones de disco (EB-67).
  await fsp.rename(found, staged).catch(() => fsp.cp(found, staged, { recursive: true }));
  await fsp.rm(unpack, { recursive: true, force: true }).catch(() => {});
  // Constancia de lo preparado: si el reemplazo falla, al volver a abrir se ofrece de nuevo sin descargar.
  await fsp.writeFile(stagedInfoPath(workDir), JSON.stringify({ staged, manifest }), 'utf8');
  return staged;
}

const stagedInfoPath = (workDir) => path.join(workDir, 'staged.json');
const resultPath = (workDir) => path.join(workDir, 'result.json');

/**
 * Al arrancar: la versión ya descargada y lista para instalar (si sigue en disco y es más nueva que la que
 * corre), o null. Si ya no sirve (se instaló o es vieja), se borran la constancia y la carpeta preparada.
 */
async function readStaged({ workDir, current }) {
  let info = null;
  try { info = JSON.parse(await fsp.readFile(stagedInfoPath(workDir), 'utf8')); } catch { return null; }
  const manifest = parseManifest({ schema: 1, ...info?.manifest, downloads: { win32: info?.manifest?.win32 } });
  const exists = typeof info?.staged === 'string' && await fsp.stat(info.staged).then((s) => s.isDirectory(), () => false);
  if (manifest && exists && isNewer(manifest, current)) return { manifest, staged: info.staged };
  await fsp.rm(stagedInfoPath(workDir), { force: true }).catch(() => {});
  if (exists) await fsp.rm(info.staged, { recursive: true, force: true }).catch(() => {});
  return null;
}

/**
 * Al arrancar: el resultado del último reemplazo (lo escribe el script), una sola vez.
 * `skipped`: la app se volvió a abrir antes de poder reemplazarla; no es un error, se reintenta al cerrar.
 */
async function takeResult(workDir) {
  const file = resultPath(workDir);
  try {
    const r = JSON.parse((await fsp.readFile(file, 'utf8')).replace(/^﻿/, ''));
    return r && typeof r.ok === 'boolean'
      ? { ok: r.ok, version: String(r.version ?? ''), error: String(r.error ?? '').slice(0, 300), skipped: r.skipped === true }
      : null;
  } catch {
    return null;
  } finally {
    await fsp.rm(file, { force: true }).catch(() => {});
  }
}

// Recuperación ante un corte (apagado, cierre de sesión) justo entre los dos renombres: una entrada RunOnce
// de Windows completa el reemplazo (o vuelve a la versión anterior) en el próximo inicio de sesión.
const RUN_ONCE_KEY = 'HKCU:\\Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce';
const RUN_ONCE_NAME = 'ZUENA Plugins - completar actualizacion';
const RUN_ONCE_MAX = 255; // límite de Windows para el comando de RunOnce
const recoverScriptPath = (workDir) => path.join(workDir, 'recover.ps1');
const recoverConfigPath = (workDir) => path.join(workDir, 'recover.json');

const RECOVER_PS1 = `﻿$ErrorActionPreference = 'Stop'
# Completa un reemplazo del launcher interrumpido: si falta la carpeta de la app, pone la versión preparada
# (o, si no está, vuelve a la anterior). Si la carpeta está, no hace nada.
$c = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $PSScriptRoot 'recover.json') | ConvertFrom-Json
if (Test-Path -LiteralPath $c.appRoot) { exit 0 }
$leaf = Split-Path -Leaf $c.appRoot
if (Test-Path -LiteralPath $c.staged) {
  Rename-Item -LiteralPath $c.staged -NewName $leaf
  $res = @{ ok = $true; version = $c.version; error = '' }
} elseif (Test-Path -LiteralPath $c.old) {
  Rename-Item -LiteralPath $c.old -NewName $leaf
  $res = @{ ok = $false; version = $c.version; error = 'La actualización se interrumpió y se volvió a la versión anterior.' }
} else { exit 1 }
[IO.File]::WriteAllText($c.result, ($res | ConvertTo-Json -Compress), (New-Object Text.UTF8Encoding $false))
`;

/** Comando de RunOnce que ejecuta la recuperación (null si no entra en el límite de Windows). */
function recoverCommand(workDir) {
  const cmd = `powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -File "${recoverScriptPath(workDir)}"`;
  return cmd.length <= RUN_ONCE_MAX ? cmd : null;
}

/**
 * Lanza un PowerShell oculto que espera a que se cierre la app (el proceso principal y todos los que corren
 * desde su carpeta) y cambia la carpeta por la preparada, con vuelta atrás si algo falla y reintentos si
 * Windows todavía la tiene en uso. Deja el resultado en `result.json` y, si `relaunch`, vuelve a abrir la app.
 * - Corre desde la carpeta temporal: dentro de la carpeta de la app Windows no deja renombrarla (EB-50).
 * - Si la app se vuelve a abrir mientras espera, no toca nada (resultado `skipped`): se reintenta al cerrar.
 * - Antes de renombrar registra la recuperación en RunOnce y la quita al terminar (EB-53).
 * Las rutas viajan en un JSON, no en la línea de comandos.
 */
/** Deja en `workDir` el script de recuperación y sus rutas (los usa RunOnce si el reemplazo se corta). */
async function writeRecovery({ workDir, appRoot, staged, version }) {
  await fsp.mkdir(workDir, { recursive: true });
  await fsp.writeFile(recoverScriptPath(workDir), RECOVER_PS1, 'utf8');
  await fsp.writeFile(recoverConfigPath(workDir), JSON.stringify({ appRoot, staged, old: `${appRoot}.anterior`, version, result: resultPath(workDir) }), 'utf8');
}

/** Cuánto espera el script a que se cierre la app antes de dejarlo para el próximo cierre (segundos de reloj). */
const UPDATE_WAIT_SECONDS = 30;

async function applyOnExit({ pid, appRoot, staged, exePath, workDir, version, relaunch = true, runOnceKey = RUN_ONCE_KEY, waitSeconds = UPDATE_WAIT_SECONDS }) {
  const old = `${appRoot}.anterior`;
  await writeRecovery({ workDir, appRoot, staged, version });
  const dir = await fsp.mkdtemp(path.join(os.tmpdir(), 'zuena-update-'));
  const cfg = path.join(dir, 'update.json');
  const script = path.join(dir, 'update.ps1');
  await fsp.writeFile(cfg, JSON.stringify({
    pid, appRoot, staged, old, exePath, relaunch, version, result: resultPath(workDir), info: stagedInfoPath(workDir),
    runOnceKey, runOnceName: RUN_ONCE_NAME, recover: recoverCommand(workDir), wait: waitSeconds,
  }), 'utf8');
  await fsp.writeFile(script, `﻿$ErrorActionPreference = 'Stop'
$c = Get-Content -Raw -Encoding UTF8 -LiteralPath '${cfg.replace(/'/g, "''")}' | ConvertFrom-Json
Set-Location -LiteralPath $env:TEMP
$prefix = ($c.appRoot.TrimEnd('\\') + '\\').ToLowerInvariant()
function Test-AppRunning {
  if (Get-Process -Id $c.pid -ErrorAction SilentlyContinue) { return $true }
  foreach ($p in Get-Process -ErrorAction SilentlyContinue) {
    try { if ($p.Path -and $p.Path.ToLowerInvariant().StartsWith($prefix)) { return $true } } catch { }
  }
  return $false
}
function Write-Result($data) { [IO.File]::WriteAllText($c.result, ($data | ConvertTo-Json -Compress), (New-Object Text.UTF8Encoding $false)) }
function Set-Recovery {
  if (-not $c.recover) { return }
  try {
    # -Force solo cuando la clave no existe (sobre una clave existente la recrearía vacía).
    if (-not (Test-Path -LiteralPath $c.runOnceKey)) { New-Item -Path $c.runOnceKey -Force | Out-Null }
    New-ItemProperty -LiteralPath $c.runOnceKey -Name $c.runOnceName -Value $c.recover -PropertyType String -Force | Out-Null
  } catch { }
}
function Clear-Recovery { Remove-ItemProperty -LiteralPath $c.runOnceKey -Name $c.runOnceName -ErrorAction SilentlyContinue }
# Hasta $c.wait s de reloj (no de vueltas: con el equipo cargado cada revisión de procesos tarda más).
$clock = [Diagnostics.Stopwatch]::StartNew()
while ((Test-AppRunning) -and $clock.Elapsed.TotalSeconds -lt $c.wait) { Start-Sleep -Milliseconds 200 }
if (Test-AppRunning) {
  # La app se volvió a abrir: no se toca nada; se instala la próxima vez que se cierre.
  Write-Result @{ ok = $false; skipped = $true; version = $c.version; error = '' }
} else {
  $ok = $false; $err = ''
  for ($try = 0; $try -lt 25 -and -not $ok; $try++) {
    try {
      if (Test-Path -LiteralPath $c.old) { Remove-Item -LiteralPath $c.old -Recurse -Force }
      Set-Recovery
      Rename-Item -LiteralPath $c.appRoot -NewName (Split-Path -Leaf $c.old)
      try { Rename-Item -LiteralPath $c.staged -NewName (Split-Path -Leaf $c.appRoot) }
      catch { Rename-Item -LiteralPath $c.old -NewName (Split-Path -Leaf $c.appRoot); throw }
      $ok = $true
    } catch { $err = $_.Exception.Message; Start-Sleep -Milliseconds 400 }
  }
  Clear-Recovery
  if ($ok) {
    Remove-Item -LiteralPath $c.old -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $c.info -Force -ErrorAction SilentlyContinue
  }
  Write-Result @{ ok = $ok; version = $c.version; error = $err }
  if ($c.relaunch) { try { Start-Process -FilePath $c.exePath -WorkingDirectory (Split-Path -Parent $c.exePath) } catch { } }
}
Set-Location -LiteralPath $env:TEMP
Remove-Item -LiteralPath (Split-Path -Parent $MyInvocation.MyCommand.Path) -Recurse -Force -ErrorAction SilentlyContinue
`, 'utf8');
  // `cmd /c start` crea un proceso independiente que sobrevive al cierre de la app. Un PowerShell
  // "detached" sin consola no llega a arrancar, y un hijo común muere con el proceso padre.
  const line = `/d /s /c "start "" /min powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -File "${script}""`;
  const child = spawn('cmd.exe', [line], { cwd: dir, windowsVerbatimArguments: true, detached: true, stdio: 'ignore', windowsHide: true });
  child.unref();
}

module.exports = {
  parseManifest, fetchManifest, isNewer, prepareUpdate, applyOnExit, findAppRoot, readStaged, takeResult,
  recoverCommand, recoverScriptPath, writeRecovery, RUN_ONCE_NAME, UPDATE_WAIT_SECONDS,
};
