build:
    #!/usr/bin/env bash
    set -euo pipefail
    if [[ ! -f build/build.ninja ]]; then
        meson setup build
    fi
    meson compile -C build

run *ARGS: build
    ./build/wayclick {{ARGS}}
