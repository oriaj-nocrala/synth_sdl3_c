#include <SDL2/SDL.h>
#include <math.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h> // Necesario para qsort y malloc
#include "instruments.h"

// --- Parámetros del Sintetizador ---
#define SAMPLE_RATE 44100
#define MAX_VOICES 16
#define MASTER_AMPLITUDE 0.25f
#define VOICE_AMPLITUDE (MASTER_AMPLITUDE / MAX_VOICES)
const double PI = 3.14159265358979323846;

// --- Estructuras del Sintetizador ---
typedef struct {
    double phase;
    double frequency;
    int note_id;
    int is_active;
} Voice;

typedef struct {
    Voice voices[MAX_VOICES];
} PolySynthData;

// --- Estructuras para los Datos MIDI ---
typedef struct {
    int pitch;
    uint32_t start_time_ms;
    uint32_t end_time_ms;
} MidiNote;

typedef struct {
    MidiNote* notes;
    int note_count;
} MidiData;

// --- ESTRUCTURAS Y FUNCIONES DEL NUEVO LECTOR DE MIDI ---

// Estructura para un evento MIDI intermedio
typedef struct {
    uint32_t tick;
    uint8_t type;
    uint8_t channel;
    uint8_t data1;
    uint8_t data2;
    uint32_t tempo;
    int track_num;
} MidiEvent;

// Declaraciones de funciones auxiliares
uint32_t read_be32(FILE* fp);
uint16_t read_be16(FILE* fp);
uint32_t read_var_len(FILE* fp);

// Función para leer todos los eventos de una pista y almacenarlos
static int read_track_events(FILE* fp, long track_start, long track_end, 
                           MidiEvent* events, int max_events, int track_num) {
    fseek(fp, track_start, SEEK_SET);
    uint32_t current_tick = 0;
    uint8_t last_status = 0;
    int event_count = 0;
    
    while (ftell(fp) < track_end && event_count < max_events) {
        uint32_t delta_time = read_var_len(fp);
        current_tick += delta_time;
        
        uint8_t status = fgetc(fp);
        if (status < 0x80) { // Running status
            fseek(fp, -1, SEEK_CUR);
            status = last_status;
        }
        last_status = status;
        
        MidiEvent* event = &events[event_count];
        event->tick = current_tick;
        event->track_num = track_num;
        event->type = status & 0xF0;
        event->channel = status & 0x0F;
        
        if (event->type == 0x90) { // Note On
            event->data1 = fgetc(fp);
            event->data2 = fgetc(fp);
            event_count++;
        }
        else if (event->type == 0x80) { // Note Off
            event->data1 = fgetc(fp);
            event->data2 = fgetc(fp);
            event_count++;
        }
        else if (event->type == 0xC0) { // Program Change
            event->data1 = fgetc(fp);
            event->data2 = 0; // Program Change solo tiene 1 byte de data
            event_count++;
        }
        else if (status == 0xFF) { // Meta event
            uint8_t meta_type = fgetc(fp);
            uint32_t len = read_var_len(fp);
            
            if (meta_type == 0x51 && len == 3) { // Set Tempo
                event->type = 0xFF;
                event->data1 = meta_type;
                event->tempo = (fgetc(fp) << 16) | (fgetc(fp) << 8) | fgetc(fp);
                event_count++;
            }
            else if (meta_type == 0x2F) { // End of Track
                fseek(fp, len, SEEK_CUR);
                break;
            }
            else {
                fseek(fp, len, SEEK_CUR);
            }
        }
        else {
            // Saltar otros eventos
            if (event->type == 0xC0 || event->type == 0xD0) {
                fseek(fp, 1, SEEK_CUR);
            } else {
                fseek(fp, 2, SEEK_CUR);
            }
        }
    }
    
    return event_count;
}

// Función de comparación para ordenar eventos por tick
static int compare_events(const void* a, const void* b) {
    const MidiEvent* ea = (const MidiEvent*)a;
    const MidiEvent* eb = (const MidiEvent*)b;
    
    if (ea->tick < eb->tick) return -1;
    if (ea->tick > eb->tick) return 1;
    return 0;
}

// Lector de MIDI principal
MidiData* load_midi_file(const char* filename) {
    FILE* fp = fopen(filename, "rb");
    if (!fp) {
        fprintf(stderr, "Error: No se pudo abrir el archivo MIDI '%s'\n", filename);
        return NULL;
    }

    char buffer[4];
    fread(buffer, 1, 4, fp); read_be32(fp);
    uint16_t format = read_be16(fp);
    uint16_t num_tracks = read_be16(fp);
    uint16_t division = read_be16(fp);

    printf("MIDI Info: Formato %d, %d pistas, %d ticks por negra.\n", format, num_tracks, division);

    typedef struct { long start; long end; } TrackInfo;
    TrackInfo* track_info = (TrackInfo*)malloc(sizeof(TrackInfo) * num_tracks);
    
    for (int i = 0; i < num_tracks; i++) {
        fread(buffer, 1, 4, fp);
        uint32_t track_len = read_be32(fp);
        track_info[i].start = ftell(fp);
        track_info[i].end = track_info[i].start + track_len;
        fseek(fp, track_info[i].end, SEEK_SET);
    }
    
    MidiEvent* all_events = (MidiEvent*)malloc(sizeof(MidiEvent) * 32768);
    int total_events = 0;
    
    for (int i = 0; i < num_tracks; i++) {
        int track_events = read_track_events(fp, track_info[i].start, track_info[i].end,
                                             &all_events[total_events], 32768 - total_events, i);
        total_events += track_events;
    }
    printf("Total de eventos leídos: %d\n", total_events);
    
    qsort(all_events, total_events, sizeof(MidiEvent), compare_events); // Corregido: qsort_events -> compare_events
    
    MidiData* data = (MidiData*)malloc(sizeof(MidiData));
    data->notes = (MidiNote*)malloc(sizeof(MidiNote) * 16384);
    data->note_count = 0;
    
    double us_per_tick = 500000.0 / division;
    MidiNote open_notes[16][128];
    memset(open_notes, 0, sizeof(open_notes));
    
    // --- INICIO DEL CAMBIO ---
    // Array para registrar si ya hemos impreso el instrumento de un canal
    int instrument_printed[16] = {0}; 
    printf("\n--- Instrumentos Utilizados ---\n");
    // --- FIN DEL CAMBIO ---

    for (int i = 0; i < total_events; i++) {
        MidiEvent* event = &all_events[i];
        double current_time_ms = (event->tick * us_per_tick) / 1000.0;
        
        if (event->type == 0xFF && event->data1 == 0x51) {
            us_per_tick = (double)event->tempo / division;
        }
        // --- INICIO DEL CAMBIO ---
        else if (event->type == 0xC0) { // Si es un evento de Cambio de Programa
            int channel = event->channel;
            if (!instrument_printed[channel]) {
                int program_num = event->data1;
                printf("  Canal %-2d: %s (#%d)\n", channel, get_gm_instrument_name(program_num), program_num);
                instrument_printed[channel] = 1; // Marcar como impreso
            }
        }
        // --- FIN DEL CAMBIO ---
        else if (event->type == 0x90 && event->data2 > 0) { // Note On
            open_notes[event->channel][event->data1].pitch = event->data1;
            open_notes[event->channel][event->data1].start_time_ms = (uint32_t)current_time_ms;
        }
        else if ((event->type == 0x80) || (event->type == 0x90 && event->data2 == 0)) { // Note Off
            if (data->note_count < 16384) {
                MidiNote* n = &data->notes[data->note_count++];
                n->pitch = event->data1;
                n->start_time_ms = open_notes[event->channel][event->data1].start_time_ms;
                n->end_time_ms = (uint32_t)current_time_ms;
            }
        }
    }
    
    printf("-----------------------------\n");
    free(all_events);
    free(track_info);
    fclose(fp);
    
    printf("Lectura finalizada. Total de notas: %d\n", data->note_count);
    return data;
}

// Funciones auxiliares para leer números
uint32_t read_be32(FILE* fp) { uint8_t b[4]; fread(b, 1, 4, fp); return (b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3]; }
uint16_t read_be16(FILE* fp) { uint8_t b[2]; fread(b, 1, 2, fp); return (b[0] << 8) | b[1]; }
uint32_t read_var_len(FILE* fp) { uint32_t val = 0; uint8_t c; do { c = fgetc(fp); val = (val << 7) | (c & 0x7F); } while (c & 0x80); return val; }

// Conversión de nota MIDI a frecuencia
double midi_pitch_to_frequency(int pitch) { return 440.0 * pow(2.0, (pitch - 69.0) / 12.0); }

// Callback de audio del sintetizador
void audio_callback(void* userdata, Uint8* stream, int len) {
    PolySynthData* synth = (PolySynthData*)userdata;
    float* fstream = (float*)stream;
    int num_samples = len / sizeof(float);
    for (int i = 0; i < num_samples; i++) {
        float current_sample = 0.0f;
        for (int v = 0; v < MAX_VOICES; v++) {
            if (synth->voices[v].is_active) {
                current_sample += (float)(VOICE_AMPLITUDE * sin(synth->voices[v].phase));
                synth->voices[v].phase += 2.0 * PI * synth->voices[v].frequency / SAMPLE_RATE;
                if (synth->voices[v].phase >= 2.0 * PI) synth->voices[v].phase -= 2.0 * PI;
            }
        }
        fstream[i] = current_sample;
    }
}

// Función main, el secuenciador
int main(int argc, char* argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Uso: %s <archivo.mid>\n", argv[0]);
        return 1;
    }

    MidiData* midi_data = load_midi_file(argv[1]);
    if (!midi_data || midi_data->note_count == 0) {
        fprintf(stderr, "No se pudieron cargar notas del archivo MIDI.\n");
        return 1;
    }

    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    SDL_Window* window = SDL_CreateWindow("Reproductor MIDI Robusto", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 640, 480, SDL_WINDOW_SHOWN);
    
    PolySynthData synth_data;
    memset(&synth_data, 0, sizeof(PolySynthData));

    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = SAMPLE_RATE; want.format = AUDIO_F32SYS; want.channels = 1;
    want.samples = 2048; want.callback = audio_callback; want.userdata = &synth_data;

    SDL_AudioDeviceID device = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (device == 0) { return 1; }

    printf("\nComenzando la reproducción...\n");
    SDL_PauseAudioDevice(device, 0);

    int running = 1;
    SDL_Event event;
    uint32_t start_time_ms = SDL_GetTicks();
    int next_note_to_play = 0;
    int active_playback_voices = 0;

    while (running) {
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT || (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_q)) {
                running = 0;
            }
        }

        uint32_t playback_time_ms = SDL_GetTicks() - start_time_ms;

        // Encender notas
        while (next_note_to_play < midi_data->note_count && playback_time_ms >= midi_data->notes[next_note_to_play].start_time_ms) {
            MidiNote* note = &midi_data->notes[next_note_to_play];
            
            SDL_LockAudioDevice(device);
            for (int i = 0; i < MAX_VOICES; i++) {
                if (!synth_data.voices[i].is_active) {
                    synth_data.voices[i].frequency = midi_pitch_to_frequency(note->pitch);
                    synth_data.voices[i].phase = 0.0;
                    synth_data.voices[i].is_active = 1;
                    synth_data.voices[i].note_id = next_note_to_play;
                    active_playback_voices++;
                    break;
                }
            }
            SDL_UnlockAudioDevice(device);
            next_note_to_play++;
        }

        // Apagar notas
        SDL_LockAudioDevice(device);
        for (int i = 0; i < MAX_VOICES; i++) {
            if (synth_data.voices[i].is_active) {
                MidiNote* note = &midi_data->notes[synth_data.voices[i].note_id];
                if (playback_time_ms >= note->end_time_ms) {
                    synth_data.voices[i].is_active = 0;
                    active_playback_voices--;
                }
            }
        }
        SDL_UnlockAudioDevice(device);
        
        // Terminar si todas las notas han sido iniciadas y todas han sido apagadas
        if (next_note_to_play >= midi_data->note_count && active_playback_voices <= 0) {
            printf("Reproducción finalizada.\n");
            SDL_Delay(500); // Pequeña pausa antes de salir
            running = 0;
        }

        SDL_Delay(1);
    }

    // Limpieza
    SDL_CloseAudioDevice(device);
    SDL_DestroyWindow(window);
    SDL_Quit();
    free(midi_data->notes);
    free(midi_data);

    return 0;
}