#!/bin/bash
# Regenerates the tutorial's images (docs/tutorial/images/*.png) from its programs.
#
#   docs/tutorial/make_screenshots.sh [BUILD_DIR [NN ...]]   (default: build, every chapter; needs Python 3 with
#                                                            Pillow)
#
# Each chapter lists its images in docs/tutorial/screenshots/NN.sh, one line each:
#   shot TARGET IMAGE "INPUT SCRIPT" [X Y W H]
# TARGET is the program (tutorial_NN_name), IMAGE the file name without .png, the input script is played first
# (examples/common/example_app.hh describes it: "click 100 50; type hello; wait 3"), and X Y W H crop the image.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../.." && pwd)"
build="${1:-$root/build}"
shift || true
chapters=("$@")
out="$here/images"
tmp="$(mktemp -d)"
trap 'rm -rf "${tmp:?}"' EXIT
mkdir -p "$out"

shot() {
    local target="$1" image="$2" input="${3:-}"
    shift 3 || shift $#
    local crop="${*:-}"
    SDL_VIDEO_DRIVER=offscreen NKX_EXAMPLE_INPUT="$input" NKX_EXAMPLE_SCREENSHOT="$tmp/$image.bmp" \
        timeout 30 "$build/bin/$target" > /dev/null 2>&1 || true
    if [ ! -f "$tmp/$image.bmp" ]; then
        echo "no screenshot from $target for $image" >&2
        return 1
    fi
    python3 - "$tmp/$image.bmp" "$out/$image.png" $crop <<'PY'
import sys
from PIL import Image
image = Image.open(sys.argv[1]).convert("RGB")
if len(sys.argv) == 7:
    x, y, w, h = map(int, sys.argv[3:7])
    image = image.crop((x, y, x + w, y + h))
image.save(sys.argv[2], optimize=True)
PY
    echo "$image.png"
}

for list in "$here"/screenshots/[0-9][0-9].sh; do
    chapter="$(basename "$list" .sh)"
    if [ ${#chapters[@]} -gt 0 ] && [[ ! " ${chapters[*]} " == *" $chapter "* ]]; then
        continue
    fi
    # shellcheck source=/dev/null
    source "$list"
done
