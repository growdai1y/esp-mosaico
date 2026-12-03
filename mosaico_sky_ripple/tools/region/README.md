# Location assets

The on-device map uses the [StatGarten maps archive](https://github.com/statgarten/maps),
derived from Statistics Korea SGIS district boundaries for 2020. The coordinates are
reprojected from EPSG:5179 into WGS84, simplified to about 0.00135 degrees and
quantized to 0.001 degrees. Small offshore polygons are omitted. The simplified
boundaries support weather selection and display.

Text masks are derived from [Noto Sans KR](https://github.com/google/fonts/tree/main/ofl/notosanskr).
Use the variable font file. The input renderer contains all 11,172 precomposed modern Hangul syllables.

Run the asset generator with Python 3.12 and the Pillow, pyproj and Shapely packages.
Pass the StatGarten repository ZIP and the Noto Sans KR variable font file.

```sh
python tools/region/generate.py statgarten.zip NotoSansKR.ttf
```
