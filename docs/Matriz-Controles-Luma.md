---
titulo: Matriz de controles — ZUENA Luma
tags: [ui, luma, compresor, matriz, eb-01, eb-02]
estado: activo
version: 0.5.0
actualizado: 2026-12-02
---

# Matriz de controles — ZUENA Luma

> [!abstract] Contrato UI ↔ parámetros
> Cada parámetro de `Source/State/Parameters.h` tiene un control visible y cada control mueve un parámetro real (anti `EB-01` / `EB-02`). Relacionado: [[04-ZUENA-Luma]], [[07-ZUENA-Luma-Caracter]], [[Luma-0.5-Plan]], [[Lista-Errores-Basicos]].

| Parámetro (`id`) | Rango | Control | Acción | Verificado por |
|---|---|---|---|---|
| `reduction` | 0–100 % | Perilla grande «Reducción» | Baja el umbral (−2 a −42 dB) | `luma_dsp` curva estática |
| `makeup` | −18 a +24 dB | Perilla grande «Ganancia» | Ganancia de la rama comprimida | `luma_dsp` mezcla y ganancia |
| `highpass` | 0–300 Hz | Perilla «Paso alto» | Paso alto del detector (0 = apagado) | `luma_dsp` detector |
| `emphasis` | 0–9 dB | Perilla «Énfasis» | Sensibilidad del detector por encima de 3,5 kHz | `luma_dsp` detector |
| `recovery` | 50–200 % | Perilla «Recuperación» | En Óptico escala las dos constantes de la célula y muestra «%». En FET, VCA y Válvula mapea al rango del carácter y la perilla muestra el tiempo real («235 ms»). El host ve el porcentaje | `luma_dsp` escalones · `luma_report` · `luma_editor` (EB-62) |
| `mix` | 0–100 % | Perilla «Mezcla» | Mezcla paralela, alineada con la latencia | `luma_dsp` mezcla y latencia |
| `limit` | Compress / Limit | Botón «Compress X:1 / Limit Y:1» | Con Limit manda el ratio de Limit del carácter (Óptico 12:1, FET 20:1 «todos los botones» con más color, VCA 10:1, Válvula 20:1) y la perilla Ratio queda inactiva | `luma_dsp` curva estática · `luma_editor` |
| `external` | Interno / externo | Botón «Interno / Externo» | Detector desde el bus sidechain (sin bus: entrada) | `luma_dsp` sidechain · `luma_vst3` |
| `bypass` | Sí / no | Botón «Bypass» (también el bypass del host) | Salida idéntica a la entrada | `luma_dsp` bypass |
| `meter` | Reducción / Entrada / Salida | Selector del vúmetro | Cambia la lectura de la aguja | `luma_editor` |
| `attack` | 1–40 ms | Perilla «Ataque» | En Óptico es el tiempo de la rama rápida. En los demás caracteres mapea al rango propio (FET 20–800 µs, VCA 0,1–30 ms, Válvula 0,2–0,8 ms) y la perilla muestra el tiempo real. El host ve la posición en ms de Óptico | `luma_dsp` escalones · `luma_report` (EB-64) · `luma_editor` |
| `stereoLink` | 0–100 % | Perilla «Enlace L/R» | Interpola la reducción independiente y la común | `luma_dsp` enlace L/R |
| `range` | 0–40 dB | Perilla «Rango» | Limita la reducción por canal en todos los caracteres | `luma_dsp` · `luma_vst3` |
| `detectorModel` | Clásico / Precisión | Selector junto a «Detector», visible solo en Óptico | Modelo de la célula óptica. Los demás caracteres tienen su detector propio, por eso el selector se oculta | `luma_dsp` · `luma_editor` |
| `autoMakeup` (0.4.0) | Apagado / encendido | Botón «Ganancia auto» (encendido: «Auto +X dB») | Suma la reducción estática de −18 dBFS RMS con la curva del carácter | `luma_dsp` (cuatro caracteres) · `luma_editor` |
| `character` (0.5.0) | Óptico / FET / VCA / Válvula | Cuatro botones en la fila «Dinámica» | Cambia detector, rodilla, tiempos y color con un fundido de 8 ms; la nueva célula arranca en la reducción vigente | `luma_dsp` (sin saltos al cambiar) · `luma_vst3` (cuatro caracteres) · `luma_editor` |
| `ratio` (0.5.0) | 1,5:1–20:1 | Perilla «Ratio» | Pendiente sobre el umbral en todos los caracteres. Inactiva con Limit | `luma_dsp` (pendiente exacta) · `luma_report` |
| `colour` (0.5.0) | 0–100 % | Perilla «Color» | Armónicos del carácter; en FET y Válvula crecen con la reducción. 0 % no agrega nada (bit a bit) | `luma_dsp` THD por carácter · `luma_report` |
| `lookahead` (0.5.0) | 0–10 ms | Perilla «Anticipo» | Retrasa el audio y no el detector; la latencia se informa al DAW. Cambiarla hace un fundido corto | `luma_dsp` latencia exacta · `luma_vst3` (271 muestras con 5 ms + 2×) |
| `oversampling` (0.5.0) | 1× / 2× / 4× | Selector en la cabecera | Sobremuestreo de la etapa de color (latencia 31 o 38 muestras) | `luma_dsp` aliasing · `luma_editor` · `luma_report` |
| `autoRelease` (0.5.0) | Apagado / encendido | Botón «Auto» en la fila «Dinámica», visible en FET, VCA y Válvula | Recuperación en dos etapas después de una compresión larga. Óptico ya lo hace siempre, por eso el botón se oculta | `luma_dsp` (más lento tras 2,5 s que tras 50 ms) · `luma_editor` |
| Curva | Solo lectura | Panel «Curva» | Curva estática con la fórmula del motor (`staticReductionDb`) para cada carácter, umbral y punto de trabajo | `luma_dsp` (lo medido coincide con lo dibujado) · `luma_report` |
| Escucha | Activada / apagada | Botón «Escuchar» | Monitoriza el detector filtrado. El bypass y la exportación tienen prioridad | `luma_editor` · `luma_dsp` |
| Presets | 10 de fábrica | Selector «Preset» | 4 ópticos y 2 por cada carácter nuevo; aplican carácter, diales, Limit y Auto como gestos | `luma_editor` |
| Tema | Claro / oscuro | Botón de tema | Guarda `dark` en el proyecto | `luma_editor` |

> [!check] Estado
> 21 parámetros automatizables. Los 15 de 0.4.0 conservan nombre, orden, ID, rango y valor inicial. Un proyecto de 0.4.0 abre en Óptico, 3:1, sin color, sin anticipo ni sobremuestreo, y suena bit a bit igual (prueba `luma_dsp` contra el motor publicado).
