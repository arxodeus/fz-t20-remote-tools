#!/bin/sh

set -e
if [ "$#" -gt 1 ]; then
    echo "Usage: $0 [capture.sub]" >&2
    exit 2
fi
if [ "$#" -eq 1 ]; then
    exec 3< "$1"
    capture_given=1
else
    capture_given=0
fi
cd "$(dirname "$0")/.."
# Without an argument, decode the bundled synthetic fixture.
if [ "$capture_given" -eq 0 ]; then
    exec 3< test/fixtures/sample_raw.sub
fi

# Only the FAP sources are scanned.
banned='qsort|strtok_r|strtok|system|popen|exec|fork'
if grep -nE "\b($banned)\s*\(" t20_remote_tools_app.c t20_remote_tools_radio.c \
     t20_remote_tools_storage.c t20_remote_tools_core.c; then
    echo "ERROR: banned libc symbol used in FAP sources (APPCHK would fail)" >&2
    exit 1
fi

dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
CFLAGS="-Wall -Wextra -Werror -std=c11"
"${CC:-cc}" $CFLAGS -I. test/test_core.c t20_remote_tools_core.c -o "$dir/core"
"$dir/core"
"${CC:-cc}" $CFLAGS -I. -Itest/stubs test/test_radio.c t20_remote_tools_radio.c \
    t20_remote_tools_core.c -o "$dir/radio"
"$dir/radio"
"${CC:-cc}" $CFLAGS -I. -Itest/stubs test/test_storage.c t20_remote_tools_storage.c \
    t20_remote_tools_core.c -o "$dir/storage"
"$dir/storage" "$dir" "$PWD"
"${CC:-cc}" $CFLAGS -Iupstream -Itest/upstream_stubs/protocols test/test_upstream.c \
    upstream/tele_radio_t20.c -o "$dir/upstream"
"$dir/upstream" test/fixtures/sample_raw.sub
"${CC:-cc}" $CFLAGS -I. test/test_capture.c t20_remote_tools_core.c -o "$dir/capture"
if [ "$capture_given" -eq 0 ]; then
    "$dir/capture" 000000005A3C9104 3 <&3
else
    "$dir/capture" <&3
fi
