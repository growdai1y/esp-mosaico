# Korean global city aliases

`main/water_places_aliases.h` translates Korean city searches to GeoNames ASCII
city names accepted by Open-Meteo. It contains 11,174 aliases derived from 6,160
cities in 244 countries/territories. It is a search aid, not an offline geocoder;
the live service still supplies selectable results and coordinates.

Regenerate or verify the header without network access:

```powershell
python tools/cities/generate.py
python tools/cities/generate.py --check
```

The bundled `geonames-ko.json` is a reduced snapshot of the Korean alternate
names, IDs, ASCII city names, country codes and country names in GeoNames'
`cities15000.zip` and `countryInfo.txt`, retrieved on 2026-12-05. This city dump
includes cities above 15,000 population and capitals; it also contains other
populated places. Coverage follows available Korean alternate names and is not
complete. `sources.json` records original URLs, downloaded SHA-256 hashes and
the bundled snapshot hash. Regeneration uses the checked snapshot, so upstream
daily changes do not silently alter the output. The original ZIP is not needed.

To update the source snapshot intentionally, download those two source files,
extract the city dump as UTF-8 tab-separated rows, and retain rows whose
alternate-name field has a Hangul syllable. Each snapshot city entry is
`[geonameid, asciiname, country_code, sorted_unique_korean_alternate_names]`;
entries are sorted by numeric ID. The countries object maps countryInfo's ISO
code column to its country-name column. Update the hashes and retrieval date,
regenerate, inspect the diff, and run the checks above.

Aliases remove whitespace and also accept the optional city suffix `시`.
Only Korean cities have a trailing `시` removed; overseas names such as Wuxi
(`우시`) keep that syllable. Unambiguous names get a full-country qualifier,
such as `Paris,France`. Country-code qualifiers are not reliable: the live
service returned no results for `Paris,FR` during verification.

When the same Korean alias has the same English spelling in different
countries, the English query remains unqualified so the user can choose among
locations. Conflicting aliases with different English spellings are omitted
(71 generated spellings in this snapshot), rather than selecting an arbitrary
city. The explicit exception `화성` uses `Hwas`, a shared prefix that returns
both South Korea's Hwaseong-si and North Korea's Hwasong. The administrative
form `화성시` uses `Hwaseong-si,South Korea`.

Live checks on 2026-12-05 returned the expected city first for:

| Query | GeoNames ID |
| --- | --- |
| New York City,United States | 5128581 |
| Paris,France | 2988507 |
| Seoul,South Korea | 1835848 |
| Hwaseong-si,South Korea | 1843847 |
| Tokyo,Japan | 1850147 |
| London,United Kingdom | 2643743 |
| Sydney,Australia | 2147714 |

## Attribution and license

City and alternate-name data are derived from
[GeoNames](https://www.geonames.org/), licensed under
[Creative Commons Attribution 4.0](https://creativecommons.org/licenses/by/4.0/).
The data were reduced and normalized as described above. GeoNames supplies
the data as-is without a warranty of accuracy, timeliness or completeness.

Sources: [GeoNames dump documentation](https://download.geonames.org/export/dump/readme.txt),
[city ZIP](https://download.geonames.org/export/dump/cities15000.zip),
[country info](https://download.geonames.org/export/dump/countryInfo.txt), and
[Open-Meteo search matching documentation](https://open-meteo.com/en/docs/geocoding-api).
