# Validación

## Comprobaciones automáticas

`tests/DspTests.cpp` verifica trece grupos:

1. FFT e inversa a 2048, 4096 y 8192 puntos.
2. Los 426 parámetros, mapeos logarítmicos, guardado/restauración y rechazo de estados corruptos, truncados o con NaN.
3. Diez formas, siete pendientes de corte, Q extremo y frecuencias de muestreo de 32 a 384 kHz.
4. Paso transparente sin latencia y tratamiento de entradas no finitas.
5. Aislamiento Left/Right y Mid/Side.
6. FIR simétrico, latencia exacta y respuesta Bell de +6 dB.
7. Retardo de 16 muestras y respuesta en banda de Smooth 2x.
8. Reconstrucción de la etapa espectral y su latencia exacta.
9. Dinámica de banda y disparo con sidechain externo.
10. Selectividad en frecuencia de la dinámica espectral.
11. Reducción del error en una curva conocida mediante EQ Match.
12. Ausencia de reservas de memoria en el callback auditado y estrés de automatización con 24 bandas.
13. Ciclos de preparación, reset, destrucción y cambios de sample rate.

`tests/HostSmoke.cpp` es un host VST3 independiente para Windows. Hace tres cargas/descargas del DLL, crea 24 instancias y realiza 72 aperturas/cierres del editor. Verifica buses, float/double, bloques variables, automatización y estado. Guarda una captura real de la interfaz en el artefacto de validación.

El workflow de Windows utiliza además el **validador oficial de Steinberg**. El workflow de Linux ejecuta AddressSanitizer, UndefinedBehaviorSanitizer y LeakSanitizer. Los resultados de cada commit están en Actions; la existencia de estos tests no significa que todas sus ejecuciones hayan pasado.

## Comprobado durante el desarrollo local

El motor superó los trece grupos en Release y bajo AddressSanitizer/UndefinedBehaviorSanitizer en Linux. LeakSanitizer no funciona en el entorno local de desarrollo, por lo que la comprobación de fugas se ejecuta en GitHub Actions. La compilación cruzada de Windows x64 produjo un PE VST3 con los exports requeridos y únicamente dependencias del sistema de Windows.

## Validación pendiente en FL Studio

No se afirma una prueba real en FL Studio desde este entorno. Antes de dar por estable una versión, registrar:

- Versión de Windows, FL Studio y driver ASIO.
- 44.1/48/96 kHz, buffers 64/256/1024 y exportación offline.
- Escaneo con Verify plugins, aperturas/cierres del editor y varios plugins a la vez.
- Guardar/reabrir `.flp`, automatizar frecuencia/ganancia/Q y cargar presets.
- Rutas mono/estéreo, Left/Right/Mid/Side, sidechain externo y Solo.
- Compensación al pasar entre IIR, 2x, FIR y dinámica Spectral.
- Uso de CPU, transitorios, precisión de graves y posibles artefactos con ajustes extremos.

No hay garantía de equivalencia con FabFilter, de ausencia total de errores ni de compatibilidad con todas las configuraciones. Las diferencias funcionales están especificadas en `FEATURES.md`.
