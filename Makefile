# Builds build/rudolph.nes and the web version in dist/.
ROM = build/rudolph.nes

all: $(ROM) dist/index.html

SCENE_FILES = $(wildcard scenes/*.txt assets/portraits/*.txt) assets/font.txt
OBJECTS = build/crt0.o build/nes.o build/scene.o build/main.o

build/assets.h: assets/tiles.txt levels/level1.txt tools/build-assets.mjs tools/art.mjs
	node tools/build-assets.mjs

# Also writes scene_ids.h and chr.bin, and includes the game's tiles.
build/scenes.h: build/assets.h $(SCENE_FILES) scenes tools/build-scenes.mjs
	node tools/build-scenes.mjs

build/%.o: src/%.c src/nes.h src/scene.h src/tuning.h build/assets.h build/scenes.h
	cc65 -t nes -Oirs -g -o build/$*.s $<
	ca65 -g -o $@ build/$*.s

build/crt0.o: src/crt0.s build/scenes.h
	ca65 -g -o $@ src/crt0.s

$(ROM): nes.cfg $(OBJECTS)
	ld65 -C nes.cfg -o $@ -Ln build/labels.txt -m build/map.txt $(OBJECTS) nes.lib

dist/index.html: $(ROM) web/index.html web/player.js tools/build-web.mjs node_modules
	node tools/build-web.mjs

node_modules: package.json
	npm install --no-fund --no-audit
	@touch node_modules

clean:
	rm -rf build dist

.PHONY: all clean
