# LodePNG

LodePNG version 20261102, by Lode Vandevenne.

Upstream: https://github.com/lvandeve/lodepng

`lodepng.c` is the upstream C-compatible `lodepng.cpp` renamed as directed by its source header. The license notice is included at the top of both source files. The application builds the decoder only, with disk I/O and ancillary metadata disabled and a 1MiB allocation limit. Map inputs are additionally limited to 256×256 PNG tiles and 256KiB compressed data.
