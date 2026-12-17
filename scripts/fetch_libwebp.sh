#!/bin/sh
# Fetches the libwebp decoder (BSD-3-Clause) at a pinned tag into lib/libwebp.
set -eu
cd "$(dirname "$0")/.."
tag=v1.6.0
dir=lib/libwebp
if [ ! -d "$dir" ]; then
  git clone --depth 1 --branch "$tag" https://github.com/webmproject/libwebp "$dir"
fi
cat > "$dir/library.json" <<'JSON'
{
  "name": "libwebp",
  "version": "1.6.0",
  "build": {
    "srcDir": ".",
    "includeDir": "src",
    "srcFilter": ["-<*>", "+<src/dec/>", "+<src/dsp/>", "+<src/utils/>"],
    "flags": ["-I."]
  }
}
JSON
echo "libwebp $tag ready in $dir"
