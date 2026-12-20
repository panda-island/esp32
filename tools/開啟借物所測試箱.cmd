@echo off
setlocal
set "BOX_URL=http://127.0.0.1:8789/"
where node >nul 2>&1
if errorlevel 1 (
    echo Node.js is required to start the test box.
    pause
    exit /b 1
)
powershell -NoProfile -Command "try { $r=Invoke-WebRequest -UseBasicParsing -Uri ($env:BOX_URL + 'sim/state') -TimeoutSec 2; if($r.StatusCode -eq 200 -and $r.Content -match 'doorOpen') { exit 0 } } catch {}; exit 1"
if not errorlevel 1 (
    start "" "%BOX_URL%"
    exit /b 0
)
start "" powershell -NoProfile -WindowStyle Hidden -Command "for ($i=0; $i -lt 20; $i++) { try { $r=Invoke-WebRequest -UseBasicParsing -Uri ($env:BOX_URL + 'sim/state') -TimeoutSec 1; if($r.StatusCode -eq 200 -and $r.Content -match 'doorOpen') { Start-Process $env:BOX_URL; break } } catch {}; Start-Sleep -Milliseconds 250 }"
node "%~dp0simulate-box.mjs"
if errorlevel 1 pause
