# Estado real de las funciones — 0.1.0 beta

| Solicitud | Implementación en RUB3EQ | Límite relevante |
|---|---|---|
| Hasta 24 bandas | Sí, con automatización de frecuencia, ganancia, Q, forma, ruta y dinámica | No hay surround/Atmos |
| Bell, Notch, shelves, cortes, Band Pass, Tilt, Flat Tilt, All Pass | Diez formas. Tilt combina dos shelves; Flat Tilt distribuye ocho shelves | Curvas propias, sin coincidencia garantizada con otro EQ |
| Cero latencia | Cascadas IIR en doble precisión | Fase mínima dependiente del filtro |
| Linear phase | FIR simétrico de 2049 taps, ventana Blackman, FFT de 4096 y bloques de 512 | Latencia 1536 muestras; resolución finita, precisión reducida en filtros muy estrechos y graves profundos |
| Natural Phase | No implementado | No se usa ese nombre para un algoritmo distinto |
| Dynamic EQ | Bell/Low Shelf/High Shelf, detector filtrado, ataque 0.1–250 ms, release 10–2000 ms, umbral -90–0 dBFS, rango ±24 dB | Ratio 2:1 fijo. En modo FIR, la dinámica es una etapa IIR posterior: el resultado dinámico completo no conserva fase lineal |
| Spectral dynamics | STFT 2048, hop 512, detector independiente por bin con ataque/release, soporte de banda Bell/shelf y ruta por banda | Requiere modo Spectral, latencia 2048 muestras, resolución a 48 kHz de 23.44 Hz por bin. No se combina con FIR lineal |
| Dinámica en otros modos | Los modos Static y Dynamic funcionan en Zero Latency y Linear FIR | Una banda marcada Spectral queda inactiva dinámicamente fuera del modo Spectral; conserva su EQ estático |
| Sidechain externo | Bus auxiliar mono/estéreo, filtrado por banda o detector por bin | Si no recibe audio externo, el disparo externo permanece sin señal; no usa el audio interno como sustituto |
| Mid/Side por banda | Stereo, L, R, M, S, en IIR/FIR/espectral | En mono el contenido Side es cero |
| Solo inteligente | Escucha pasa-banda centrada en frecuencia y Q, con la ruta de la banda | No reproduce el algoritmo propietario de Solo de FabFilter |
| Auto Gain | Estimación de energía de la transferencia para ruido rosa estéreo no correlacionado, limitada a ±24 dB y suavizada | No mide LUFS ni garantiza igual sonoridad para cualquier canción; no incluye la dinámica ni el carácter no lineal |
| Analizador personalizable | Pre/Post/SC, FFT 1024/2048/4096, tres velocidades, rango 60–120 dB, inclinación 0–6 dB/oct y freeze | Pre/Post no se alinean visualmente en tiempo al usar latencia; amplitud por ventana y máximo local, no un medidor de laboratorio |
| Collision detection | Puntos rojos cuando Pre y SC tienen energía y niveles cercanos en una zona | Heurística local; no detecta enmascaramiento psicoacústico ni otras instancias |
| Spectrum Grab | Doble clic con Grab activa ajusta frecuencia al pico local del analizador y crea un corte | No selección automática de todas las resonancias |
| EQ Match | Captura de referencia de 3 s y medición posterior de fuente de 3 s; hasta ocho bandas adicionales | Ajuste tonal aproximado, máximo ±6 dB por banda; no iguala fase, dinámica o LUFS. La referencia no se guarda al cerrar el editor |
| Sketch/multiselección | Ctrl-arrastre crea bandas; Shift selecciona varias; edición conjunta de frecuencia, gain, Q, forma, ruta y dinámica | Dibujo aproximado con bandas discretas, no ajuste matemático continuo |
| Smart Parameter Interpolation | Suavizado de frecuencia, Q y ganancia durante 20 ms; coeficientes cada 32 muestras; FIR en worker y transición de kernels | Cambios de topología, ruta y modo reinician estados. El cambio de modo requiere detener reproducción; no es libre de clics bajo cualquier automatización |
| Gentle/Warm | Saturación tanh suave; Warm asimétrico con bloqueo DC | Algoritmos propios sin sobremuestreo. Para máxima transparencia, usar Clean |
| Undo/redo y A/B | Historial de 100 ajustes y dos juegos de parámetros por editor | Historial y segundo juego A/B no persistentes; el estado activo sí se guarda en el proyecto |
| Interfaz, escala, fullscreen | GDI+ nativo, 80–175%, redimensionado, F11 | Windows x64. Fullscreen sale con Esc/F11 |

No se incluyen importación de presets FabFilter, lectura de su código, intercomunicación entre instancias, selección surround/Atmos ni modos de latencia/calidad adicionales de Pro-Q 4. Las marcas de terceros identifican la referencia funcional; no hay afiliación.
