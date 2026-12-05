# Offline IANA timezones

`water_timezone_offset(iana, unix_seconds, &offset_seconds)` returns the offset
east of UTC in seconds. Add it to UTC before converting the value to calendar
fields. The API accepts exact, case-sensitive IANA names and legacy aliases.
It returns false for unknown names, null arguments, and UTC timestamps outside
2000-01-01 00:00:00 inclusive to 2100-01-01 00:00:00 exclusive; failure leaves
the output unchanged. It does not mutate the C runtime `TZ` setting or allocate
memory, and is safe for concurrent callers.

The checked-in data contains all 598 names from Python tzdata **2026.6**, which
packages IANA **2026f**. This includes zones returned by Open-Meteo and GeoNames,
UTC aliases, historical changes, fractional offsets, and non-hour DST changes.
Future results follow that release's published rules, not predictions of future
legislation. Regenerate when updating the pinned tzdata release.

## Reproduce

Python 3.9+ with standard-library `zoneinfo` is sufficient. No package installation
or host timezone database is used. The generator downloads the pinned wheel into
the OS temporary directory and verifies its SHA-256 before reading it. Use
`--wheel PATH` to supply the exact wheel for completely offline regeneration.

```powershell
C:/dev/esp-mosaico-sdk/iris-host/Scripts/python.exe tools/timezones/generate.py
C:/dev/esp-mosaico-sdk/iris-host/Scripts/python.exe tools/timezones/generate.py --check
powershell -ExecutionPolicy Bypass -File tools/timezones/check-timezones.ps1
```

Run from the app directory. `check-timezones.ps1 -NativeOnly` requires only GCC;
the default additionally compares every zone for the first day of every month
of every supported year against Python's pinned ZoneInfo data (717,600 cases).
The native C tests cover exact US DST transition seconds, fractional DST,
legacy aliases, UTC, negative timestamps, supported date boundaries, and invalid
arguments. The runner writes only ignored `.codex-runs/timezone-tests` outputs.

The generator reads each TZif file with `ZoneInfo.from_file`, scans at one-day
intervals, and binary searches changed offsets to the exact UTC second. Explicit
TZif transitions are extra scan boundaries, so short historical changes cannot
be missed between daily samples. The recurring POSIX footer rules in this pinned
release have their two annual changes more than one day apart. The footer is
expanded through 2099 by ZoneInfo, avoiding the 2038 limit of 32-bit `time_t`.
All runtime timestamps use explicit 64-bit integers.

Complete identical offset histories share a table. Transition timestamps are
32-bit unsigned seconds since 2000, and offsets share an 8-bit index into signed
32-bit values. The generated data uses approximately 81 KB of ROM on 32-bit
targets, with 193 distinct tables and 13,089 transitions. Runtime lookup is a
binary search over names and then a binary search over a zone's transitions.

## Source and license

- [IANA timezone database](https://www.iana.org/time-zones), release 2026f.
- [Python tzdata 2026.6](https://pypi.org/project/tzdata/2026.6/).
- [Pinned wheel](https://files.pythonhosted.org/packages/0a/66/9a06c2227fedfd4919f0eaaa8b94377d9730882a7e4f95823c9a331ab5e1/tzdata-2026.6-py2.py3-none-any.whl).
- SHA-256: `0a10eec6e13ef16b627fabed9a5f2ba61a62b1c67f327305f4e7e412a70b4aec`.

The IANA timezone data is public domain. Python tzdata packaging uses Apache 2.0.
The wheel's original notices are retained in [LICENSE-tzdata.txt](LICENSE-tzdata.txt)
and [LICENSE-APACHE.txt](LICENSE-APACHE.txt), copied by the generator. The generated
include identifies its exact source release and hash.
