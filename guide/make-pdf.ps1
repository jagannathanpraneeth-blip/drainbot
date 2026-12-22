# Rebuilds Drain-Bot-Build-Guide.pdf from build-guide.html using Microsoft Edge.
$work = Join-Path $env:TEMP "drainbot-pdf"
New-Item -ItemType Directory -Force $work | Out-Null
Copy-Item "$PSScriptRoot\build-guide.html" "$work\g.html" -Force
if (Test-Path "$work\g.pdf") { Remove-Item "$work\g.pdf" }
$edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe"
$url = "file:///" + $work.Replace('\', '/') + "/g.html"
$p = Start-Process $edge -ArgumentList "--headless=new", "--disable-gpu", "--no-first-run", "--user-data-dir=$work\profile", "--no-pdf-header-footer", "--print-to-pdf=$work\g.pdf", $url -PassThru -WindowStyle Hidden
$p.WaitForExit(40000) | Out-Null
for ($i = 0; $i -lt 20 -and -not (Test-Path "$work\g.pdf"); $i++) { Start-Sleep -Milliseconds 500 }
Copy-Item "$work\g.pdf" (Join-Path (Split-Path $PSScriptRoot) "Drain-Bot-Build-Guide.pdf") -Force
