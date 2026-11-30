# RUB3EQ — guía para FL Studio

**Versión 0.9.0 · Windows x64 · VST3 · RUB3NS — Las Letras en Canción**

Esta candidata usa un nuevo ID VST3 y formato de presets. No carga estados de la versión 0.1.0 y su instalación reemplaza los archivos de esa versión; conserva la instalación anterior si tienes proyectos que la necesitan. El código 0.1.0 permanece en `main`.

## Instalar

1. Extrae todo el ZIP. Dentro debe aparecer una **carpeta** `RUB3EQ.vst3`, que contiene `Contents/x86_64-win/RUB3EQ.vst3`.
2. Cierra FL Studio y ejecuta `Install-RUB3EQ.cmd`. Si Windows indica falta de permisos, usa clic derecho → **Ejecutar como administrador**.
3. También puedes copiar la carpeta completa a `C:\Program Files\Common Files\VST3\RUB3EQ.vst3`.
4. En FL Studio abre **Options → Manage plugins**, activa **Verify plugins** y pulsa **Find installed plugins**. Para actualizar una versión ya instalada, usa también **Rescan previously verified plugins**.
5. Abre el Mixer, elige un canal y agrega **RUB3EQ** en un slot de efectos.

El instalador conserva una copia anterior en `%LOCALAPPDATA%\RUB3NS\RUB3EQ\Backups\previous` cuando ya existe una instalación. No copies únicamente el archivo interno ni cambies la extensión a `.dll`.

## Empezar

El preset **Init · Transparent** no activa ninguna banda. En Zero Latency y Character Clean, la señal atraviesa el motor sin alteración cuando no hay bandas activas.

| Acción | Control |
|---|---|
| Crear una banda | Doble clic sobre la gráfica, o **+ Band** |
| Frecuencia / ganancia | Arrastrar el punto de la banda |
| Q / ancho | Rueda del ratón sobre la gráfica o control **Q / Width** |
| Introducir un valor | Doble clic en el knob o campo numérico; Enter confirma, Esc cancela |
| Ajuste fino | Shift al arrastrar o usar la rueda |
| Tipo de filtro / ruta | Controles sobre los knobs o clic derecho en la gráfica |
| Varias bandas | Shift-clic en sus puntos; Ctrl+A selecciona las activas |
| Dibujar una curva | Alt + arrastrar; reemplaza las bandas actuales |
| Escuchar una banda | **Solo**, o tecla S |
| Eliminar | Seleccionar y pulsar Delete |
| Deshacer / rehacer | Undo/Redo o Ctrl+Z / Ctrl+Y |
| Comparar | Botón A/B |
| Congelar el analizador | Freeze o barra espaciadora |
| Bypass | Botón ACTIVE/BYPASS o tecla B |
| Pantalla completa | F11; F11 o Esc para salir |

## Dinámica

Selecciona una banda **Bell, Low Shelf o High Shelf**, abre **Dynamics** y elige **Band** o **Spectral**. Un **Range** negativo reduce ganancia cuando la señal supera **Threshold**; uno positivo la aumenta. **Attack** y **Release** controlan la respuesta temporal. El umbral usa dBFS del detector, no LUFS.

En **Band**, el nivel filtrado controla la ganancia de toda la banda. En **Spectral**, los bins que superan el umbral actúan individualmente; **Density** alta ofrece más selectividad. La resolución de FFT determina la precisión y la respuesta temporal. Los tiempos muy cortos están limitados por la duración de cada salto de FFT.

Para disparo externo, enruta el canal fuente como sidechain al canal que contiene RUB3EQ y asigna la entrada **Sidechain** en las conexiones de procesamiento del wrapper de FL Studio. Activa **Ext. trigger** en la banda. Si no hay señal externa, esa banda no debe dispararse. Los controles **Detector High Pass / Low Pass** limitan las frecuencias del detector.

## Modos y sonido

**Zero Latency** es el punto de partida para mezclar. **Smooth 2x** procesa el EQ a doble frecuencia de muestreo y agrega 16 muestras de latencia; tiene una caída cerca de Nyquist. Es una alternativa propia y no es Natural Phase de FabFilter. **Linear FIR** utiliza FIR simétricos y añade latencia; usa resoluciones mayores para mejorar la precisión en graves. All Pass solo cambia fase en los dos primeros modos.

**Clean** conserva procesamiento lineal. **Gentle** y **Warm** añaden saturación original. **Auto Gain** intenta mantener el nivel RMS para comparar el cambio de timbre; ajusta la salida manualmente si hace falta. No hay limitador de picos: revisa el medidor de salida del plugin y el de FL Studio.

Detén la reproducción al cambiar fase, resolución o bandas Spectral, y deja que FL Studio actualice la compensación de latencia. Bypass y Mix usan una señal seca alineada con la latencia declarada.

## Spectrum Grab y EQ Match

Con **Spectrum Grab** activo, reproduce audio y haz clic cerca de un pico: se añade una banda Bell estrecha con −3 dB. Ajusta la corrección de oído.

En **EQ Match**, captura primero la referencia desde Input o Sidechain durante dos segundos. Después reproduce la fuente que quieres ecualizar y elige **Capture source + apply 8-band match**. El resultado reemplaza las bandas actuales y elimina diferencias globales de nivel antes de ajustar el timbre. Usa Undo o A/B para comparar. La referencia vive en la sesión de la interfaz; la curva obtenida sí se guarda con el proyecto.

## Guardar y probar

FL Studio guarda los parámetros con el proyecto. El menú de presets permite guardar y abrir archivos `.r3eq`. Los modos Solo se desactivan al cargar un preset para evitar guardar una audición aislada por accidente. Los presets de fábrica son puntos de partida, incluido **Velvet Baritone** para una voz grave; adáptalos a la grabación.

Antes de usar esta versión en una sesión importante: prueba abrir/cerrar el editor varias veces, guardar/reabrir un `.flp`, exportar WAV y verificar sidechain y compensación de latencia. Si aparece un cierre, conserva la versión de Windows y FL Studio, sample rate, tamaño de buffer, modo, preset y registro de error para poder reproducirlo.

Instalación oficial de plugins en FL Studio: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/basics_externalplugins.htm
