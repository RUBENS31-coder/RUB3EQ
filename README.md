# RUB3EQ

Ecualizador VST3 original de **RUB3NS — Las Letras en Canción**, para Windows x64 y uso en el mezclador de FL Studio. Versión **0.1.0 beta**. Interfaz oscura, curvas por color y control directo sobre el espectro.

**Esta versión implementa una selección amplia de las funciones solicitadas; no es una reproducción ni un reemplazo idéntico de FabFilter Pro-Q 4.** Natural Phase y los algoritmos propietarios de FabFilter no están incluidos. Consulta la [matriz de funciones y límites](docs/FEATURES.md).

- 24 bandas, 10 formas de filtro, ganancia ±30 dB, frecuencia 10 Hz–30 kHz limitada por Nyquist, Q 0.1–30 y cortes de 12–96 dB/octava.
- Stereo, Left, Right, Mid y Side independientes por banda.
- Dinámica de banda para Bell y shelves, ataque, recuperación, umbral, rango positivo/negativo y disparo interno o sidechain externo.
- Dinámica espectral por bin FFT, en el modo Spectral.
- Cero latencia, FIR lineal de 2049 coeficientes o modo Spectral. Compensación de latencia comunicada al host.
- Analizador Pre/Post/SC, resolución, velocidad, inclinación, rango, congelación y aviso de coincidencias con SC.
- Solo de banda, Auto Gain estimado, mezcla Wet/Dry, caracteres Clean/Gentle/Warm, presets y estado del proyecto.
- Edición múltiple, dibujo con Ctrl, captura de picos, EQ Match aproximado, A/B y deshacer/rehacer.
- Ventana redimensionable, escala y pantalla completa.

## Descargar e instalar

En [Actions](https://github.com/RUBENS31-coder/RUB3EQ/actions), abre la ejecución verde de **Build and validate Windows VST3** y descarga el artefacto **RUB3EQ-Windows-x64**. Extrae el ZIP del artefacto y después el ZIP de instalación que contiene.

1. Cierra FL Studio. Extrae **todo** el paquete de instalación.
2. Ejecuta `Install.cmd` y acepta la elevación de Windows para copiar el plugin a `C:\Program Files\Common Files\VST3\RUB3EQ.vst3`.
3. En FL Studio: **Options → Manage plugins**, activa **Verify plugins** y pulsa **Find installed plugins**.
4. Carga **RUB3EQ** como efecto en un canal del Mixer.

Alternativa manual: copia la carpeta completa `RUB3EQ.vst3` a la ruta indicada. El archivo binario está dentro de `Contents/x86_64-win`; no extraigas solo ese archivo ni lo renombres a `.dll`.

El paquete es x64. El runtime de MSVC se enlaza estáticamente para evitar una instalación adicional de Visual C++ Redistributable. No utiliza JUCE, WebView, un navegador ni servicios de red durante su ejecución.

La compilación y las pruebas automáticas de Windows no sustituyen una prueba dentro de tu instalación de FL Studio. La validación manual de FL Studio sigue pendiente; no se promete compatibilidad perfecta ni equivalencia sonora con Pro-Q 4.

## Compilar en tu cuenta de GitHub

Cada push a `main` ejecuta compilación MSVC x64, pruebas DSP, 16 ciclos de instancia, 64 aperturas/cierres de editor y Steinberg VST3 Validator. El ZIP solo se crea después de pasar esos controles. También puedes iniciar **Run workflow** en Actions. Se conservan informes de validación y una lista SHA-256 de los archivos del plugin.

## Compilar localmente

Windows: Visual Studio 2022 con Desktop development with C++, Git y CMake 3.25 o posterior.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target RUB3EQ rub3eq_dsp_tests rub3eq_host_tests validator --parallel 4
ctest --test-dir build -C Release --output-on-failure
./scripts/Package-Windows.ps1
```

Se descarga el VST3 SDK fijado al commit `9fad9770f2ae8542ab1a548a68c1ad1ac690abe0` (3.8.0). Para usar una copia local: `-DVST3_SDK_PATH=C:/ruta/vst3sdk`.

Pruebas de DSP sin descargar SDK:

```sh
cmake -S . -B build-dsp -DRUB3EQ_BUILD_PLUGIN=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-dsp
ctest --test-dir build-dsp --output-on-failure
```

El build de Linux sirve para validar el motor y la integración VST3; su editor está deshabilitado y no se distribuye como producto para Linux.

[Manual en español](docs/Manual-es.md) · [Funciones y límites](docs/FEATURES.md) · [Validación](docs/TESTING.md) · [Diseño DSP](docs/DSP.md)
