# MIX VOCAL by IVER CHAMBI — v0.1 (fases 1 y 2)

## Compilar
Requisitos: CMake 3.22+, Git, y Visual Studio 2022 (C++) en Windows o Xcode en macOS.

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release
    cmake --build build --config Release --target MixVocalTests

Resultado en build/MixVocal_artefacts/Release/.

## Instalar
- Windows: copiar "MIX VOCAL.vst3" a C:\Program Files\Common Files\VST3
- macOS: VST3 a ~/Library/Audio/Plug-Ins/VST3 y AU a ~/Library/Audio/Plug-Ins/Components

Sin PC con compiladores: subir el proyecto a GitHub; la acción "build" genera Windows y macOS.

Actualizar: reemplazar el código, repetir la compilación y copiar de nuevo.
No cambiar los ID de parámetros ni PLUGIN_CODE (rompería sesiones guardadas).
