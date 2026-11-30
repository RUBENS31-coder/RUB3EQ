# RUB3EQ

Ecualizador original de **RUB3NS — Las Letras en Canción**, desarrollado en C++17 para **Windows x64, VST3 y FL Studio**. Interfaz oscura con curvas de colores, 24 bandas, dinámica convencional y espectral, Mid/Side y procesamiento FIR de fase lineal.

**Versión 0.9.0: candidata de prueba.** La compilación y las pruebas automáticas se ejecutan en GitHub Actions. Una compilación correcta y el validador VST3 no sustituyen la prueba dentro de FL Studio. Consulta el resultado real de Actions y la [matriz de funciones](docs/FEATURES.md). RUB3EQ usa algoritmos propios; no reproduce exactamente el sonido o los algoritmos de FabFilter Pro-Q 4.

Esta rama `rub3eq-extended-0.9` conserva la versión 0.1.0 en `main`. La versión 0.9 usa un ID VST3 y formato de estado nuevos; no importa presets ni estados de 0.1.0. La instalación ocupa la misma ruta de plugin: guarda la versión anterior si necesitas seguir abriendo sus proyectos.

## Descargar e instalar

1. Abre **Actions → Windows VST3** y selecciona una ejecución completada correctamente para la rama `rub3eq-extended-0.9`.
2. Descarga el artefacto **RUB3EQ-Windows-x64**. Extrae el ZIP del artefacto y después `RUB3EQ-Windows-x64.zip`.
3. Cierra FL Studio. Ejecuta `Install-RUB3EQ.cmd` como administrador, o copia **la carpeta completa** `RUB3EQ.vst3` a `C:\Program Files\Common Files\VST3\`.
4. En FL Studio: **Options → Manage plugins → Verify plugins → Find installed plugins**. Abre RUB3EQ en un slot de efectos del Mixer.

Guía en español: [docs/GUIA-ES.md](docs/GUIA-ES.md).

## Funciones

- 24 bandas; Bell, Low/High Shelf, Low/High Cut, Notch, Band Pass, Tilt Shelf, Flat Tilt y All Pass.
- Frecuencia 10 Hz–30 kHz, ±30 dB, Q 0.1–30; cortes de 6 a 96 dB/octava.
- Procesamiento Stereo, Left, Right, Mid y Side por banda.
- Dinámica de banda y espectral para Bell y Shelves: rango, umbral, ataque, release, filtros del detector y sidechain externo.
- Zero Latency, Smooth 2x y Linear FIR. La latencia depende del modo y se informa al host.
- Clean, Gentle y Warm; mezcla seca/procesada, bypass y Auto Gain acotado a ±12 dB.
- Analizador Pre/Post/Sidechain con 2048/4096/8192 puntos, velocidad, rango, inclinación, freeze y resaltado de solapamientos.
- Spectrum Grab, dibujo de curvas, selección múltiple, undo/redo, comparación A/B, presets, escala y pantalla completa.
- Estado versionado, controles automatizables, audio de 32/64 bits y buses mono/estéreo. Sin JUCE, sin OpenGL, sin servicios de activación.

## Compilar en Windows

Instala **Visual Studio 2022, Desktop development with C++**, Windows SDK, Git y CMake 3.25 o posterior:

```powershell
git clone --branch rub3eq-extended-0.9 https://github.com/RUBENS31-coder/RUB3EQ.git
cd RUB3EQ
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release --output-on-failure
./scripts/Package.ps1 -BuildDir build -OutputDir dist
```

CMake descarga el SDK VST3 de Steinberg, fijado al commit `9fad9770f2ae8542ab1a548a68c1ad1ac690abe0` (3.8.0). Se ejecuta el validador oficial durante la compilación MSVC. El runtime de C++ se enlaza estáticamente. El ZIP final aparece en `dist/`.

Para usar un SDK local: `-DRUB3EQ_SDK_ROOT=C:/ruta/vst3sdk` con los submódulos `base`, `cmake`, `pluginterfaces` y `public.sdk` descargados.

## Pruebas portátiles

```sh
cmake -S . -B build-core -DRUB3EQ_BUILD_PLUGIN=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-core --parallel 2
ctest --test-dir build-core --output-on-failure
```

El motor se prueba en Linux y Windows. El host de prueba de Windows carga y descarga el DLL, abre y cierra el editor, verifica audio float/double, automatización, guardado y restauración, y negociación de buses. [Validación y límites](docs/VALIDATION.md).

## Diseño y dependencias

El audio se procesa en doble precisión interna. Los filtros IIR usan diseños RBJ/Butterworth; los FIR simétricos se calculan en un hilo de trabajo y se aplican mediante convolución particionada. La dinámica espectral usa FFT con ventanas sqrt-Hann y overlap-add. La interfaz usa Win32 y GDI+. El callback de audio no usa bloqueos, reserva de memoria ni acceso a archivos.

El analizador deja de calcular espectros cuando el editor está cerrado para reducir el consumo de CPU en sesiones con muchas instancias. El procesamiento espectral de audio sigue funcionando cuando está activado.

Los nombres y el diseño gráfico de RUB3EQ son propios. No se incluye código, logotipos ni recursos gráficos de FabFilter. El SDK VST3 está sujeto a su licencia MIT incluida en `licenses/`.
