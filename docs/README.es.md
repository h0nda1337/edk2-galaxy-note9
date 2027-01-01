# EDK II para Samsung Galaxy Note9

**SM-N9600 · Snapdragon 845 · `crownqltechn`** · [English](../README.md)

Si Windows muestra el **código 43 en modo Download**, consulta la [guía del fix de USB para el Note9](https://github.com/h0nda1337/galaxy-note9-download-mode-fix/blob/main/README.es.md). Incluye las pruebas de detección y los resultados con distintos cables. No necesitas entrar en modo Download para probar este proyecto.

El firmware experimental llega a DXE en QEMU, reserva y libera memoria y ejecuta `CrownProbe.efi`. La aplicación revisa el mapa de memoria mediante los servicios de arranque UEFI. Al terminar se detiene de forma intencional.

> **No flashees el binario.** No se ha comprobado el arranque físico. El proyecto no genera una imagen Android para Odin y no incluye controladores de almacenamiento o pantalla. El modelo Exynos queda fuera de este perfil.

## Prueba en Linux o WSL

Instala las [dependencias indicadas en el README](../README.md#build-and-test). Desde una copia del repositorio ejecuta

```bash
bash build.sh
```

El script verifica las descargas por SHA-256, crea `build-note9`, compila EDK II y ejecuta 29 casos en QEMU. Para repetir la compilación usa otra carpeta nueva y sin espacios. Por ejemplo, `bash build.sh /tmp/note9-segunda`.

El resultado esperado es `29 tests passed (synthetic)`. En 20 de los casos la respuesta correcta es rechazar una configuración incompatible. Los registros quedan en `build-note9/workspace-crown/synthetic/`.

## Prueba nativa en el SM-N9600

El Snapdragon 845 ejecutó el validador del port como proceso AArch64 en Android. Pasaron los [10 casos de prueba](hardware.md). Las direcciones utilizadas son virtuales y privadas del proceso. El arranque físico desde el cargador de Samsung sigue pendiente.

## Consultar el teléfono

Con Android iniciado, el teléfono autorizado por ADB y PowerShell en la raíz del repositorio, ejecuta

```powershell
.\tools\Consultar-Note9.ps1
```

Este diagnóstico consulta las propiedades del SM-N9600 y omite el número de serie. No reinicia ni modifica el teléfono. Si hay más de un dispositivo idéntico puedes indicar `-TransportId`.

Para reproducir la segunda serie de pruebas con el AP local de `N9600ZHU9FWC1`, sigue la [guía de pruebas](tests.md). Se usan copias temporales de los árboles y se simula la memoria que normalmente configura el cargador. Conserva los archivos de firmware y cualquier árbol real en privado.
