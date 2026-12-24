# Builds build/rudolph.nes and the web version in dist/.
ROM = build/rudolph.nes

all: $(ROM) dist/index.html

build/assets.h: assets/tiles.txt levels/level1.txt tools/build-assets.mjs
	node tools/build-assets.mjs

build/main.o: src/main.c src/tuning.h build/assets.h
	cc65 -t nes -Oirs -g -o build/main.s src/main.c
	ca65 -g -o $@ build/main.s

build/crt0.o: src/crt0.s build/assets.h
	ca65 -g -o $@ src/crt0.s

$(ROM): nes.cfg build/crt0.o build/main.o
	ld65 -C nes.cfg -o $@ -Ln build/labels.txt -m build/map.txt build/crt0.o build/main.o nes.lib

dist/index.html: $(ROM) web/index.html web/player.js tools/build-web.mjs node_modules
	node tools/build-web.mjs

node_modules: package.json
	npm install --no-fund --no-audit
	@touch node_modules

clean:
	rm -rf build dist

.PHONY: all clean
