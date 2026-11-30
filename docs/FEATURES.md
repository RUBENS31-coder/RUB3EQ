# Funciones y diferencias

RUB3EQ 0.9.0 cubre estas funciones con un motor original. Esta tabla describe la implementación, no certifica equivalencia sonora con otro producto.

| Función solicitada | RUB3EQ | Detalle y límite |
|---|---|---|
| Windows / FL Studio / VST3 | Windows x64, VST3 | La prueba final en FL Studio debe completarse en una instalación real. |
| 24 bandas | Incluido | 24 bandas disponibles en cada instancia. |
| Bell, Notch y Shelves | Incluido | RBJ de doble precisión; shelving resonante mediante Q. |
| Low/High Cut | Incluido | 6, 12, 24, 36, 48, 72 y 96 dB/oct. |
| Band Pass y All Pass | Incluido | All Pass cambia fase en Zero Latency y Smooth 2x; no cambia nada en Linear FIR. |
| Tilt Shelf / Flat Tilt | Incluido | Dos shelves opuestos / ocho shelves escalonados; curvas propias. |
| Mid/Side por banda | Incluido | También Stereo, Left y Right. La línea amarilla es la respuesta a Mid; la discontinua muestra Side cuando difiere. |
| Dinámica convencional | Incluido | Bell y Low/High Shelf. Detector RMS filtrado, ataque, release, umbral y rango positivo/negativo. |
| Dinámica espectral | Incluido | Disparo por bins de FFT dentro de la banda, con densidad variable y envelope temporal. No es el algoritmo de Pro-Q 4. |
| Sidechain externo | Incluido | Bus auxiliar mono/estéreo y filtros HP/LP del detector. |
| Zero Latency | Incluido | IIR sin latencia cuando no hay procesamiento espectral. |
| Natural Phase | Alternativa propia | **Smooth 2x** usa sobremuestreo 2x y 16 muestras de latencia. No implementa el Natural Phase de FabFilter. Atenúa la parte más alta del espectro cerca de Nyquist. |
| Fase lineal | Incluido | FIR estático simétrico de 2049/4097/8193 taps y ventana Blackman; convolución particionada. La precisión en graves y con Q muy alto está limitada por la longitud. |
| Dinámica con fase lineal | Incluido con diferencia | El FIR estático precede a una etapa dinámica FFT. Esta etapa añade una ventana de latencia. |
| Gentle / Warm | Incluido | Saturación suave original; Warm añade asimetría. No emula circuitos específicos. Smooth 2x reduce aliasing al usar Character. |
| Auto Gain | Incluido | Compensación RMS adaptativa, suavizada y limitada a ±12 dB; no es un medidor LUFS ni un limitador. |
| Solo inteligente | Incluido | Audición filtrada de bandas y ruta seleccionada. Es un estado de monitorización que no se guarda en presets. |
| Analizador personalizable | Incluido | Pre/Post/Sidechain, rango 60/90/120 dB, tres velocidades, 2048/4096/8192 FFT, tilt 0–6 dB/oct y freeze. |
| Detección de colisiones | Parcial | Resalta solapamientos entre entrada y sidechain externo; no compara automáticamente otras instancias. |
| Spectrum Grab | Incluido | Busca un pico local en el espectro visible y crea una banda correctiva. |
| EQ Match | Incluido con diferencia | Captura referencia y fuente durante 2 s, normaliza nivel, suaviza y ajusta hasta ocho bandas Bell. Reemplaza las bandas existentes; usa Undo para regresar. |
| Dibujo de curvas | Incluido | Alt-arrastrar ajusta hasta ocho bandas Bell y reemplaza la curva existente. |
| Selección múltiple | Incluido | Shift-clic y Ctrl+A; arrastre conjunto de frecuencia/ganancia. |
| Undo/redo, A/B | Incluido | Hasta 64 cambios de la interfaz; instantánea alternativa A/B. No reemplaza el historial de automatización del DAW. |
| Interpolación de parámetros | Incluido | Suavizado de frecuencia, Q, ganancia, activación, salida y mezcla; crossfade en cambios de topología y FIR. |
| Escala / redimensionado / pantalla completa | Incluido | 75/100/125/150 %, soporte de escala del host y F11. |
| Garantía de sonido idéntico o “máxima calidad posible” | No se afirma | Requiere comparación auditiva y mediciones más amplias. No se realizó reverse engineering del producto de referencia. |

## Latencia exacta

| Modo | 2048 | 4096 | 8192 |
|---|---:|---:|---:|
| Zero Latency, sin Spectral | 0 | 0 | 0 |
| Smooth 2x, sin Spectral | 16 | 16 | 16 |
| Linear FIR, sin dinámica | 1280 | 2304 | 4352 |
| Zero Latency + Spectral | 2048 | 4096 | 8192 |
| Smooth 2x + Spectral | 2064 | 4112 | 8208 |
| Linear FIR + dinámica Band o Spectral | 3328 | 6400 | 12544 |

Valores en muestras. A 48 kHz, 4096 muestras equivalen a 85.33 ms. Los modos, la resolución y el tipo de dinámica no se anuncian como automatizables porque pueden cambiar la latencia. La activación de una banda espectral también puede cambiarla; conviene realizar esos cambios con la reproducción detenida.
