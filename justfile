build:
    #!/usr/bin/env bash
    set -euo pipefail
    meson setup --reconfigure build
    meson compile -C build

run *ARGS: build
    ./build/wayclick {{ARGS}}
