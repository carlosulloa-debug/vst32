# Velvet EQ

EQ estilo Pultec con saturación analógica, interfaz minimalista (perillas hundidas), VST3 + AU para macOS.

## Compilar en tu Mac

Una sola vez:

```bash
xcode-select --install
brew install cmake
```

Luego, dentro de esta carpeta (`Velvet`):

```bash
cmake -B build -G Xcode
cmake --build build --config Release
```

La primera vez descarga JUCE (necesita internet) y tarda unos minutos.
Al terminar, el plugin se copia solo a:

- `~/Library/Audio/Plug-Ins/VST3/Velvet EQ.vst3`
- `~/Library/Audio/Plug-Ins/Components/Velvet EQ.component`

## En FL Studio

`Options > Manage plugins > Find installed plugins` (o "Verify plugins"). Aparece como **Velvet EQ** en la lista de efectos.

## Qué tiene

- **Low**: selector 20/30/60/100 Hz + Boost + Atten (usarlos juntos da el truco Pultec).
- **High**: selector de frecuencia 3k–16k + Boost + Bandwidth, y Atten con selector 5k/10k/20k.
- **Drive**: saturación asimétrica tipo tubo/cinta (armónicos pares, calidez).
- **Presence**: satura solo los medios altos (~3 kHz).
- **Mix / Output**.
- Pantalla izquierda: curva real del EQ. Pantalla derecha: curva de transferencia de la saturación (entrada → salida) con un punto que se mueve con la señal.
- Sobremuestreo 4x en la saturación (menos aliasing). Reporta latencia a FL Studio.

## Dónde tocar el sonido

`PluginProcessor.cpp`: `makeEQ()` (frecuencias, Q, cantidad de dB) y el bucle de saturación en `processBlock()`.
`PluginProcessor.h`: `Shaper` (la curva de saturación).

## Compilar en GitHub (sin instalar nada)

1. Crea un repositorio nuevo y sube TODO el contenido de esta carpeta, incluida la carpeta oculta `.github`.
2. Ve a la pestaña **Actions**: el workflow "Build Velvet EQ" corre solo con cada push (o dale a "Run workflow").
3. Al terminar (unos 10 minutos), descarga el artefacto **Velvet-EQ-mac**: trae el `.vst3` y el `.component`.
4. Copia el `.vst3` a `~/Library/Audio/Plug-Ins/VST3/` y el `.component` a `~/Library/Audio/Plug-Ins/Components/`.
5. Como lo descargas de internet, macOS lo bloquea: abre Terminal y corre
   `xattr -cr ~/Library/Audio/Plug-Ins/VST3/"Velvet EQ.vst3"` (y lo mismo con el `.component`).
6. En FL Studio: Options > Manage plugins > Find installed plugins.
