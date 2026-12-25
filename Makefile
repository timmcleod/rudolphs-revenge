# Builds build/rudolph.nes and the web version in dist/.
ROM = build/rudolph.nes

all: $(ROM) dist/index.html

SCENE_FILES = $(wildcard scenes/*.txt assets/portraits/*.txt) assets/font.txt
OBJECTS = $(patsubst %,build/%.o,crt0 nes scene main level player health shots guards enemies bosses boss boss2 sound music music_data)

# Also writes assets_data.h, area_scenes.h, and tiles.chr.
build/assets.h: assets/tiles.txt songs levels $(wildcard levels/*.txt) tools/build-assets.mjs tools/art.mjs
	node tools/build-assets.mjs

# Also writes scene_ids.h and chr.bin, and includes the game's tiles.
build/scenes.h: build/assets.h $(SCENE_FILES) scenes tools/build-scenes.mjs
	node tools/build-scenes.mjs

# Also writes music_data.s.
build/songs.h: songs $(wildcard songs/*.txt) tools/build-music.mjs tools/art.mjs
	node tools/build-music.mjs

build/music_data.o: build/songs.h
	ca65 -g -o $@ build/music_data.s

build/music.o: src/music.s
	ca65 -g -o $@ src/music.s

build/%.o: src/%.c build/songs.h $(wildcard src/*.h) build/assets.h build/scenes.h
	cc65 -t nes -Oirs -g -o build/$*.s $<
	ca65 -g -o $@ build/$*.s

build/crt0.o: src/crt0.s build/scenes.h
	ca65 -g -o $@ src/crt0.s

$(ROM): nes.cfg $(OBJECTS)
	ld65 -C nes.cfg -o $@ -Ln build/labels.txt -m build/map.txt $(OBJECTS) nes.lib

dist/index.html: $(ROM) web/index.html web/player.js tools/build-web.mjs tools/icon.mjs node_modules
	node tools/build-web.mjs

node_modules: package.json
	npm install --no-fund --no-audit
	@touch node_modules

clean:
	rm -rf build dist

.PHONY: all clean
