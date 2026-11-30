// Reglas de capas y de tiempo real de ZUENA Sirena (CLAUDE.md §1.1 y §2), comprobadas sobre el código:
//   - Source/Core no incluye JUCE ni primitivas de bloqueo, hilos, E/S ni registro.
//   - Las funciones del camino de audio (process/push/update/place) no llaman a nada que reserve o bloquee.
import { readFileSync, readdirSync } from 'node:fs';

const dir = new URL('../Source/Core/', import.meta.url);
const files = readdirSync(dir).filter((f) => /\.(h|cpp)$/.test(f));
const forbiddenIncludes = /#include\s*[<"](juce_[^>"]*|mutex|thread|condition_variable|shared_mutex|future|semaphore|iostream|fstream|cstdio|chrono)[>"]/;
const forbiddenCalls = /\b(new\s+[A-Za-z_]|malloc|free|push_back|emplace_back|resize|reserve|assign|std::string|printf|std::cout|lock\(|wait\(|sleep_for|throw)\b/;
const problems = [];
let checked = 0;
for (const f of files) {
  const text = readFileSync(new URL(f, dir), 'utf8');
  text.split('\n').forEach((line, i) => {
    if (forbiddenIncludes.test(line)) problems.push(`${f}:${i + 1}: cabecera prohibida en Core: ${line.trim()}`);
  });
  // Cuerpos de las funciones del hilo de audio.
  const hot = /(?:void|bool|int|double|CorrectionState)\s+\w+::(process|push|update|place|analyse|refine|chooseNote|reset|applyStructure|configure|setRegister)\s*\([^)]*\)[^{]*\{/g;
  for (const m of text.matchAll(hot)) {
    let depth = 0, end = m.index + m[0].length - 1;
    for (; end < text.length; ++end) {
      if (text[end] === '{') ++depth;
      else if (text[end] === '}' && --depth === 0) break;
    }
    const body = text.slice(m.index, end);
    ++checked;
    const bad = body.match(forbiddenCalls);
    if (bad) problems.push(`${f}: ${m[1]}() usa «${bad[0]}» en el hilo de audio`);
  }
}
if (checked < 16) problems.push(`solo se encontraron ${checked} funciones del hilo de audio (se esperaban 16 o más)`);
if (problems.length) {
  console.error(problems.join('\n'));
  process.exitCode = 1;
} else {
  console.log(`Core OK: ${files.length} archivos sin JUCE ni bloqueos; ${checked} funciones del hilo de audio sin reservas`);
}
