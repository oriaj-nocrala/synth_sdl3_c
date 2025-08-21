#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <stdbool.h>
#include <SDL2/SDL.h>

// Incluir TinySoundFont
#define TSF_IMPLEMENTATION
#include "lib/tsf.h"

// --- Configuración y Constantes ---
#define SAMPLE_RATE 44100
#define AUDIO_BUFFER_SIZE 4096
#define MAX_MIDI_EVENTS 32768
#define MAX_MIDI_NOTES 16384
#define MAX_MIDI_CHANNELS 16
#define MAX_MIDI_PITCH 128
#define DEFAULT_SOUNDFONT_PATH "./sf2/AcousticGrandPiano.sf2"

// --- Códigos de Error ---
typedef enum {
    MIDI_SUCCESS = 0,
    MIDI_ERROR_FILE_NOT_FOUND,
    MIDI_ERROR_INVALID_FORMAT,
    MIDI_ERROR_MEMORY_ALLOCATION,
    MIDI_ERROR_SOUNDFONT_LOAD,
    MIDI_ERROR_AUDIO_INIT
} MidiError;

// --- Estructuras ---
typedef struct {
    int pitch;
    int velocity;
    int channel;
    uint32_t start_time_ms;
    uint32_t end_time_ms;
} MidiNote;

typedef struct {
    MidiNote* notes;
    int note_count;
    int capacity;
    uint32_t total_duration_ms;
} MidiData;

typedef struct {
    uint32_t tick;
    uint8_t type;
    uint8_t channel;
    uint8_t data1;
    uint8_t data2;
    uint32_t tempo;
} MidiEvent;

typedef struct {
    uint32_t start_tick;
    int velocity;
    bool active;
} OpenNote;

typedef struct {
    int program;
    bool used;
    char name[64];
} ChannelInfo;

typedef struct {
    tsf* soundfont;
    MidiData* midi_data;
    SDL_AudioDeviceID audio_device;
    SDL_Window* window;
    bool is_playing;
    uint32_t start_time;
    int current_note_on;
    int current_note_off;
    ChannelInfo channels[MAX_MIDI_CHANNELS];
} MidiPlayer;

// --- Variables Globales ---
static MidiPlayer g_player = {0};

// --- Array de Nombres de Instrumentos GM ---
static const char* gm_instrument_names[128] = {
    "Acoustic Grand Piano", "Bright Acoustic Piano", "Electric Grand Piano", "Honky-tonk Piano",
    "Electric Piano 1", "Electric Piano 2", "Harpsichord", "Clavinet",
    "Celesta", "Glockenspiel", "Music Box", "Vibraphone", "Marimba", "Xylophone", "Tubular Bells", "Dulcimer",
    "Drawbar Organ", "Percussive Organ", "Rock Organ", "Church Organ", "Reed Organ", "Accordion", "Harmonica", "Tango Accordion",
    "Acoustic Guitar (nylon)", "Acoustic Guitar (steel)", "Electric Guitar (jazz)", "Electric Guitar (clean)",
    "Electric Guitar (muted)", "Overdriven Guitar", "Distortion Guitar", "Guitar Harmonics",
    "Acoustic Bass", "Electric Bass (finger)", "Electric Bass (pick)", "Fretless Bass",
    "Slap Bass 1", "Slap Bass 2", "Synth Bass 1", "Synth Bass 2",
    "Violin", "Viola", "Cello", "Contrabass", "Tremolo Strings", "Pizzicato Strings", "Orchestral Harp", "Timpani",
    "String Ensemble 1", "String Ensemble 2", "Synth Strings 1", "Synth Strings 2",
    "Choir Aahs", "Voice Oohs", "Synth Voice", "Orchestra Hit",
    "Trumpet", "Trombone", "Tuba", "Muted Trumpet", "French Horn", "Brass Section", "Synth Brass 1", "Synth Brass 2",
    "Soprano Sax", "Alto Sax", "Tenor Sax", "Baritone Sax", "Oboe", "English Horn", "Bassoon", "Clarinet",
    "Piccolo", "Flute", "Recorder", "Pan Flute", "Blown Bottle", "Shakuhachi", "Whistle", "Ocarina",
    "Lead 1 (square)", "Lead 2 (sawtooth)", "Lead 3 (calliope)", "Lead 4 (chiff)",
    "Lead 5 (charang)", "Lead 6 (voice)", "Lead 7 (fifths)", "Lead 8 (bass + lead)",
    "Pad 1 (new age)", "Pad 2 (warm)", "Pad 3 (polysynth)", "Pad 4 (choir)",
    "Pad 5 (bowed)", "Pad 6 (metallic)", "Pad 7 (halo)", "Pad 8 (sweep)",
    "FX 1 (rain)", "FX 2 (soundtrack)", "FX 3 (crystal)", "FX 4 (atmosphere)",
    "FX 5 (brightness)", "FX 6 (goblins)", "FX 7 (echoes)", "FX 8 (sci-fi)",
    "Sitar", "Banjo", "Shamisen", "Koto", "Kalimba", "Bag pipe", "Fiddle", "Shanai",
    "Tinkle Bell", "Agogo", "Steel Drums", "Woodblock", "Taiko Drum", "Melodic Tom", "Synth Drum", "Reverse Cymbal",
    "Guitar Fret Noise", "Breath Noise", "Seashore", "Bird Tweet", "Telephone Ring", "Helicopter", "Applause", "Gunshot"
};

// --- Prototipos de Funciones ---
const char* get_error_message(MidiError error);
const char* get_gm_instrument_name(int program_number);
MidiError init_midi_player(const char* soundfont_path);
void cleanup_midi_player(void);
MidiError load_midi_file(const char* filename);
void audio_callback(void* userdata, Uint8* stream, int len);
MidiError start_playback(void);
void update_playback(void);
void print_midi_info(void);
void print_progress(uint32_t current_ms, uint32_t total_ms);

// Funciones auxiliares para lectura MIDI
uint32_t read_be32(FILE* fp);
uint16_t read_be16(FILE* fp);
uint32_t read_var_len(FILE* fp);
int read_track_events(FILE* fp, long track_start, long track_end, MidiEvent* events, int max_events);
int compare_events(const void* a, const void* b);

// --- Implementación de Funciones ---

const char* get_error_message(MidiError error) {
    switch (error) {
        case MIDI_SUCCESS: return "Éxito";
        case MIDI_ERROR_FILE_NOT_FOUND: return "Archivo no encontrado";
        case MIDI_ERROR_INVALID_FORMAT: return "Formato MIDI inválido";
        case MIDI_ERROR_MEMORY_ALLOCATION: return "Error de asignación de memoria";
        case MIDI_ERROR_SOUNDFONT_LOAD: return "Error cargando SoundFont";
        case MIDI_ERROR_AUDIO_INIT: return "Error inicializando audio";
        default: return "Error desconocido";
    }
}

const char* get_gm_instrument_name(int program_number) {
    if (program_number < 0 || program_number > 127) {
        return "Inválido";
    }
    return gm_instrument_names[program_number];
}

MidiError init_midi_player(const char* soundfont_path) {
    memset(&g_player, 0, sizeof(MidiPlayer));
    
    // Cargar SoundFont
    printf("Cargando SoundFont: %s\n", soundfont_path);
    g_player.soundfont = tsf_load_filename(soundfont_path);
    if (!g_player.soundfont) {
        fprintf(stderr, "Error: No se pudo cargar el SoundFont\n");
        return MIDI_ERROR_SOUNDFONT_LOAD;
    }
    
    tsf_set_output(g_player.soundfont, TSF_STEREO_INTERLEAVED, SAMPLE_RATE, 0);
    
    // Inicializar SDL
    if (SDL_Init(SDL_INIT_AUDIO | SDL_INIT_VIDEO) < 0) {
        fprintf(stderr, "Error inicializando SDL: %s\n", SDL_GetError());
        return MIDI_ERROR_AUDIO_INIT;
    }
    
    // Crear ventana
    g_player.window = SDL_CreateWindow(
        "Reproductor MIDI - Presiona ESC para salir",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        640, 480, SDL_WINDOW_SHOWN
    );
    
    if (!g_player.window) {
        fprintf(stderr, "Error creando ventana: %s\n", SDL_GetError());
        return MIDI_ERROR_AUDIO_INIT;
    }
    
    // Configurar audio
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = SAMPLE_RATE;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = AUDIO_BUFFER_SIZE;
    want.callback = audio_callback;
    
    g_player.audio_device = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (g_player.audio_device == 0) {
        fprintf(stderr, "Error abriendo dispositivo de audio: %s\n", SDL_GetError());
        return MIDI_ERROR_AUDIO_INIT;
    }
    
    // Inicializar canales
    for (int i = 0; i < MAX_MIDI_CHANNELS; i++) {
        g_player.channels[i].program = 0;
        g_player.channels[i].used = false;
        strcpy(g_player.channels[i].name, get_gm_instrument_name(0));
    }
    
    printf("Reproductor MIDI inicializado correctamente\n");
    return MIDI_SUCCESS;
}

void cleanup_midi_player(void) {
    if (g_player.audio_device) {
        SDL_CloseAudioDevice(g_player.audio_device);
    }
    
    if (g_player.window) {
        SDL_DestroyWindow(g_player.window);
    }
    
    if (g_player.soundfont) {
        tsf_close(g_player.soundfont);
    }
    
    if (g_player.midi_data) {
        free(g_player.midi_data->notes);
        free(g_player.midi_data);
    }
    
    SDL_Quit();
    memset(&g_player, 0, sizeof(MidiPlayer));
}

void audio_callback(void* userdata, Uint8* stream, int len) {
    if (!g_player.soundfont) return;
    
    int sample_count = len / (sizeof(float) * 2);
    tsf_render_float(g_player.soundfont, (float*)stream, sample_count, 0);
}

uint32_t read_be32(FILE* fp) {
    uint8_t b[4];
    if (fread(b, 1, 4, fp) != 4) return 0;
    return (b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3];
}

uint16_t read_be16(FILE* fp) {
    uint8_t b[2];
    if (fread(b, 1, 2, fp) != 2) return 0;
    return (b[0] << 8) | b[1];
}

uint32_t read_var_len(FILE* fp) {
    uint32_t val = 0;
    uint8_t c;
    do {
        c = fgetc(fp);
        if (c == EOF) break;
        val = (val << 7) | (c & 0x7F);
    } while (c & 0x80);
    return val;
}

int compare_events(const void* a, const void* b) {
    const MidiEvent* ea = (const MidiEvent*)a;
    const MidiEvent* eb = (const MidiEvent*)b;
    if (ea->tick < eb->tick) return -1;
    if (ea->tick > eb->tick) return 1;
    return 0;
}

int read_track_events(FILE* fp, long track_start, long track_end, MidiEvent* events, int max_events) {
    if (fseek(fp, track_start, SEEK_SET) != 0) return 0;
    
    uint32_t current_tick = 0;
    uint8_t last_status = 0;
    int event_count = 0;
    
    while (ftell(fp) < track_end && event_count < max_events) {
        current_tick += read_var_len(fp);
        
        int status_byte = fgetc(fp);
        if (status_byte == EOF) break;
        
        uint8_t status = (uint8_t)status_byte;
        
        // Manejo de running status
        if (status < 0x80) {
            status = last_status;
            fseek(fp, -1, SEEK_CUR);
        } else {
            last_status = status;
        }
        
        MidiEvent* event = &events[event_count];
        event->tick = current_tick;
        event->type = status & 0xF0;
        event->channel = status & 0x0F;
        event->tempo = 0;
        
        // Procesar diferentes tipos de eventos
        if (event->type == 0x90 || event->type == 0x80 || event->type == 0xB0) {
            // Note On, Note Off, Control Change
            event->data1 = fgetc(fp);
            event->data2 = fgetc(fp);
            event_count++;
        } else if (event->type == 0xC0 || event->type == 0xD0) {
            // Program Change, Channel Aftertouch
            event->data1 = fgetc(fp);
            event->data2 = 0;
            event_count++;
        } else if (status == 0xFF) {
            // Meta event
            uint8_t meta_type = fgetc(fp);
            uint32_t len = read_var_len(fp);
            
            if (meta_type == 0x51 && len == 3) {
                // Tempo change
                event->type = 0xFF;
                event->data1 = meta_type;
                event->tempo = (fgetc(fp) << 16) | (fgetc(fp) << 8) | fgetc(fp);
                event_count++;
            } else {
                fseek(fp, len, SEEK_CUR);
            }
        } else {
            // Skip unknown events
            fseek(fp, 2, SEEK_CUR);
        }
    }
    
    return event_count;
}

MidiError load_midi_file(const char* filename) {
    FILE* fp = fopen(filename, "rb");
    if (!fp) {
        fprintf(stderr, "Error: No se pudo abrir el archivo %s\n", filename);
        return MIDI_ERROR_FILE_NOT_FOUND;
    }
    
    // Leer header MIDI
    char header[4];
    if (fread(header, 1, 4, fp) != 4 || memcmp(header, "MThd", 4) != 0) {
        fprintf(stderr, "Error: Formato MIDI inválido\n");
        fclose(fp);
        return MIDI_ERROR_INVALID_FORMAT;
    }
    
    uint32_t header_length = read_be32(fp);
    if (header_length < 6) {
        fprintf(stderr, "Error: Header MIDI inválido\n");
        fclose(fp);
        return MIDI_ERROR_INVALID_FORMAT;
    }
    
    uint16_t format = read_be16(fp);
    uint16_t num_tracks = read_be16(fp);
    uint16_t division = read_be16(fp);
    
    if (division == 0) division = 120;
    
    printf("\n=== Información del Archivo MIDI ===\n");
    printf("Formato: %d\n", format);
    printf("Número de pistas: %d\n", num_tracks);
    printf("División: %d ticks por negra\n", division);
    
    // Leer información de pistas
    typedef struct { long start, end; } TrackInfo;
    TrackInfo* track_info = (TrackInfo*)malloc(sizeof(TrackInfo) * num_tracks);
    if (!track_info) {
        fclose(fp);
        return MIDI_ERROR_MEMORY_ALLOCATION;
    }
    
    for (int i = 0; i < num_tracks; i++) {
        char track_header[4];
        if (fread(track_header, 1, 4, fp) != 4 || memcmp(track_header, "MTrk", 4) != 0) {
            fprintf(stderr, "Error: Header de pista inválido en pista %d\n", i);
            free(track_info);
            fclose(fp);
            return MIDI_ERROR_INVALID_FORMAT;
        }
        
        uint32_t track_len = read_be32(fp);
        track_info[i].start = ftell(fp);
        track_info[i].end = track_info[i].start + track_len;
        fseek(fp, track_len, SEEK_CUR);
    }
    
    // Leer todos los eventos
    MidiEvent* all_events = (MidiEvent*)malloc(sizeof(MidiEvent) * MAX_MIDI_EVENTS);
    if (!all_events) {
        free(track_info);
        fclose(fp);
        return MIDI_ERROR_MEMORY_ALLOCATION;
    }
    
    int total_events = 0;
    for (int i = 0; i < num_tracks; i++) {
        int track_events = read_track_events(fp, track_info[i].start, track_info[i].end,
                                           &all_events[total_events], MAX_MIDI_EVENTS - total_events);
        total_events += track_events;
        printf("Pista %d: %d eventos\n", i + 1, track_events);
    }
    
    // Ordenar eventos por tiempo
    qsort(all_events, total_events, sizeof(MidiEvent), compare_events);
    
    // Crear estructura de datos MIDI
    g_player.midi_data = (MidiData*)malloc(sizeof(MidiData));
    if (!g_player.midi_data) {
        free(all_events);
        free(track_info);
        fclose(fp);
        return MIDI_ERROR_MEMORY_ALLOCATION;
    }
    
    g_player.midi_data->notes = (MidiNote*)malloc(sizeof(MidiNote) * MAX_MIDI_NOTES);
    if (!g_player.midi_data->notes) {
        free(g_player.midi_data);
        free(all_events);
        free(track_info);
        fclose(fp);
        return MIDI_ERROR_MEMORY_ALLOCATION;
    }
    
    g_player.midi_data->note_count = 0;
    g_player.midi_data->capacity = MAX_MIDI_NOTES;
    g_player.midi_data->total_duration_ms = 0;
    
    // Convertir eventos a notas
    double us_per_tick = 500000.0 / division; // Tempo por defecto: 120 BPM
    OpenNote open_notes[MAX_MIDI_CHANNELS][MAX_MIDI_PITCH] = {0};
    
    // Calcular tiempos absolutos primero
    double* event_times = (double*)malloc(sizeof(double) * total_events);
    double current_time_ms = 0;
    uint32_t last_tick = 0;
    
    for (int i = 0; i < total_events; i++) {
        MidiEvent* e = &all_events[i];
        
        // Actualizar tiempo basado en diferencia de ticks
        if (e->tick > last_tick) {
            current_time_ms += ((e->tick - last_tick) * us_per_tick) / 1000.0;
            last_tick = e->tick;
        }
        
        event_times[i] = current_time_ms;
        
        // Actualizar tempo si es necesario
        if (e->type == 0xFF && e->data1 == 0x51) {
            us_per_tick = (double)e->tempo / division;
        }
    }
    
    // Ahora procesar eventos con tiempos correctos
    for (int i = 0; i < total_events; i++) {
        MidiEvent* e = &all_events[i];
        double time_ms = event_times[i];
        
        if (e->type == 0xC0) {
            // Program Change
            g_player.channels[e->channel].program = e->data1;
            g_player.channels[e->channel].used = true;
            strcpy(g_player.channels[e->channel].name, get_gm_instrument_name(e->data1));
        } else if (e->type == 0x90 && e->data2 > 0) {
            // Note On
            open_notes[e->channel][e->data1].start_tick = (uint32_t)time_ms;
            open_notes[e->channel][e->data1].velocity = e->data2;
            open_notes[e->channel][e->data1].active = true;
        } else if (e->type == 0x80 || (e->type == 0x90 && e->data2 == 0)) {
            // Note Off
            if (open_notes[e->channel][e->data1].active && g_player.midi_data->note_count < MAX_MIDI_NOTES) {
                MidiNote* note = &g_player.midi_data->notes[g_player.midi_data->note_count++];
                note->pitch = e->data1;
                note->velocity = open_notes[e->channel][e->data1].velocity;
                note->channel = e->channel;
                note->start_time_ms = open_notes[e->channel][e->data1].start_tick;
                note->end_time_ms = (uint32_t)time_ms;
                
                // Actualizar duración total
                if (note->end_time_ms > g_player.midi_data->total_duration_ms) {
                    g_player.midi_data->total_duration_ms = note->end_time_ms;
                }
                
                open_notes[e->channel][e->data1].active = false;
            }
        }
    }
    
    free(event_times);
    
    free(all_events);
    free(track_info);
    fclose(fp);
    
    printf("\nTotal de eventos procesados: %d\n", total_events);
    printf("Total de notas: %d\n", g_player.midi_data->note_count);
    printf("Duración estimada: %.2f segundos\n", g_player.midi_data->total_duration_ms / 1000.0);
    
    return MIDI_SUCCESS;
}

void print_midi_info(void) {
    printf("\n=== Instrumentos Utilizados ===\n");
    for (int i = 0; i < MAX_MIDI_CHANNELS; i++) {
        if (g_player.channels[i].used) {
            printf("Canal %2d: %s (#%d)\n", i, g_player.channels[i].name, g_player.channels[i].program);
        }
    }
    printf("==============================\n\n");
}

void print_progress(uint32_t current_ms, uint32_t total_ms) {
    if (total_ms == 0) return;
    
    int progress = (current_ms * 50) / total_ms;
    printf("\r[");
    for (int i = 0; i < 50; i++) {
        printf(i < progress ? "=" : " ");
    }
    printf("] %02d:%02d / %02d:%02d",
           (current_ms / 1000) / 60, (current_ms / 1000) % 60,
           (total_ms / 1000) / 60, (total_ms / 1000) % 60);
    fflush(stdout);
}

MidiError start_playback(void) {
    if (!g_player.midi_data || g_player.midi_data->note_count == 0) {
        return MIDI_ERROR_INVALID_FORMAT;
    }
    
    print_midi_info();
    
    printf("Iniciando reproducción...\n");
    printf("Presiona ESC para detener la reproducción\n\n");
    
    g_player.is_playing = true;
    g_player.start_time = SDL_GetTicks();
    g_player.current_note_on = 0;
    g_player.current_note_off = 0;
    
    SDL_PauseAudioDevice(g_player.audio_device, 0);
    
    return MIDI_SUCCESS;
}

void update_playback(void) {
    if (!g_player.is_playing) return;
    
    uint32_t current_time = SDL_GetTicks() - g_player.start_time;
    
    // Procesar Note On
    while (g_player.current_note_on < g_player.midi_data->note_count &&
           current_time >= g_player.midi_data->notes[g_player.current_note_on].start_time_ms) {
        
        MidiNote* note = &g_player.midi_data->notes[g_player.current_note_on];
        tsf_note_on(g_player.soundfont, note->channel, note->pitch, (float)note->velocity / 127.0f);
        g_player.current_note_on++;
    }
    
    // Procesar Note Off
    while (g_player.current_note_off < g_player.midi_data->note_count &&
           current_time >= g_player.midi_data->notes[g_player.current_note_off].end_time_ms) {
        
        MidiNote* note = &g_player.midi_data->notes[g_player.current_note_off];
        tsf_note_off(g_player.soundfont, note->channel, note->pitch);
        g_player.current_note_off++;
    }
    
    // Mostrar progreso
    print_progress(current_time, g_player.midi_data->total_duration_ms);
    
    // Verificar si la reproducción ha terminado
    if (g_player.current_note_off >= g_player.midi_data->note_count) {
        SDL_Delay(1000); // Esperar que las últimas notas se apaguen
        g_player.is_playing = false;
        printf("\n\nReproducción completada.\n");
    }
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Uso: %s <archivo.mid> [soundfont.sf2]\n", argv[0]);
        return 1;
    }
    
    const char* midi_file = argv[1];
    const char* soundfont_file = (argc > 2) ? argv[2] : DEFAULT_SOUNDFONT_PATH;
    
    // Inicializar reproductor
    MidiError error = init_midi_player(soundfont_file);
    if (error != MIDI_SUCCESS) {
        fprintf(stderr, "Error inicializando reproductor: %s\n", get_error_message(error));
        cleanup_midi_player();
        return 1;
    }
    
    // Cargar archivo MIDI
    error = load_midi_file(midi_file);
    if (error != MIDI_SUCCESS) {
        fprintf(stderr, "Error cargando archivo MIDI: %s\n", get_error_message(error));
        cleanup_midi_player();
        return 1;
    }
    
    // Iniciar reproducción
    error = start_playback();
    if (error != MIDI_SUCCESS) {
        fprintf(stderr, "Error iniciando reproducción: %s\n", get_error_message(error));
        cleanup_midi_player();
        return 1;
    }
    
    // Bucle principal
    SDL_Event event;
    while (g_player.is_playing) {
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT || 
                (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE)) {
                g_player.is_playing = false;
                break;
            }
        }
        
        update_playback();
        SDL_Delay(1);
    }
    
    // Limpieza
    SDL_PauseAudioDevice(g_player.audio_device, 1);
    cleanup_midi_player();
    
    return 0;
}