---
titulo: Matriz de controles — ZUENA Sirena
tags: [ui, sirena, afinacion, matriz, eb-01, eb-02]
estado: activo
version: 0.1.0
actualizado: 2026-11-30
---

# Matriz de controles — ZUENA Sirena

> [!abstract] Contrato UI ↔ parámetros
> Cada parámetro de `plugins/ZuenaSirena/Source/State/Parameters.h` tiene un control visible, y cada control cambia algo real y verificable (anti `EB-01` / `EB-02`). Los 14 parámetros se publican al host con su texto en español («+1,5 st», «25 ms»), igual que en la perilla. Relacionado: [[06-ZUENA-Sirena]], [[Lista-Errores-Basicos]].

## Parámetros automatizables

| Parámetro (`id`) | Rango (inicio) | Control | Acción | Verificado por |
|---|---|---|---|---|
| `key` | Do … Si (Do) | Menú «Tonalidad» | Tónica de la escala | `sirena_editor` (menú → La, automatización → menú) · `sirena_dsp` (escalas) |
| `scale` | Cromática, Mayor, Menor, Menor armónica, Pentatónica mayor, Pentatónica menor (Cromática) | Menú «Escala» (el gráfico resalta las notas permitidas) | Notas hacia las que se corrige | `sirena_editor` · `sirena_dsp` («Escalas y notas», «afina una voz desafinada»: La#3 → Si3 en Do mayor) · `sirena_vst3` (estado) |
| `speed` | 0–400 ms (20 ms) | Perilla «Velocidad» | Tiempo de llegada a la nota; 0 = robótico | `sirena_dsp` («velocidad 0 fija la nota y la velocidad lenta deja respirar») · `sirena_vst3` (La3 +35 cent → 220,00 Hz) |
| `humanize` | 0–100 % (0 %) | Perilla «Humanizar» | Corrección más lenta en notas sostenidas (> 120 ms) | `sirena_dsp` («humanizar ablanda notas largas») |
| `margin` | 0–100 % (0 %) | Perilla «Margen» | Zona libre de 0–50 cent que se respeta sin corregir | `sirena_dsp` («margen, escala, histéresis…») |
| `vibrato` | 0–150 % (100 %) | Perilla «Vibrato» | Fracción del vibrato cantado que se conserva | `sirena_dsp` («vibrato conservado o aplanado») |
| `transpose` | −12 … +12 st (0) | Perilla «Transponer» | Desplaza la voz en semitonos | `sirena_dsp` · `sirena_vst3` (La3 +12 → 440 Hz) |
| `formant` | −6 … +6 st (0) | Perilla «Formantes» (atenuada y con aviso en Directo) | Mueve la envolvente sin cambiar la nota (solo Estudio) | `sirena_dsp` («PSOLA cambia la altura y conserva los formantes», estéreo con formantes) · `sirena_editor` (desactivada en Directo, activa en Estudio) |
| `voice` | Agudo 130–1100 Hz, Medio 80–800 Hz, Grave 55–500 Hz (Medio) | Menú «Registro» | Rango del detector y latencia de Estudio (15,6 / 25,2 / 36,5 ms a 48 kHz) | `sirena_dsp` (latencia medida = informada, 3 registros × 2 modos × 3 frecuencias) · `sirena_editor` (cambio → latencia informada) |
| `mode` | Estudio, Directo (Estudio) | Menú «Modo» | PSOLA con formantes o línea de retardo de ~4,4 ms | `sirena_dsp` · `sirena_vst3` (latencia de Directo < 6 ms y corrige) · `sirena_editor` |
| `midi` | Sí / no (no) | Botón «Notas MIDI» | La nota tocada por MIDI es el objetivo; sin notas, la escala | `sirena_vst3` (La3 tocado: La3 +80 cent → 220 Hz) · `sirena_dsp` · `sirena_editor` |
| `mix` | 0–100 % (100 %) | Perilla «Mezcla» | Voz corregida contra seca alineada | `sirena_dsp` (Mezcla 0 % = entrada retrasada exacta) |
| `output` | −12 … +12 dB (0 dB) | Perilla «Salida» | Nivel de salida | `sirena_dsp` (+6 dB exactos) |
| `bypass` | Sí / no (no) | Botón «Bypass» | Seca alineada con la latencia, con fundido de 10 ms | `sirena_dsp` · `sirena_vst3` (bypass compensado) · `sirena_editor` |

## Ajustes y acciones

| Control | Acción | Verificado por |
|---|---|---|
| Menú «Preset» (Natural, Pop, Robot, En vivo) | Carga Velocidad, Humanizar, Margen, Vibrato y Modo; se borra en cuanto un control se aparta (`EB-60`) | `sirena_editor` (Robot y En vivo; se borra al mover Velocidad) |
| Botón «Oscuro / Claro» (`dark`, guardado en el proyecto) | Cambia el tema | `sirena_editor` (capturas clara y oscura) |
| Gráfico «Detectada / Corregida» y panel de nota | Solo lectura: curva de 4 s, nota, desvío en cent, corrección y latencia | `sirena_editor` (la nota corregida llega: Sol4) · `sirena_dsp` (un punto cada 4 ms) |
