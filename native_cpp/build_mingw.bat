@echo off
echo ====================================================================
echo   ENES OZTURK - SYSTEMGUARD PRO v1.0 | MinGW-w64 x64 Derleyici
echo ====================================================================
g++ -std=c++20 -O2 -Wall -Wextra -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -municode -mwindows -static -static-libgcc -static-libstdc++ ^
    main.cpp SystemMonitor.cpp SystemOptimizer.cpp ^
    -o EnesSystemGuardPro.exe ^
    -ld2d1 -ldwrite -lpdh -liphlpapi -lpsapi -lws2_32 -lshell32 -lole32 -luser32 -lgdi32 -ladvapi32
if %errorlevel% equ 0 (
    echo [BASARILI] EnesSystemGuardPro.exe olusturuldu!
) else (
    echo [HATA] Derleme basarisiz oldu.
)
pause
