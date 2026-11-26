# get-ffmpeg.ps1 — puts ffmpeg.exe and ffprobe.exe (an LGPL build, BtbN/FFmpeg-Builds) in the ffmpeg folder next to
# kairophoto.exe. kairophoto needs them for videos (and gif, bmp, tiff); photos do without.
#   powershell -NoProfile -ExecutionPolicy Bypass -File get-ffmpeg.ps1
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$url = "https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-n8.1-latest-win64-lgpl-8.1.zip"
$tmp = Join-Path $env:TEMP ("kairophoto-ffmpeg-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Force $tmp | Out-Null
try {
  Write-Host "downloading $url"
  Invoke-WebRequest -UseBasicParsing $url -OutFile (Join-Path $tmp "ffmpeg.zip")
  Expand-Archive (Join-Path $tmp "ffmpeg.zip") -DestinationPath $tmp -Force
  $dest = Join-Path $here "ffmpeg"
  New-Item -ItemType Directory -Force $dest | Out-Null
  foreach ($exe in "ffmpeg.exe", "ffprobe.exe") {
    $src = Get-ChildItem -Recurse $tmp -Filter $exe | Select-Object -First 1
    Copy-Item $src.FullName (Join-Path $dest $exe) -Force
  }
  Write-Host "ffmpeg is in $dest"
} finally {
  Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
}
