#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <SDL2/SDL.h>

// --- Incluir TinySoundFont ---
// Coloca tsf.h en una carpeta 'lib' o donde prefieras
#define TSF_IMPLEMENTATION
#include "lib/tsf.h"

// --- Configuración y Constantes ---
#define SAMPLE_RATE 44100
#define AUDIO_BUFFER_SIZE 2048 // Tamaño del búfer de audio
#define DEFAULT_SOUNDFONT_PATH "./sf2/Jnsgm2.sf2" // Un buen SoundFont de piano por defecto

// --- Estructura principal del Sintetizador ---
typedef struct {
    tsf* soundfont;          // Puntero a la instancia de TinySoundFont
    SDL_AudioDeviceID audio_device;
    SDL_Window* window;
    bool is_running;
} KeyboardSynth;

KeyboardSynth default_synth;


// --- Mapeo de Teclas a Notas MIDI ---
// Convierte una tecla de SDL a un número de nota MIDI (0-127).
// C4 (Do central) es la nota MIDI 60.
int get_midi_note(SDL_Keycode keycode) {
    switch (keycode) {
        // --- Fila inferior (Z, X, C, V...) -> C4, D4, E4, F4... ---
        case SDLK_a: return 60; // C4 (Do)
        case SDLK_s: return 62; // D4 (Re)
        case SDLK_d: return 64; // E4 (Mi)
        case SDLK_f: return 65; // F4 (Fa)
        case SDLK_g: return 67; // G4 (Sol)
        case SDLK_h: return 69; // A4 (La)
        case SDLK_j: return 71; // B4 (Si)
        case SDLK_k: return 72; // C5 (Do)
        case SDLK_l: return 74; // D5 (Re)
        case SDLK_SEMICOLON: return 76; // E5 (Mi)

        // --- Fila superior (W, E, R, T...) -> Sostenidos/Bemoles ---
        case SDLK_w: return 61; // C#4 / Db4
        case SDLK_e: return 63; // D#4 / Eb4
        case SDLK_t: return 66; // F#4 / Gb4
        case SDLK_y: return 68; // G#4 / Ab4
        case SDLK_u: return 70; // A#4 / Bb4
        case SDLK_o: return 73; // C#5 / Db5
        case SDLK_p: return 75; // D#5 / Eb5
        default: return -1; // Tecla no mapeada
    }
}


// --- Callback de Audio ---
// Esta función ahora es increíblemente simple. Solo pide a TSF que renderice el audio.
void audio_callback(void* userdata, Uint8* stream, int len) {
    KeyboardSynth* synth = (KeyboardSynth*)userdata;
    // El número de muestras float es la longitud en bytes / (tamaño de float * num_canales)
    int sample_count = len / (sizeof(float) * 2);
    // Renderiza las muestras de audio directamente en el búfer de SDL
    tsf_render_float(synth->soundfont, (float*)stream, sample_count, 0);
}


// --- Inicialización del Sintetizador y SDL ---
bool init_synth(KeyboardSynth* synth, const char* soundfont_path) {
    memset(synth, 0, sizeof(KeyboardSynth));

    printf("Inicializando SDL...\n");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0) {
        fprintf(stderr, "Error inicializando SDL: %s\n", SDL_GetError());
        return false;
    }

    synth->window = SDL_CreateWindow("Sintetizador con SoundFont (ESC para salir)",
                                     SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                     800, 400, SDL_WINDOW_SHOWN);
    if (!synth->window) {
        fprintf(stderr, "Error creando ventana: %s\n", SDL_GetError());
        return false;
    }

    printf("Cargando SoundFont: %s\n", soundfont_path);
    synth->soundfont = tsf_load_filename(soundfont_path);
    if (!synth->soundfont) {
        fprintf(stderr, "Error: No se pudo cargar el SoundFont.\n");
        return false;
    }
    
    // Configura la salida de TSF para estéreo y la tasa de muestreo definida
    tsf_set_output(synth->soundfont, TSF_STEREO_INTERLEAVED, SAMPLE_RATE, 0);

    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = SAMPLE_RATE;
    want.format = AUDIO_F32SYS;
    want.channels = 2; // ESTÉREO
    want.samples = AUDIO_BUFFER_SIZE;
    want.callback = audio_callback;
    want.userdata = synth;

    synth->audio_device = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (synth->audio_device == 0) {
        fprintf(stderr, "Error abriendo dispositivo de audio: %s\n", SDL_GetError());
        return false;
    }
    
    // Muestra el nombre del primer preset (instrumento) del SoundFont
    printf("Instrumento cargado: %s\n", tsf_get_presetname(synth->soundfont, 0));
    printf("¡Listo para tocar! Usa las teclas A,S,D... y W,E,T... para hacer música.\n");

    synth->is_running = true;
    return true;
}


// --- Liberación de Recursos ---
void cleanup_synth(KeyboardSynth* synth) {
    if (synth->audio_device) {
        SDL_CloseAudioDevice(synth->audio_device);
    }
    if (synth->soundfont) {
        tsf_close(synth->soundfont);
    }
    if (synth->window) {
        SDL_DestroyWindow(synth->window);
    }
    SDL_Quit();
    printf("\nSintetizador detenido. ¡Adiós!\n");
}


// --- Bucle Principal ---
int main(int argc, char* argv[]) {
    const char* soundfont_file = (argc > 1) ? argv[1] : DEFAULT_SOUNDFONT_PATH;

    KeyboardSynth synth;
    if (!init_synth(&synth, soundfont_file)) {
        cleanup_synth(&synth);
        return 1;
    }
    
    int preset = 0;

    // Iniciar la reproducción de audio
    SDL_PauseAudioDevice(synth.audio_device, 0);

    SDL_Event event;
    while (synth.is_running) {
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
                case SDL_QUIT:
                    synth.is_running = false;
                    break;
                
                case SDL_KEYDOWN:
                    // Ignorar repeticiones automáticas de tecla
                    if (event.key.repeat == 0) {
                        if (event.key.keysym.sym == SDLK_ESCAPE) {
                            synth.is_running = false;
                            break;
                        }
                        
                        int note = get_midi_note(event.key.keysym.sym);
                        if (note != -1) {
                            // Activar nota: canal 0, nota MIDI, velocidad 1.0 (máxima)
                            tsf_note_on(synth.soundfont, preset, note, 1.0f);
                            printf("Nota ON:  %d\r", note);
                            fflush(stdout);
                        }
                        if(event.key.keysym.sym == SDLK_DOWN && preset < 128) {
                            preset++;
                            printf("Instrumento cambiado: %s\n", tsf_get_presetname(synth.soundfont, preset));
                            fflush(stdout);
                        }
                        if(event.key.keysym.sym == SDLK_UP && preset > 0) {
                            preset--;
                            printf("Instrumento cambiado: %s\n", tsf_get_presetname(synth.soundfont, preset));
                            fflush(stdout);
                        }
                    }
                    break;
                    
                case SDL_KEYUP:
                    {
                        int note = get_midi_note(event.key.keysym.sym);
                        if (note != -1) {
                            // Desactivar nota: canal 0, nota MIDI
                            tsf_note_off(synth.soundfont, 0, note);
                             printf("Nota OFF: %d\r", note);
                             fflush(stdout);
                        }
                    }
                    break;
            }
        }
        SDL_Delay(10);
    }

    cleanup_synth(&synth);
    return 0;
}