CC ?= gcc
WINCC ?= x86_64-w64-mingw32-gcc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation

.PHONY: all linux windows deb run app package icon installer verify clean

all: linux windows

linux:
	@mkdir -p dist
	./scripts/build_app.sh linux

windows:
	@mkdir -p dist
	./scripts/build_app.sh windows

deb: linux
	./scripts/package_app.sh

icon:
	./scripts/make_icon.sh

app:
	./scripts/build_app.sh

package:
	./scripts/package_app.sh

installer: windows
	./scripts/build_installer.sh

run: linux
	./dist/diskdive

verify: linux
	./dist/diskdive --verify .

clean:
	rm -rf dist Packaging/Icon/diskdive.png Packaging/Icon/make_icon_bin
