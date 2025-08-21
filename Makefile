CC=gcc

.PHONY: clean
main:
	$(CC) sintetizador.c -o sintetizador $(shell pkg-config --cflags --libs sdl2) -lm
midi:
	$(CC) sintetizador_midi.c -o sintetizador_midi $(shell pkg-config --cflags --libs sdl2) -lm
tsf:
	$(CC) midi_tsf.c -o midi_tsf -I./lib $(shell pkg-config --cflags --libs sdl2) -lm
clean:
	rm -rf sintetizador sintetizador_midi