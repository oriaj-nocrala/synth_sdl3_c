# 🎹 Synth SDL3 C

Un sintetizador musical desarrollado en C utilizando SDL2 para renderizado de audio en tiempo real.

## 🎵 Características

- **Sintetizador por Teclado**: Reproduce notas MIDI usando el teclado de tu computadora
- **Sintetizador MIDI**: Reproduce archivos MIDI con síntesis de ondas
- **SoundFont Support**: Utiliza TinySoundFont para reproducción de alta calidad con archivos SF2
- **Audio en Tiempo Real**: Renderizado de audio de baja latencia con SDL2

## 🛠️ Compilación

### Prerrequisitos

- GCC
- SDL2 development libraries
- pkg-config

En sistemas basados en Debian/Ubuntu:
```bash
sudo apt install gcc libsdl2-dev pkg-config
```

### Compilar

```bash
# Sintetizador por teclado
make main

# Sintetizador MIDI 
make midi

# Sintetizador con TinySoundFont
make tsf
```

## 🎮 Uso

### Sintetizador por Teclado (`sintetizador`)

```bash
./sintetizador
```

**Controles del Teclado:**
- `A S D F G H J K L ;` → Notas naturales (C4-E5)
- `W E T Y U` → Sostenidos/Bemoles
- Utiliza las teclas como un piano virtual

### Sintetizador MIDI (`sintetizador_midi`)

```bash
./sintetizador_midi archivo.mid
```

Reproduce archivos MIDI usando síntesis de ondas programática.

### Sintetizador TinySoundFont (`midi_tsf`)

```bash
./midi_tsf
```

Utiliza SoundFonts SF2 para una reproducción de audio de mayor calidad.

## 📁 Estructura del Proyecto

```
.
├── sintetizador.c        # Sintetizador principal por teclado
├── sintetizador_midi.c   # Reproductor MIDI con síntesis
├── midi_tsf.c           # Reproductor con TinySoundFont
├── instruments.h        # Definiciones de instrumentos
├── lib/
│   └── tsf.h           # TinySoundFont header
├── sf2/                # Archivos SoundFont
│   ├── AcousticGrandPiano.sf2
│   └── Jnsgm2.sf2
└── Makefile            # Sistema de construcción
```

## 🎶 SoundFonts

El proyecto incluye SoundFonts de muestra en la carpeta `sf2/`:
- `Jnsgm2.sf2` - SoundFont general por defecto
- `AcousticGrandPiano.sf2` - Piano acústico de alta calidad

## 🔧 Configuración

- **Sample Rate**: 44100 Hz
- **Buffer Size**: 2048 samples
- **Máximo de Voces**: 16 voces simultáneas
- **Rango MIDI**: Notas 0-127

## 📝 Notas de Desarrollo

Este proyecto demuestra:
- Síntesis de audio en tiempo real
- Procesamiento de eventos MIDI
- Integración con bibliotecas de audio SDL2
- Arquitectura modular para diferentes tipos de síntesis

## 🤝 Contribuciones

¡Las contribuciones son bienvenidas! Por favor, siéntete libre de enviar pull requests o reportar issues.

## 📄 Licencia

Este proyecto está disponible bajo licencia open source.

---

*Desarrollado con ❤️ usando C y SDL2*