<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/kiannnx/zuena-plugins-releases/main/assets/logo-invertido.svg">
    <img src="https://raw.githubusercontent.com/kiannnx/zuena-plugins-releases/main/assets/logo.svg" alt="ZUENA" width="72" height="72">
  </picture>
</p>

<h1 align="center">ZUENA Plugins</h1>

<p align="center">
  Plugins de audio VST3 gratis y su launcher para Windows.<br>
  Código abierto bajo GNU AGPL v3. Sin cuenta, sin registro y sin pagar.
</p>

<p align="center">
  <a href="https://kiannnx.github.io/zuena-plugins-releases/"><img alt="Launcher" src="https://img.shields.io/badge/dynamic/json?url=https%3A%2F%2Fraw.githubusercontent.com%2Fkiannnx%2Fzuena-plugins-releases%2Fmain%2Flauncher.json&query=%24.version&label=launcher&color=181a1c"></a>
  <a href="https://github.com/kiannnx/zuena-plugins-releases/releases"><img alt="Descargas" src="https://img.shields.io/github/downloads/kiannnx/zuena-plugins-releases/total?label=descargas&color=181a1c"></a>
  <a href="LICENSE"><img alt="Licencia AGPL v3" src="https://img.shields.io/badge/licencia-AGPL%20v3-181a1c"></a>
  <a href="https://github.com/kiannnx/zuena-plugins/actions/workflows/build.yml"><img alt="Compilación y pruebas" src="https://github.com/kiannnx/zuena-plugins/actions/workflows/build.yml/badge.svg"></a>
  <img alt="Windows 10 y 11, 64 bits" src="https://img.shields.io/badge/Windows-10%20%7C%2011%20x64-181a1c">
  <img alt="Acceso anticipado" src="https://img.shields.io/badge/estado-acceso%20anticipado-ffd28a">
</p>

<p align="center">
  <a href="https://kiannnx.github.io/zuena-plugins-releases/"><b>Descargar</b></a> ·
  <a href="https://github.com/kiannnx/zuena-plugins-releases/releases">Todas las versiones</a> ·
  <a href="#sin-virus-ni-malware-cómo-comprobarlo-vos">Comprobar que es seguro</a> ·
  <a href="#compilar">Compilar desde el código</a> ·
  <a href="https://github.com/kiannnx/zuena-plugins/issues/new/choose">Reportar un error</a>
</p>

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/kiannnx/zuena-plugins-releases/main/assets/launcher-oscuro.jpg">
    <img src="https://raw.githubusercontent.com/kiannnx/zuena-plugins-releases/main/assets/launcher-claro.jpg" alt="El launcher de ZUENA Plugins mostrando ZUENA EQ en Destacado" width="900">
  </picture>
</p>

> [!WARNING]
> **Acceso anticipado.** ZUENA Plugins ya se puede usar en tus sesiones, pero está en desarrollo activo: salen versiones seguido, algunas funciones pueden cambiar y **puede tener errores**. Guardá copias de tus proyectos y, si algo falla, [contanos qué pasó](https://github.com/kiannnx/zuena-plugins/issues/new/choose). El launcher avisa de cada actualización y la instala verificada.

## Qué incluye

| Producto | Qué es |
|---|---|
| **ZUENA EQ** | Ecualizador dinámico de 24 bandas con fase natural 2×, analizador de espectro y ficha por banda |
| **ZUENA Luma** | Compresor óptico con modelos Clásico y Precisión, ganancia automática y curva en pantalla |
| **ZUENA Link** | Manda una pista a OBS (con su propia fuente para OBS, sin cable virtual), a una salida de Windows y a un WAV, con la deriva de reloj corregida |
| **ZUENA Sirena** | Afinación vocal en tiempo real: escala o notas MIDI, de robótica a natural, con formantes preservados (PSOLA) y modo Directo de baja latencia |
| **ZUENA Plugins** (launcher) | Instala y actualiza los plugins, con catálogo en línea y avisos de versiones nuevas |

<table>
  <tr>
    <td width="33%" align="center">
      <picture>
        <source media="(prefers-color-scheme: dark)" srcset="https://github.com/kiannnx/zuena-plugins-releases/releases/download/zuena-eq-v0.3.5/zuena-eq-shot-oscuro.jpg">
        <img src="https://github.com/kiannnx/zuena-plugins-releases/releases/download/zuena-eq-v0.3.5/zuena-eq-shot-claro.jpg" alt="ZUENA EQ: curva compuesta, bandas y espectro">
      </picture>
      <br><b>ZUENA EQ</b>
    </td>
    <td width="33%" align="center">
      <picture>
        <source media="(prefers-color-scheme: dark)" srcset="https://github.com/kiannnx/zuena-plugins-releases/releases/download/zuena-luma-v0.4.0/zuena-luma-shot-oscuro.jpg">
        <img src="https://github.com/kiannnx/zuena-plugins-releases/releases/download/zuena-luma-v0.4.0/zuena-luma-shot-claro.jpg" alt="ZUENA Luma: vúmetro, controles principales y curva de compresión">
      </picture>
      <br><b>ZUENA Luma</b>
    </td>
    <td width="33%" align="center">
      <picture>
        <source media="(prefers-color-scheme: dark)" srcset="https://github.com/kiannnx/zuena-plugins-releases/releases/download/zuena-link-v0.1.0/zuena-link-shot-oscuro.png">
        <img src="https://github.com/kiannnx/zuena-plugins-releases/releases/download/zuena-link-v0.1.0/zuena-link-shot-claro.png" alt="ZUENA Link: destinos de envío y nivel">
      </picture>
      <br><b>ZUENA Link</b>
    </td>
  </tr>
</table>

## Descargar e instalar

| | |
|---|---|
| **Página de descarga** | [kiannnx.github.io/zuena-plugins-releases](https://kiannnx.github.io/zuena-plugins-releases/): siempre la última versión, con su tamaño y su SHA-256 |
| **Releases** | [Todas las versiones](https://github.com/kiannnx/zuena-plugins-releases/releases): instalador `Setup-x64.exe`, ZIP portátil y cada plugin por separado |
| **Requisitos** | Windows 10 u 11 de 64 bits y un DAW que cargue VST3. Para ZUENA Link en OBS, OBS Studio de 64 bits |

1. Descargá el instalador y abrilo.
2. Si Windows muestra «Windows protegió tu PC», tocá **Más información › Ejecutar de todas formas**. Aparece porque los archivos no llevan una firma digital de editor (un certificado pago), no porque Windows haya encontrado algo. Abajo está cómo comprobarlo vos.
3. Seguí la guía de inicio. Desde el launcher instalás, actualizás y desinstalás cada plugin. El launcher aparece en Aplicaciones instaladas de Windows y se desinstala desde ahí.

## Sin virus ni malware: cómo comprobarlo vos

> [!IMPORTANT]
> ZUENA Plugins no contiene virus, malware, publicidad ni rastreadores. No hace falta creernos: el código es público y cada archivo se puede comprobar. Ningún análisis da una garantía absoluta, por eso te dejamos las herramientas para que lo verifiques vos.

**1. Analizalo con VirusTotal.** [VirusTotal](https://www.virustotal.com/) revisa un archivo con más de 70 antivirus a la vez. Buscá el archivo por su huella SHA-256 (está en la [página de descarga](https://kiannnx.github.io/zuena-plugins-releases/) y en el [README de las releases](https://github.com/kiannnx/zuena-plugins-releases#comprobar-cada-archivo), con un enlace directo por archivo) o [subilo vos](https://www.virustotal.com/gui/home/upload).

**2. Analizalo con Microsoft Defender.** Clic derecho sobre el archivo › **Analizar con Microsoft Defender**.

**3. Comprobá que es el archivo original.** En PowerShell, dentro de la carpeta donde lo descargaste:

```powershell
Get-FileHash .\ZUENA-Plugins-0.2.4-Setup-x64.exe -Algorithm SHA256
```

Tiene que dar exactamente el SHA-256 publicado. Si cambia un solo byte, la huella no coincide. El launcher hace la misma comprobación con cada plugin antes de instalarlo, y con cada actualización de sí mismo.

**4. Leé el código o compilalo vos.** Todo lo que se instala sale de este repositorio: los plugins (C++), el launcher (JavaScript) y el instalador (C#, en `Free-VST-Client/build/setup`). Podés compilarlo con las instrucciones de [Compilar](#compilar) y usar tu propia versión.

## Código abierto

El código se publica bajo la [GNU Affero General Public License v3](LICENSE). Podés estudiarlo, auditarlo, modificarlo y redistribuirlo. Cada cambio se compila y se prueba en público en [GitHub Actions](https://github.com/kiannnx/zuena-plugins/actions/workflows/build.yml): cualquiera puede ver qué se probó, en qué commit y con qué resultado.

## Qué hace en tu PC

| Qué | Detalle |
|---|---|
| **Dónde se instala** | El launcher, en `%LOCALAPPDATA%\Programs\ZUENA Plugins` (sin permisos de administrador). Los plugins, en `C:\Program Files\Common Files\VST3`, la carpeta que escanean todos los DAW. La fuente de OBS de ZUENA Link, en `%ProgramData%\obs-studio\plugins\zuena-link` |
| **Permisos** | Windows pide permiso de administrador solo para copiar o borrar en la carpeta VST3 común, una vez por operación. El launcher nunca corre siempre como administrador |
| **Conexiones** | `raw.githubusercontent.com` (catálogo y versión del launcher) y `github.com` (descargas). Nada más, salvo que actives las estadísticas anónimas |
| **Tus datos** | No pide cuenta, nombre ni correo. Las estadísticas anónimas son opcionales y vienen apagadas. Si las activás, envían un número al azar por instalación, la versión del launcher y de Windows, el idioma y qué plugins tenés. Si las apagás, se borra lo enviado |
| **Lo que no hace** | No se inicia con Windows, no instala servicios ni controladores, no muestra publicidad y no toca tus proyectos |

## Detalles técnicos

Para quien quiera saber exactamente cómo funciona antes de instalarlo.

**Launcher** (Electron 45, `Free-VST-Client`)

- La interfaz corre aislada: `contextIsolation`, `sandbox` y sin `nodeIntegration`, con una política de contenido estricta (CSP). No puede abrir ventanas ni navegar a otros sitios.
- El proceso principal solo acepta mensajes de la propia interfaz: cada llamada IPC verifica su origen.
- Solo descarga por `https://`. Cada archivo trae en el catálogo su SHA-256 y su tamaño, y si no coinciden se descarta antes de instalar.
- Descomprime con `yauzl` v3 y su propia extracción, protegida contra *zip-slip* (rutas absolutas o con `..`), enlaces simbólicos y bombas de descompresión (2 GB y 20.000 entradas como máximo).
- Solo copia archivos `.vst3` dentro de la carpeta de plugins elegida, y la fuente de OBS dentro de su carpeta. Las rutas se validan antes de escribir.
- Todo texto que llega del catálogo se muestra escapado, como texto.

**Plugins** (C++20, JUCE 8, VST3)

- Separación estricta: motor DSP (`Source/Core`, sin dependencias de interfaz), estado (`Source/State`) e interfaz (`Source/UI`).
- En el hilo de audio no se reserva memoria, no se bloquea y no se escribe a disco. La comunicación entre audio e interfaz usa colas sin bloqueo y valores atómicos.
- Se compila con todas las advertencias como errores (`/W4 /WX`).
- Cada parámetro tiene un control visible y cada control hace algo verificable. Las matrices en [`docs/`](docs) relacionan cada parámetro con su control y con la prueba que lo verifica.

**Pruebas**

- Motor: pruebas Catch2 del EQ, de Luma y de Sirena (detección, corrección, PSOLA, latencia medida y cero reservas en el hilo de audio), y del núcleo y la capa Windows de Link.
- Interfaz: auditorías automáticas que recorren cada control del editor del EQ, de Luma, de Link y de Sirena, más la carga real de cada VST3 en un host de prueba.
- Launcher: pruebas unitarias, pruebas de punta a punta con la app real (instalar, actualizar, desinstalar, guía de inicio) y autoactualización con la app empaquetada e instalada.
- Errores encontrados: cada uno queda registrado con su causa, la regla que lo evita y la prueba que lo cubre.

## Compilar

Requisitos: Windows 10/11 x64, Visual Studio 2022 (C++ de escritorio, incluye CMake y Ninja), Node.js 20 o superior.

```powershell
git clone --recursive https://github.com/kiannnx/zuena-plugins.git
cd zuena-plugins
tools\build.cmd
```

`tools\build.cmd` configura y compila en `build\release` (C++20, MSVC, `/W4 /WX`). Salidas principales:

| Objetivo | Resultado |
|---|---|
| `ZuenaEQ_VST3`, `ZuenaLuma_VST3`, `ZuenaLink_VST3`, `ZuenaSirena_VST3` | Plugins VST3 en `build\release\plugins\<Plugin>\<Plugin>_artefacts\Release\VST3` |
| `zuena_link_obs` | Fuente de OBS `zuena-link.dll` (se instala en `%ProgramData%\obs-studio\plugins\zuena-link\bin\64bit`) |
| `link_core_tests`, `link_platform_tests`, `link_qa` | Pruebas de ZUENA Link: puente de relojes, memoria compartida, grabación, WASAPI, VST3 e interfaz |
| `run_tests`, `luma_tests` | Pruebas del motor (Catch2) |
| `zeq_snapshot` | Auditoría de la interfaz del EQ (`zeq_snapshot audit`), capturas y medición (`bench`) |
| `luma_qa` | Auditoría del editor y del VST3 de Luma (`luma_qa editor`, `luma_qa host <vst3>`) |
| `sirena_tests`, `sirena_qa` | Pruebas de ZUENA Sirena: motor (Catch2), editor y VST3 real (`sirena_qa editor`, `sirena_qa host <vst3>`) |

Launcher:

```powershell
cd Free-VST-Client
npm ci
npm start          # ejecutar
npm test           # pruebas unitarias
npm run e2e        # pruebas de punta a punta con la app real
npm run package    # empaqueta los plugins compilados y el launcher
```

Con Smart App Control activado, Windows bloquea ejecutables propios sin firmar, también dentro de Windows Sandbox. Por eso todo se prueba en GitHub Actions (`.github/workflows/build.yml`), en cada push a cualquier rama:

| Trabajo | Qué hace |
|---|---|
| Plan | Calcula la huella del código nativo. Si ya hay VST3 probados con esa huella, no recompila C++ |
| Plugins (C++) | Compila con caché (sccache), corre las pruebas del motor y audita interfaz, VST3 y la fuente de OBS |
| Launcher · unitarias | Pruebas unitarias del launcher con los paquetes armados con esos VST3 |
| E2E · demo, E2E · resto | Las cinco suites E2E con la app real, repartidas en dos trabajos. Unitarias, E2E y paquete corren en paralelo |
| Launcher · paquete | Empaqueta el launcher, prueba la autoactualización con la app instalada y el instalador. Guarda la versión candidata |
| Launcher | Puerta final: pasa solo si pasó todo lo anterior. Es lo que exige la publicación |

Las pruebas de C++ y las unitarias dejan una tabla en el resumen de la corrida y sus informes JUnit en los artefactos `informes-*`. Cada noche se recompila todo, las pruebas nativas corren en orden aleatorio y las E2E se repiten tres veces. Si una E2E falla, sus capturas quedan en el artefacto `e2e-capturas-*`.

Se publica exactamente lo que probó el CI: `node tools/publish.mjs --from-ci <corrida>`. El script comprueba que la corrida pasó entera, que probó el mismo código y que cada archivo coincide en tamaño y SHA-256.

## Estructura

| Carpeta | Contenido |
|---|---|
| `plugins/ZuenaEQ` | EQ: motor DSP (`Source/Core`), estado (`Source/State`), interfaz (`Source/UI`), pruebas y herramientas |
| `plugins/ZuenaLuma` | Compresor Luma con la misma separación |
| `plugins/ZuenaSirena` | Sirena: detector YIN, corrector y desplazadores PSOLA y Directo (`Source/Core`), estado e interfaz |
| `plugins/ZuenaLink` | Link: núcleo sin dependencias (`Source/Core`), capa Windows (`Source/Platform`), VST3 y fuente de OBS (`obs`) |
| `Free-VST-Client` | Launcher Electron: proceso principal, interfaz, catálogo, instalador y pruebas |
| `tools` | Compilación, pruebas en Sandbox, galerías y publicación |
| `videos` | Vídeos de presentación (Remotion) |
| `web` | Página de descarga |
| `docs` | Matrices de controles: cada parámetro, su control y la prueba que lo verifica |
| `third_party` | JUCE y Catch2 como submódulos, en sus versiones oficiales |

Reglas de código: C++20, separación estricta entre DSP, estado e interfaz, y nada de reservar memoria, bloquear ni escribir a disco en el hilo de audio. Cada control visible tiene que hacer algo verificable y cada parámetro tiene que tener un control.

## Errores, ideas y seguridad

- **Un error:** abrí un [reporte](https://github.com/kiannnx/zuena-plugins/issues/new/choose) con el producto, la versión, tu DAW y los pasos para reproducirlo.
- **Una idea:** usá la plantilla de ideas en la misma página.
- **Un problema de seguridad:** no lo publiques en un issue. Seguí [SECURITY.md](SECURITY.md).

## Licencia y marca

El código se publica bajo la [GNU Affero General Public License v3](LICENSE). Podés estudiarlo, modificarlo y redistribuirlo. Si distribuís una versión modificada, publicá su código bajo la misma licencia.

El nombre **ZUENA**, el logo y la identidad visual no forman parte de la licencia. Las versiones modificadas tienen que usar otro nombre y otro logo.

Componentes de terceros y sus licencias: [THIRD_PARTY.md](THIRD_PARTY.md).

## Autor

Hecho por **Luciano Bengolea · k1anN** ([@kiannnx](https://github.com/kiannnx)). © 2026. El código, bajo AGPL v3; el nombre y la marca ZUENA, con todos los derechos reservados.

---

**English.** Free VST3 audio plugins (ZUENA EQ, ZUENA Luma, ZUENA Link: send a track to OBS through its own OBS source, a Windows output or a WAV) and their Windows launcher, open source under the GNU AGPL v3. **Early access:** usable today, under active development, and it may have bugs. Download it from the [download page](https://kiannnx.github.io/zuena-plugins-releases/). It contains no viruses, malware, ads or trackers; verify it yourself with [VirusTotal](https://www.virustotal.com/), Microsoft Defender and `Get-FileHash` against the published SHA-256, or build it from this repository. Build with Visual Studio 2022 using `tools\build.cmd` after cloning with `--recursive`. The ZUENA name and logo are not covered by the license; modified versions must use a different name and logo. Report security issues privately as described in [SECURITY.md](SECURITY.md).
