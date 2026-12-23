KEYSYMS_PATH = /usr/include/xkbcommon/xkbcommon-keysyms.h
SCAN_CODES_PATH = /usr/include/linux/input-event-codes.h
WAYLAND_PATH = /usr/share/wayland
WAYLAND_PROTOCOLS_PATH = /usr/share/wayland-protocols
WAYLAND_PROTOKOLS_JSON = generated/wayland.json generated/xdg-shell.json generated/zwp-linux-dmabuf-v1.json
GENERATED = generated/wayland_protocols.effekt generated/scan_codes.effekt generated/keysyms.effekt

out/main: out/libbackend.a $(GENERATED) $(shell find src -type f -iname '*.effekt')
	effekt src/main.effekt --backend llvm --build --clang-flags=-Wl,-rpath,out/ --clang-flags=-L./out --clang-flags=-lbackend

all: out/main

test: all
	out/main

generated:
	mkdir -p $@

generated/wayland.json: $(WAYLAND_PATH)/wayland.xml | generated
	yq eval $< -o json > $@

generated/xdg-shell.json: $(WAYLAND_PROTOCOLS_PATH)/stable/xdg-shell/xdg-shell.xml | generated
	yq eval $< -o json > $@

generated/zwp-linux-dmabuf-v1.json: $(WAYLAND_PROTOCOLS_PATH)/stable/linux-dmabuf/linux-dmabuf-v1.xml | generated
	yq eval $< -o json > $@

out/wayland_scanner: src/wayland_scanner.effekt
	effekt --backend llvm -n --build $<

generated/wayland_protocols.effekt: out/wayland_scanner $(WAYLAND_PROTOKOLS_JSON) | generated
	out/wayland_scanner $@ $(WAYLAND_PROTOKOLS_JSON)

out/scan_code_scanner: src/scan_code_scanner.effekt
	effekt --backend llvm -n --build $<

generated/scan_codes.effekt: out/scan_code_scanner | generated
	out/scan_code_scanner $@ $(SCAN_CODES_PATH)

out/xkb_common_keysyms_scanner: src/xkb_common_keysyms_scanner.effekt
	effekt --backend llvm -n --build $<

generated/keysyms.effekt: out/xkb_common_keysyms_scanner | generated
	out/xkb_common_keysyms_scanner $@ $(KEYSYMS_PATH)

out/wayland:
	mkdir -p $@

out/wayland/backend.o: src/wayland/backend.c | out/wayland
	clang -c -o $@ $^

out/libbackend.a: out/wayland/backend.o
	ar r $@ $^

clean:
	rm -rf generated out
