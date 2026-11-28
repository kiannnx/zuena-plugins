# Seguridad

## Comprobar que un archivo es el original

Cada archivo publicado tiene su huella SHA-256 en la [página de descarga](https://kiannnx.github.io/zuena-plugins-releases/) y en el [README de las releases](https://github.com/kiannnx/zuena-plugins-releases#comprobar-cada-archivo).

```powershell
Get-FileHash .\nombre-del-archivo -Algorithm SHA256
```

Si la huella no coincide, no abras el archivo y avisanos. Podés analizar cualquier archivo con [VirusTotal](https://www.virustotal.com/gui/home/upload) y con Microsoft Defender (clic derecho › **Analizar con Microsoft Defender**).

Descargá ZUENA Plugins solo desde la página de descarga o desde [kiannnx/zuena-plugins-releases](https://github.com/kiannnx/zuena-plugins-releases/releases). Una copia en otro sitio puede estar modificada.

## Versiones con soporte

ZUENA Plugins está en acceso anticipado. Solo la última versión del launcher y de cada plugin recibe correcciones; el launcher avisa cuando hay una nueva.

## Reportar una vulnerabilidad

No la publiques en un issue. Reportala en privado desde la pestaña **Security › Report a vulnerability** de este repositorio. Incluí:

- qué producto y qué versión,
- cómo reproducirlo,
- qué puede lograr alguien que lo aproveche.

Respondemos lo antes posible y avisamos cuando la corrección esté publicada.

## Qué cuenta como vulnerabilidad

- Que el launcher instale o ejecute un archivo que no coincide con su SHA-256 publicado.
- Que escriba fuera de su carpeta, de la carpeta de plugins elegida o de la carpeta de la fuente de OBS.
- Que la interfaz del launcher pueda ejecutar código del sistema, abrir ventanas o navegar a otros sitios.
- Que un plugin haga caer al DAW con datos o parámetros válidos de forma reproducible.
