@echo off
cd /d "%~dp0"
if not exist "raftaar_pro.exe" (
  echo The application is missing. Extract the entire ZIP first or run BUILD.cmd.
  pause
  exit /b 1
)
powershell -NoProfile -Command "try { $r=Invoke-RestMethod 'http://127.0.0.1:8765/api/health' -TimeoutSec 2; if($r.version -eq '2.0'){exit 0} } catch {}; exit 1" >nul 2>nul
if not errorlevel 1 goto open
start "RAFTAAR PRO - keep this engine window open" /D "%~dp0" "%~dp0raftaar_pro.exe"
timeout /t 2 /nobreak >nul
:open
start "" "http://127.0.0.1:8765/"
exit /b
