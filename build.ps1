# Закрываем старый процесс игры через taskkill (не роняет PowerShell)
taskkill /F /IM game.exe 2>$null

if (Test-Path "game.exe") { Remove-Item "game.exe" -Force -ErrorAction SilentlyContinue }

$env:PATH = "C:\liberi\raylib\w64devkit\bin;" + $env:PATH

if (-not (Test-Path "build")) {
    New-Item -ItemType Directory -Name "build" | Out-Null
}
Set-Location "build"

# Собираем напрямую через MinGW Makefiles без sh.exe
cmake -G "MinGW Makefiles" -DCMAKE_SH="CMAKE_SH-NOTFOUND" -DCMAKE_BUILD_TYPE=Release ..
cmake --build .

if (Test-Path "game.exe") {
    Move-Item "game.exe" "..\" -Force
    Set-Location ".."
    Start-Process ".\game.exe"
} else {
    Set-Location ".."
    Write-Host "Ошибка сборки: game.exe не создан!" -ForegroundColor Red
}
