'use strict';
// Novedades del launcher (sección Destacado): plugins nuevos, actualizaciones y próximos lanzamientos.
// Se calculan con el catálogo (versión, fecha y cambios de cada versión), lo instalado y lo que el
// usuario ya vio. Sin dependencias de Electron: se prueba con node --test.

const { compareVersions } = require('./catalog');

const MAX_ITEMS = 6;
const MIN_ITEMS = 3; // si hay pocas novedades recientes, se completa con las últimas versiones
const RECENT_DAYS = 180;
const MAX_CHANGES = 3;
const MAX_NOTIFY_EACH = 3; // más plugins nuevos que esto en una sola revisión: un único aviso
const DAY = 24 * 60 * 60 * 1000;
const DATE_RE = /^(\d{4})-(\d{2})-(\d{2})$/;
const MONTHS = ['ene', 'feb', 'mar', 'abr', 'may', 'jun', 'jul', 'ago', 'sep', 'oct', 'nov', 'dic'];
const KIND_ORDER = { new: 0, update: 1, soon: 2 };

/** "2026-11-28" → milisegundos UTC de ese día; null si no es una fecha real. */
function parseDay(s) {
  const m = typeof s === 'string' ? DATE_RE.exec(s) : null;
  if (!m) return null;
  const [y, mo, d] = [Number(m[1]), Number(m[2]) - 1, Number(m[3])];
  const t = Date.UTC(y, mo, d);
  const back = new Date(t);
  return back.getUTCFullYear() === y && back.getUTCMonth() === mo && back.getUTCDate() === d ? t : null;
}

/** Día calendario local de `now` como milisegundos UTC (para comparar con parseDay sin husos horarios). */
function localDay(now) {
  const n = new Date(now);
  return Date.UTC(n.getFullYear(), n.getMonth(), n.getDate());
}

/** «28 nov» (mismo año) o «28 nov 2025». */
function shortDate(t, now) {
  const d = new Date(t);
  const sameYear = d.getUTCFullYear() === new Date(now).getFullYear();
  return `${d.getUTCDate()} ${MONTHS[d.getUTCMonth()]}${sameYear ? '' : ` ${d.getUTCFullYear()}`}`;
}

/** Fecha relativa al día de hoy: hoy, ayer, hace 3 días, hace 2 semanas, hace 4 meses; si no, la fecha. */
function relativeDay(t, now = Date.now()) {
  const days = Math.round((localDay(now) - t) / DAY);
  if (days < 0) return shortDate(t, now); // fecha futura (catálogo publicado antes de tiempo)
  if (days === 0) return 'hoy';
  if (days === 1) return 'ayer';
  if (days < 14) return `hace ${days} días`;
  if (days < 60) return `hace ${Math.round(days / 7)} semanas`;
  if (days < 365) return `hace ${Math.round(days / 30)} meses`;
  return shortDate(t, now);
}

/**
 * Lista de novedades para Destacado.
 * @param {object} o
 * @param {{plugins: object[], featured: string|null}} o.catalog  catálogo validado
 * @param {Record<string, {version: string|null}>} o.installed       lo instalado (versión en disco)
 * @param {Record<string, string>} o.seen                             id → última versión que el usuario vio
 * @param {string} o.platform                                         win32 | darwin
 * @param {number} [o.now]
 * @returns {{items: object[], unseen: number}}
 */
function buildNews({ catalog, installed = {}, seen = {}, platform, now = Date.now() }) {
  const all = [];
  for (const p of catalog?.plugins ?? []) {
    // Un plugin publicado que no se puede descargar en este sistema no es una novedad para este usuario.
    if (p.status === 'available' && !p.downloads?.[platform]) continue;
    const entry = p.changelog?.find((c) => c.version === p.version) ?? null;
    const time = parseDay(entry?.date);
    const firstRelease = !(p.changelog ?? []).some((c) => compareVersions(c.version, p.version) < 0);
    const kind = p.status === 'coming-soon' ? 'soon' : firstRelease ? 'new' : 'update';
    const inst = installed[p.id];
    let mine = null;
    if (inst && p.status === 'available') {
      mine = inst.version && compareVersions(p.version, inst.version) > 0
        ? { state: 'update', from: inst.version }
        : { state: 'installed' };
    }
    // Ya instalado en esta versión: no es nuevo para el usuario aunque nunca lo haya visto en Destacado.
    const unseen = seen[p.id] !== p.version && mine?.state !== 'installed';
    all.push({
      key: `${p.id}@${p.version}`, id: p.id, name: p.name, version: p.version, kind,
      date: time === null ? null : entry.date, time, when: time === null ? '' : relativeDay(time, now),
      changes: entry ? entry.items.slice(0, MAX_CHANGES) : [], unseen, mine,
    });
  }
  all.sort((a, b) => (b.time ?? -Infinity) - (a.time ?? -Infinity)
    || KIND_ORDER[a.kind] - KIND_ORDER[b.kind] || a.name.localeCompare(b.name, 'es'));
  const cutoff = localDay(now) - RECENT_DAYS * DAY;
  // Qué entra no depende de lo visto (si no, una novedad desaparecería mientras se la mira): lo reciente,
  // lo que viene, lo que no tiene fecha y lo que el usuario tiene que actualizar.
  const relevant = (i) => i.kind === 'soon' || i.time === null || i.time >= cutoff || i.mine?.state === 'update';
  const items = all.filter(relevant);
  for (const i of all) {
    if (items.length >= MIN_ITEMS) break;
    if (!items.includes(i)) items.push(i);
  }
  items.sort((a, b) => all.indexOf(a) - all.indexOf(b));
  const shown = items.slice(0, MAX_ITEMS);
  return { items: shown, unseen: shown.filter((i) => i.unseen).length };
}

/**
 * Marca novedades como vistas. Solo acepta claves `id@versión` que existan en el catálogo actual.
 * @returns {{seen: Record<string, string>, changed: boolean}}
 */
function markSeen(seen, catalog, keys) {
  const next = { ...seen };
  let changed = false;
  for (const key of Array.isArray(keys) ? keys : []) {
    if (typeof key !== 'string') continue;
    const at = key.lastIndexOf('@');
    if (at <= 0) continue;
    const id = key.slice(0, at);
    const version = key.slice(at + 1);
    const p = catalog?.plugins?.find((x) => x.id === id);
    if (!p || p.version !== version || next[id] === version) continue;
    next[id] = version;
    changed = true;
  }
  return { seen: next, changed };
}

/**
 * Plugins que aparecieron en el catálogo desde la última revisión, y los que pasaron de «Próximamente»
 * a disponibles. La primera vez (sin registro previo) solo se guarda el estado: no hay avisos.
 * @param {Record<string, string>|null} known   id → estado ('available' | 'coming-soon') de la última revisión
 * @returns {{known: Record<string, string>, added: object[], released: object[], messages: {text: string, pluginId: string|null}[]}}
 */
function catalogChanges(known, catalog) {
  const plugins = catalog?.plugins ?? [];
  const next = Object.fromEntries(plugins.map((p) => [p.id, p.status]));
  const first = !known || Object.keys(known).length === 0;
  const added = first ? [] : plugins.filter((p) => !(p.id in known));
  const released = first ? [] : plugins.filter((p) => known[p.id] === 'coming-soon' && p.status === 'available');
  // Cada aviso lleva su plugin (al tocarlo abre la ficha); el aviso agrupado lleva a Destacado.
  const messages = [];
  if (added.length > MAX_NOTIFY_EACH) {
    messages.push({ text: `${added.length} plugins nuevos en el catálogo. Miralos en Destacado.`, pluginId: null });
  } else {
    for (const p of added) {
      messages.push({
        text: p.status === 'coming-soon'
          ? `Próximamente: ${p.name}. Podés pedir que te avisemos cuando salga.`
          : `Nuevo plugin: ${p.name}. Miralo en Destacado.`,
        pluginId: p.id,
      });
    }
  }
  return { known: next, added, released, messages };
}

module.exports = { buildNews, markSeen, catalogChanges, relativeDay, parseDay, MAX_ITEMS };
