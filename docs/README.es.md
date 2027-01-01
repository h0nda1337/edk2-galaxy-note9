# EDK II para Samsung Galaxy Note9

**SM-N9600 · Snapdragon 845 · `crownqltechn`** · [English](../README.md)

Si Windows muestra el **código 43 en modo Download**, consulta la [guía del fix de USB para el Note9](https://github.com/h0nda1337/galaxy-note9-download-mode-fix/blob/main/README.es.md). Incluye las pruebas de detección y los resultados con distintos cables. No necesitas entrar en modo Download para probar este proyecto.

El firmware experimental llega a DXE en QEMU, reserva y libera memoria y ejecuta `CrownProbe.efi`. La aplicación revisa el mapa de memoria mediante los servicios de arranque UEFI. Al terminar se detiene de forma intencional.

> **No flashees el binario.** No se ha comprobado el arranque físico. El proyecto no genera una imagen Android para Odin y no incluye controladores de almacenamiento ni del panel físico. El modelo Exynos queda fuera de este perfil.

## Prueba en Linux o WSL

Instala las [dependencias indicadas en el README](../README.md#build-and-test). Desde una copia del repositorio ejecuta

```bash
bash build.sh
```

El script verifica las descargas por SHA-256, crea `build-note9`, compila EDK II y ejecuta 34 casos en QEMU. Para repetir la compilación usa otra carpeta nueva y sin espacios. Por ejemplo, `bash build.sh /tmp/note9-segunda`.

El resultado esperado es `34 tests passed (synthetic)`. En 23 de los casos la respuesta correcta es rechazar una configuración incompatible. Los registros quedan en `build-note9/workspace-crown/synthetic/`.

## Pruebas en el SM-N9600

El Snapdragon 845 ejecutó el validador del port como proceso AArch64 en Android. Pasaron los [14 casos nativos](native-results.json). Las direcciones utilizadas son virtuales y privadas del proceso.

También se ejecutó QEMU dentro de Android en el mismo Note9. De los [14 casos](android-qemu-results.json), seis completaron `CrownProbe.efi` y ocho se detuvieron con el código previsto. Los [pasos para repetir las pruebas](hardware.md) requieren ADB autorizado. Se eliminaron los archivos temporales al terminar.

El controlador gráfico pasó [tres pruebas nativas](native-gop-results.json). Dibuja la [carta de prueba](ram-gop.png) en memoria privada. La imagen de 720 × 1480 fue idéntica en el proceso nativo, en QEMU para Android y en las dos pruebas del PC. Las tres resoluciones dieron la misma suma de comprobación en todos los entornos. Los valores de formato y separación entre filas son parámetros de la [prueba gráfica](graphics.md).

La [prueba en pantalla](android-window.md) mostró la carta en el Note9 con una app temporal. Android informó un modo físico de 1440 × 2960 y una ventana de 1080 × 2220. Los **2.397.600 píxeles** de la ventana coincidieron con el dibujo esperado. La ventana no tenía el foco al tomar la lectura. La app se desinstaló al terminar. El [resultado](android-window.json) describe lo que recibió Android, sin medir la salida óptica del panel.

El arranque directo desde el cargador de Samsung sigue pendiente. Android permite ver que la propiedad de memoria ocupa 32 bytes, pero restringe la lectura de las direcciones reales. El validador ahora acepta bancos contiguos en cualquier orden y rechaza huecos en la zona que necesita el firmware. Todavía hay que confirmar el mapa de memoria real y una salida de diagnóstico antes de intentar ese arranque.

## Consultar el teléfono

Con Android iniciado, el teléfono autorizado por ADB y PowerShell en la raíz del repositorio, ejecuta

```powershell
.\tools\Consultar-Note9.ps1
```

Este diagnóstico consulta las propiedades del SM-N9600 y omite el número de serie. No reinicia ni modifica el teléfono. Si hay más de un dispositivo idéntico puedes indicar `-TransportId`.

Para reproducir la segunda serie de pruebas con el AP local de `N9600ZHU9FWC1`, sigue la [guía de pruebas](tests.md). Se usan copias temporales de los árboles y se simula la memoria que normalmente configura el cargador. Conserva los archivos de firmware y cualquier árbol real en privado.
