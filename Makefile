CC      ?= gcc
CFLAGS  ?= -O2 -std=gnu11
LDLIBS  := -lm

all: encoder decoder

encoder: src/encoder.c
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

decoder: src/decoder.c
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

demo: all
	bash scripts/run_demo.sh data/astronaut.bmp

clean:
	rm -rf encoder decoder encoder.exe decoder.exe out

.PHONY: all demo clean
