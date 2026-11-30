# RUB3EQ — guía rápida

Instala el paquete completo y escanea con Verify plugins en FL Studio. Usa una instancia como efecto del Mixer.

## Ecualización

- Doble clic en el gráfico: nueva banda. Arrastra el punto para frecuencia y ganancia.
- Rueda del ratón sobre un punto: Q. Los tres controles inferiores muestran valores precisos.
- Doble clic en un control circular: escribe un número. La frecuencia se introduce en Hz, incluso si la pantalla muestra kHz. Enter confirma y Esc cancela.
- Shift + clic: añade una banda a la selección. Ctrl+A: selecciona las bandas activas. Arrastra para desplazarlas juntas; Ctrl durante el arrastre permite ajuste fino.
- Ctrl + arrastre sobre el gráfico: dibuja varias bandas. Delete: desactiva las seleccionadas. Las pestañas 1–24 permiten recuperar bandas y sus ajustes.
- Elige forma, ruta Stereo/L/R/Mid/Side y pendiente abajo. La pendiente solo afecta Low Cut y High Cut.
- Solo escucha el rango de la banda. Desactiva Solo al terminar.

## Modos de procesamiento

**Zero Latency:** recomendado para grabación, mezcla y primera comprobación en FL Studio.

**Linear FIR:** EQ estático mediante FIR lineal, latencia 1536 muestras (32 ms a 48 kHz). Adecuado para curvas amplias; puede introducir pre-ringing. All Pass tiene magnitud unitaria y no modifica la fase en este modo. La dinámica de banda, si se activa, utiliza una etapa IIR posterior y deja de ser un procesamiento completamente lineal en fase.

**Spectral:** EQ estático IIR más dinámica por bin, latencia 2048 muestras (42.67 ms a 48 kHz). Seleccionar Spectral en una banda activa este modo global. Los parámetros de la banda siguen limitando la zona que se trata, y las frecuencias dentro de ella solo cambian si sus propios bins superan el umbral.

Detén la reproducción antes de cambiar el modo global. Es un ajuste no automatizable: cambia la latencia y notifica al host. Las curvas en pantalla representan la respuesta analítica del EQ; no representan la envolvente individual de cada bin espectral ni los pequeños errores del FIR finito.

## Dinámica y sidechain

Usa Bell o un shelf. Selecciona Dynamic, baja Threshold y elige rango negativo para reducir resonancias o positivo para realzar cuando el nivel suba. Attack y Release controlan la envolvente; la ratio es 2:1. El detector normal sigue el nivel RMS filtrado y enlaza los dos canales según la ruta elegida.

Para disparo externo, crea un envío sidechain desde otro canal del Mixer y asígnalo a la entrada auxiliar de RUB3EQ en las conexiones del wrapper de FL Studio. Activa External SC en la banda. La forma de asignarlo depende de la versión del wrapper: confirma que la traza SC del analizador muestra señal antes de ajustar Threshold. Una entrada sin audio no activa el detector.

## Analizador, picos y referencia

Analyzer abre Pre/Post/SC, resolución, velocidad, rango e inclinación. Freeze congela solo la visualización. Los puntos rojos inferiores señalan coincidencias de energía Pre/SC y sirven como pista visual.

Grab peaks activa la captura: un doble clic cerca del pico crea una banda a su frecuencia y -3 dB. Revisa la Q escuchando.

EQ Match:

1. Reproduce la referencia a través de esta instancia y pulsa Capture ref. Mantén reproducción durante 3 segundos.
2. Reproduce tu material fuente en la misma instancia y pulsa EQ Match durante otros 3 segundos.
3. Se añadirán hasta ocho bandas a las libres. Compara con Bypass, ajusta su fuerza y conserva lo útil. Undo revierte el conjunto.

El ajuste iguala tendencias tonales. No reemplaza el balance de una mezcla y no iguala volumen LUFS. La captura de referencia se conserva mientras el editor permanezca abierto.

## Nivel, carácter y comparación

Output ajusta ±24 dB. Mix combina señal tratada y original con la misma latencia. Auto Gain estima compensación a partir de la curva; comprueba la sonoridad escuchando. Los medidores de salida se ponen rojos al superar 0 dBFS; RUB3EQ no incluye un limitador.

Clean es transparente. Gentle y Warm añaden saturación propia. Estos modos no están sobremuestreados.

Copy guarda la configuración en la otra posición A/B. A/B intercambia ambas. Undo/Redo o Ctrl+Z/Ctrl+Y revisan los cambios de esta ventana. Save/Load guardan presets `.r3eq` con validación de integridad. El proyecto FLP conserva todos los parámetros activos.

Scale cambia tamaño. F11 o Full screen abre pantalla completa; Esc/F11 regresa. La esquina inferior derecha permite redimensionar si el host admite el ajuste.

Si no aparece el plugin, revisa que se copió la carpeta completa a `C:\Program Files\Common Files\VST3`, activa Rescan previously verified plugins y vuelve a escanear. Si aparece un error, conserva el informe del Plugin Manager y la versión de FL Studio/Windows para diagnosticarlo. El binario es Windows x64; no es un plugin FL nativo ni un archivo VST2 `.dll`.
