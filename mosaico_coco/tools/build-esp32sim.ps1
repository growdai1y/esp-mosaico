$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    $root = (Get-Location).Path
    $build = Join-Path $root 'build/esp32sim-firmware'
    $engine = Join-Path $root 'build/esp32sim'
    $images = Join-Path $root 'build/sim'
    New-Item -ItemType Directory -Force $build, $engine, $images | Out-Null

    $sdkconfig = Join-Path $build 'sdkconfig'
    idf.py -B $build "-DSDKCONFIG=$sdkconfig" '-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.sim.defaults' build
    if ($LASTEXITCODE -ne 0) { throw 'Simulator firmware build failed.' }

    Copy-Item (Join-Path $build 'mosaico_coco.bin'), (Join-Path $build 'bootloader/bootloader.bin'),
        (Join-Path $build 'partition_table/partition-table.bin') -Destination $images
    $wasm = Join-Path $engine 'esp32sim.wasm'
    if (!(Test-Path -LiteralPath $wasm)) {
        Invoke-WebRequest 'https://mikroverk.github.io/esp32sim/wasm/esp32sim.wasm' -OutFile $wasm
    }

    Add-Type -AssemblyName System.Speech
    $speech = [System.Speech.Synthesis.SpeechSynthesizer]::new()
    try {
        $english = $speech.GetInstalledVoices() |
            Where-Object { $_.Enabled -and $_.VoiceInfo.Culture.TwoLetterISOLanguageName -eq 'en' } |
            Select-Object -First 1
        if ($english) {
            $speech.SelectVoice($english.VoiceInfo.Name)
            $format = [System.Speech.AudioFormat.SpeechAudioFormatInfo]::new(
                24000, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen,
                [System.Speech.AudioFormat.AudioChannel]::Mono)
            $speech.SetOutputToWaveFile((Join-Path $root 'build/context-first.wav'), $format)
            $speech.Speak('My dog is named Maple, like the tree. Reply only with okay.')
            $speech.SetOutputToWaveFile((Join-Path $root 'build/context-second.wav'), $format)
            $speech.Speak('What is my dog named?')
        }
    } finally {
        $speech.Dispose()
    }
} finally {
    Pop-Location
}
