param([string]$Compiler = 'C:/dev/esp-mosaico-sdk/w64devkit/bin/gcc.exe', [switch]$Live)
$ErrorActionPreference = 'Stop'
$appRoot = (Resolve-Path "$PSScriptRoot/../..").Path
$outDir = "$appRoot/.codex-runs/places-tests"
New-Item -ItemType Directory -Force $outDir | Out-Null
$testExe = "$outDir/places-check-$([guid]::NewGuid().ToString('N')).exe"
& $Compiler -std=c11 -Wall -Wextra -Werror -O2 -I "$appRoot/main" -I "$appRoot/components/app_water/include" "$PSScriptRoot/places_check.c" "$appRoot/main/water_places_parse.c" "$appRoot/components/app_water/water_timezone.c" -lm -o $testExe
if ($LASTEXITCODE -ne 0) { throw 'Places compilation failed' }
$fixtures = @()
if ($Live) {
    foreach ($q in @('서울시','화성시','뉴욕','Seoul','Hwaseong','New York','도쿄','런던','파리','시드니')) {
        $p = "$outDir/fixture-$($fixtures.Count).json"
        $queryPath = "$outDir/query.txt"
        [IO.File]::WriteAllText($queryPath, $q, (New-Object Text.UTF8Encoding($false)))
        $url = & $testExe --urlfile $queryPath
        if ($LASTEXITCODE -ne 0) { throw "URL generation failed: $q" }
        Invoke-WebRequest $url -OutFile $p
        $fixtures += $p
    }
}
& $testExe @fixtures
if ($LASTEXITCODE -ne 0) { throw 'Places tests failed' }
Remove-Item -LiteralPath $testExe
