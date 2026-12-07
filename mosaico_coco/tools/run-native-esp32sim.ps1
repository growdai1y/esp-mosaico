$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    $root = (Get-Location).Path
    $area = Join-Path $root 'build/native-esp32sim'
    $images = Join-Path $area 'images'
    $source = Join-Path $area 'source'
    $exe = Join-Path $area 'target-main/release/esp32sim-s31.exe'
    $rom = 'C:/dev/esp-mosaico/tools/tools/esp-rom-elfs/20260528/esp32s31_rev0_rom.elf'
    if (Get-NetTCPConnection -State Listen -LocalPort 8789,8800 -ErrorAction SilentlyContinue) {
        throw 'The native simulator or gateway port is already occupied.'
    }
    $preview = Join-Path $source 'web/run.html'
    $html = [IO.File]::ReadAllText($preview)
    $square = $html.Replace("classList.toggle('round', m.name === 'mosaico');   // the Mosaico's AMOLED is round",
                            "classList.remove('round');   // Coco's Mosaico preview uses the square framebuffer")
    $hint = 'Mosaico Coco · 480 × 480 touchscreen'
    $square = $square.Replace('CO5300 480×480 over QSPI (GP‑SPI2), CST9220 touch: click or drag to touch', $hint)
    $square = $square.Replace('Coco: 아래 UART0 입력칸에 질문을 입력하세요. LCD는 펌웨어가 그릴 때 표시됩니다.', $hint)
    $bridge = Join-Path $PSScriptRoot 'coco-simulator-mic.js'
    $bridgeVersion = (Get-FileHash -LiteralPath $bridge).Hash.Substring(0, 12).ToLowerInvariant()
    $bridgeName = "coco-simulator-mic-$bridgeVersion.js"
    Copy-Item -LiteralPath $bridge -Destination (Join-Path $source "web/$bridgeName") -Force
    $square = $square -replace '<script src="coco-simulator-mic(?:-[0-9a-f]+)?\.js"></script>', ''
    $square = $square.Replace('<script src="touch-input.js"></script>', ('<script src="touch-input.js"></script><script src="' + $bridgeName + '"></script>'))
    if (!$square.Contains('window.cocoSimulatorMic.serial(m)')) {
        $square = $square.Replace("if (m.t === 'serial') { if", "if (m.t === 'serial') { window.cocoSimulatorMic.serial(m); if")
    }
    $square = $square.Replace('installTouchInput($(''#lcd''), linkSend,', 'installTouchInput($(''#lcd''), (data, timing) => window.cocoSimulatorMic.touch(data, timing, linkSend),')
    $square = $square -replace '(?m)^  if \(boardName === ''mosaico'' && window\.cocoSimulatorMic\.monitorsReply\(\)\) return;\r?\n', ''
    if ($square -ne $html) { [IO.File]::WriteAllText($preview, $square) }
    $env:ESP32SIM_MOSAICO_LCD_SPI3 = '1'
    $gateway = Start-Process -FilePath (Get-Command node).Source -ArgumentList '--env-file=.env',
        'tools/native-esp32sim-gateway.mjs' -WorkingDirectory $root -WindowStyle Hidden -PassThru `
        -RedirectStandardOutput "$area/gateway.out.log" -RedirectStandardError "$area/gateway.err.log"
    try {
        $simArgs = @('--board','mosaico','--boot','rom','--rom', $rom,
            '--bootloader', ('"' + "$images/bootloader.bin" + '"'),
            '--ptable', ('"' + "$images/partition-table.bin" + '"'),
            '--app', ('"' + "$images/mosaico_coco.bin" + '"'),
            '--wifi','ssid=MocoSim,chan=6,psk=moco-sim-wifi','--net','nat',
            '--web','8800','--web-dir', ('"' + "$source/web" + '"'))
        $options = @{
            FilePath = $exe; ArgumentList = $simArgs; WorkingDirectory = $root
            WindowStyle = 'Hidden'; RedirectStandardOutput = "$area/simulator.out.log"
            RedirectStandardError = "$area/simulator.err.log"
        }
        Start-Process @options
    } catch {
        $gateway | Stop-Process
        throw
    }
    Write-Output 'Native esp32sim controls: http://127.0.0.1:8800/run.html'
} finally {
    Pop-Location
}
