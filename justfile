build:
    #!/usr/bin/env bash
    set -euo pipefail
    meson setup --reconfigure build
    meson compile -C build

install: build
    meson install -C build

run *ARGS: build
    ./build/wayclick {{ARGS}}
