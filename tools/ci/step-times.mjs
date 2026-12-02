// Tabla de tiempos de la corrida para el resumen del CI: cada trabajo con su duración y los pasos que tardan
// 20 s o más. Así se ve dónde se va el tiempo y se puede medir una mejora antes y después.
// Uso (en el trabajo final): node tools/ci/step-times.mjs   (lee GITHUB_REPOSITORY, GITHUB_RUN_ID, GH_TOKEN)
import { appendFileSync } from 'node:fs';

const { GITHUB_REPOSITORY: repo, GITHUB_RUN_ID: run, GH_TOKEN: token, GITHUB_STEP_SUMMARY: summary } = process.env;
const seconds = (a, b) => (a && b ? Math.max(0, (Date.parse(b) - Date.parse(a)) / 1000) : null);
const text = (s) => (s == null ? '—' : s >= 60 ? `${Math.floor(s / 60)} min ${Math.round(s % 60)} s` : `${Math.round(s)} s`);

const response = await fetch(`https://api.github.com/repos/${repo}/actions/runs/${run}/jobs?per_page=100`, {
  headers: { Authorization: `Bearer ${token}`, Accept: 'application/vnd.github+json' },
});
if (!response.ok) {
  console.log(`No se pudieron leer los trabajos (${response.status}); la tabla de tiempos queda afuera.`);
  process.exit(0);
}
const { jobs } = await response.json();
const done = jobs.filter((j) => j.completed_at);
const start = Math.min(...jobs.map((j) => Date.parse(j.started_at)));
const end = Math.max(...done.map((j) => Date.parse(j.completed_at)));
const lines = ['### Tiempos de la corrida', '', `Hasta acá: **${text((end - start) / 1000)}** de reloj.`, '',
  '| Trabajo | Resultado | Duración | Pasos de 20 s o más |', '|---|---|---:|---|'];
for (const job of jobs) {
  const slow = (job.steps ?? [])
    .map((s) => ({ name: s.name, s: seconds(s.started_at, s.completed_at) }))
    .filter((s) => s.s != null && s.s >= 20)
    .sort((a, b) => b.s - a.s)
    .map((s) => `${s.name} (${text(s.s)})`)
    .join(' · ');
  lines.push(`| ${job.name} | ${job.conclusion ?? job.status} | ${text(seconds(job.started_at, job.completed_at))} | ${slow || '—'} |`);
}
const table = lines.join('\n') + '\n';
console.log(table);
if (summary) appendFileSync(summary, table);
