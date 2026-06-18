# ============================================
# MiniSQL Vector Database - One-Click Start (v3)
# ============================================

$ScriptRoot = Split-Path -Parent $MyInvocation.MyCommand.Path

$env:Path = "C:\msys64\mingw64\bin;C:\msys64\usr\bin;$ScriptRoot\build_msys\build\bin;$ScriptRoot\build_msys\build\glog-build;$env:Path"
$env:MINISQL_BIN = "$ScriptRoot\build_msys\build\bin\main.exe"

Write-Host "=== MiniSQL Vector Database ===" -ForegroundColor Cyan
Write-Host ""

Write-Host "Choose mode:" -ForegroundColor Yellow
Write-Host "  1) SQL Console (interactive)" -ForegroundColor White
Write-Host "  2) API Server  (http://localhost:8001/docs)" -ForegroundColor White
Write-Host ""

$choice = Read-Host "Enter choice (1/2, default=2)"
if ($choice -eq "") { $choice = "2" }

switch ($choice) {
    "1" {
        Write-Host "Starting SQL console..." -ForegroundColor Green
        Set-Location $ScriptRoot\build_msys
        .\build\bin\main.exe --batch
    }
    "2" {
        Write-Host "Starting API server on port 8001..." -ForegroundColor Green
        Write-Host "Swagger: http://localhost:8001/docs" -ForegroundColor Cyan
        Set-Location $ScriptRoot
        python start_server.py
    }
}
