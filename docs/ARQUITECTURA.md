# Arquitectura

Cadena principal (inserto):
Preamp -> Pitch -> De-Esser -> EQ -> Compresor -> Saturación -> Armonías -> Imagen estéreo -> Salida

Buses AUX internos, post-cadena: Send -> Reverb (100 % wet) -> Return; Send -> Delay (100 % wet) -> Return.
La suma ocurre en la salida: la señal seca no atraviesa los efectos.

- Source/dsp: un módulo por archivo, interfaz mv::Module (prepare/process/reset/latency).
- Proceso interno en double; parámetros por APVTS (automatización y estado).
- Cada módulo mantiene latencia constante, también en bypass; el host compensa la suma.
- IA (fase 6): análisis fuera del hilo de audio, produce una lista de cambios que se aceptan
  o rechazan uno a uno. Primero análisis DSP local (tonalidad, resonancias, sibilancia,
  dinámica, clipping) con reglas; un modelo ONNX opcional después. Sin parámetros aleatorios.

## Estado
| Fase | Estado |
|---|---|
| 1 Arquitectura | Hecha |
| 2 Motor y preamp | Hecha en código; falta escucha en DAW y validar con pluginval |
| 3 a 8 | Pendientes |

## Pruebas (Linux x86_64, GCC 13, JUCE 8.0.4)
44.1 a 192 kHz estables; bypass idéntico con retardo; 2º y 3er armónico presentes;
alias medido (9 kHz, drive máximo): -24 dBFS en 1x, -116 dBFS en 4x; NaN/Inf filtrados.
Latencia: 65 muestras.

## Limitaciones conocidas
- El preamp está inspirado en el carácter clásico; no es una emulación medida de un 1073.
- Editor genérico. Sin presets todavía. Los filtros saltan por bloque (posible zipper al automatizar).
- Cambiar oversampling en reproducción puede producir un clic.

## Antes de vender
- La imagen de referencia incluye logos y nombres de Neve, Teletronix, Universal Audio y FabFilter.
  No usarlos; tampoco "Auto-Tune" (marca de Antares). Usar nombres propios.
- Revisar la licencia de JUCE (AGPLv3 o comercial).
