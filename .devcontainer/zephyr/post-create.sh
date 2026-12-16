#!/bin/bash

# Set up the west workspace in the named volume mounted on the parent of this
# repository, for the Retevis C62 (+csk6) unless WEST_GROUPS asks for the
# T-TWR Plus (+esp32). Run this again with the other group to switch: with both
# active, Zephyr picks up the ListenAI modules in the T-TWR Plus build too.

set -euo pipefail

WEST_GROUPS="${WEST_GROUPS:-+csk6}"

# The first fetch of the large repositories sometimes fails with "did not
# send all necessary objects"; trying again works.
retry() {
    local attempt
    for attempt in 1 2 3; do
        "$@" && return 0
        echo "Attempt ${attempt} of '$*' failed" >&2
        sleep 10
    done
    return 1
}

if [ ! -d ../.west ]; then
    west init --local --manifest-file west.yml
fi

west config manifest.group-filter -- "${WEST_GROUPS}"
retry west update --narrow --fetch-opt=--depth=1

# The meson targets set ZEPHYR_BASE for each board. For a bare west build,
# the C62 needs ListenAI's Zephyr fork; otherwise west finds zephyr itself.
if [[ "${WEST_GROUPS}" == *+csk6* ]]; then
    west config zephyr.base zephyr-listenai
else
    west config -d zephyr.base || true
fi
west config zephyr.base-prefer env

# Each Zephyr tree brings its own Python requirements
for zephyr in zephyr-listenai zephyr; do
    requirements="../${zephyr}/scripts/requirements-base.txt"
    if [ -f "${requirements}" ]; then
        retry uv pip install --python "${VENV}" -r "${requirements}"
    fi
done
