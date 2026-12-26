# make            builds build/gs105e-unifi.bin, an update image for the bootloader's page
# make emulate    runs it in the emulator (emulator/setup.sh first), on http://127.0.0.1:8080
# make test       runs tests/emulator.py
ROOT := ..
SDCC ?= $(ROOT)/toolchain/bin/sdcc
AS := $(dir $(SDCC))sdas8051
B ?= build
VERSION ?= $(shell git describe --always --dirty 2>/dev/null || echo dev)

# hw.c, start.asm, the rest of COMMON and the compiler's library go to common code, 0x1000 to 0x3ffd. The rest goes to flash bank 3
# behind the image header that sits at 0x5000.
COMMON := main hw gcm text client
BANKED := switch net guard http settings inform network neighbors dns
# --nogcse: with it on, SDCC 4.6.0 takes a parameter's old value after a loop that changed it (docs/compiler.md)
FLAGS := -mmcs51 --nogcse --model-large --std-c23 --opt-code-size --Werror -DVERSION='"$(VERSION)"' $(EXTRA)
HEADERS := $(wildcard src/*.h)

all: $(B)/gs105e-unifi.bin

$(B):
	mkdir -p $@

$(COMMON:%=$(B)/%.rel): $(B)/%.rel: src/%.c $(HEADERS) Makefile | $(B)
	$(SDCC) $(FLAGS) -c $< -o $@

$(BANKED:%=$(B)/%.rel): $(B)/%.rel: src/%.c $(HEADERS) Makefile | $(B)
	$(SDCC) $(FLAGS) --codeseg BANK3 --constseg BANK3 -c $< -o $@

$(B)/start.rel: src/start.asm | $(B)
	$(AS) -plosgff -o $@ $<

$(B)/firmware.ihx: $(COMMON:%=$(B)/%.rel) $(B)/start.rel $(BANKED:%=$(B)/%.rel)
	$(SDCC) $(FLAGS) --code-loc 0x1000 --xram-loc 0x0001 --xram-size 0xBFFF -Wl-bBANK3=0x5014 -o $@ $^

$(B)/gs105e-unifi.bin: $(B)/firmware.ihx $(ROOT)/tools/image.py
	python3 $(ROOT)/tools/image.py build $< $@

emulate: $(B)/gs105e-unifi.bin
	python3 $(ROOT)/tools/image.py flash $< $(ROOT)/vendor/fullflash.bin $(B)/flash.bin --mac 02:00:00:00:01:05
	cat $(B)/flash.bin $(B)/flash.bin > $(B)/flash2.bin   # see tests/emulator.py
	$(ROOT)/.cache/rtl51-gs105e boot $(B)/flash2.bin

clean:
	rm -rf $(B)

test: $(B)/gs105e-unifi.bin
	python3 $(ROOT)/tests/crypto.py
	python3 $(ROOT)/tests/emulator.py
	python3 $(ROOT)/tests/unifi.py

.PHONY: all clean emulate test
