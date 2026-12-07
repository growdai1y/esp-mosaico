"""Offline Korean synthesis through the installed Windows System.Speech voice."""
import asyncio
import base64
import json
import os
from pathlib import Path
import subprocess
import tempfile
import wave

from .codex_runner import ProviderError
from .protocol import MAX_OUTPUT


def read_pcm_wav(path):
    if not path.is_file() or path.stat().st_size > MAX_OUTPUT + 4096:
        raise ProviderError("INVALID_LOCAL_TTS_AUDIO")
    try:
        with wave.open(str(path), "rb") as stream:
            if (stream.getframerate(), stream.getnchannels(), stream.getsampwidth(), stream.getcomptype()) != (24000, 1, 2, "NONE"):
                raise ProviderError("INVALID_LOCAL_TTS_FORMAT")
            expected_bytes = stream.getnframes() * 2
            pcm = stream.readframes(MAX_OUTPUT // 2 + 1)
    except (wave.Error, EOFError):
        raise ProviderError("INVALID_LOCAL_TTS_AUDIO") from None
    if not pcm or len(pcm) > MAX_OUTPUT or len(pcm) % 2 or len(pcm) != expected_bytes:
        raise ProviderError("INVALID_LOCAL_TTS_AUDIO")
    return pcm

# This program is constant. Text, paths and voice names are JSON stdin data only.
SCRIPT = r"""
$ErrorActionPreference = 'Stop'
[Console]::InputEncoding = New-Object System.Text.UTF8Encoding($false)
$request = [Console]::In.ReadToEnd() | ConvertFrom-Json
Add-Type -AssemblyName System.Speech
$synth = New-Object System.Speech.Synthesis.SpeechSynthesizer
try {
    $voice = $synth.GetInstalledVoices() | Where-Object {
        $_.Enabled -and $_.VoiceInfo.Name -eq $request.voice -and $_.VoiceInfo.Culture.Name -eq 'ko-KR'
    } | Select-Object -First 1
    if (-not $voice) { throw 'Requested Korean voice is unavailable' }
    $synth.SelectVoice($voice.VoiceInfo.Name)
    if ($request.output) {
        $format = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(
            24000, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen,
            [System.Speech.AudioFormat.AudioChannel]::Mono)
        $synth.SetOutputToWaveFile([string]$request.output, $format)
        $synth.Speak([string]$request.text)
    }
} finally { $synth.Dispose() }
"""


class WindowsTTS:
    def __init__(self, voice="Microsoft Heami Desktop", timeout=45):
        self.voice, self.timeout = voice, timeout

    async def _run(self, text=None, output=None):
        if os.name != "nt":
            raise ProviderError("LOCAL_TTS_REQUIRES_WINDOWS")
        command = base64.b64encode(SCRIPT.encode("utf-16-le")).decode("ascii")
        executable = Path(os.environ.get("SystemRoot", "C:/Windows")) / "System32/WindowsPowerShell/v1.0/powershell.exe"
        process = await asyncio.create_subprocess_exec(str(executable), "-NoProfile", "-NonInteractive",
            "-EncodedCommand", command, stdin=asyncio.subprocess.PIPE,
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            creationflags=subprocess.CREATE_NO_WINDOW)
        try:
            payload = json.dumps({"voice": self.voice, "text": text, "output": output}, ensure_ascii=False).encode("utf-8")
            await asyncio.wait_for(process.communicate(payload), self.timeout)
            if process.returncode != 0:
                raise ProviderError("LOCAL_TTS_FAILED")
        except TimeoutError:
            raise ProviderError("LOCAL_TTS_TIMEOUT") from None
        finally:
            if process.returncode is None:
                process.kill()
                await process.wait()

    async def preflight(self):
        await self._run()

    async def synthesize(self, text):
        if not isinstance(text, str) or not text.strip() or len(text) > 2000:
            raise ProviderError("INVALID_TTS_TEXT")
        with tempfile.TemporaryDirectory(prefix="mosaico-tts-") as directory:
            path = Path(directory) / "response.wav"
            await self._run(text, str(path))
            return read_pcm_wav(path)
