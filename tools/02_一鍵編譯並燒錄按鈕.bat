@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion
title [按鈕無限城] 02 一鍵編譯並燒錄到實體按鈕（0 Token）

set "ROOT_DIR=%~dp0.."
set "FQBN=esp8266:esp8266:d1_mini"

echo ====================================================================
echo   🚀 《AI 創意程式設計：按鈕無限城》一鍵編譯並燒錄工具
echo   🔒 安全鎖定：標準預設 FQBN = %FQBN%（不變磚保護）
echo   💡 本工具完全不消耗任何 AI Token！
echo ====================================================================
echo.

:: 1. 尋找 arduino-cli
set "ACLI="
where arduino-cli >nul 2>&1
if %errorlevel%==0 (
    set "ACLI=arduino-cli"
) else if exist "C:\Program Files\Arduino CLI\arduino-cli.exe" (
    set "ACLI=C:\Program Files\Arduino CLI\arduino-cli.exe"
) else if exist "%LOCALAPPDATA%\Programs\Arduino CLI\arduino-cli.exe" (
    set "ACLI=%LOCALAPPDATA%\Programs\Arduino CLI\arduino-cli.exe"
)

if "%ACLI%"=="" (
    echo ❌ 找不到 arduino-cli！請先執行「01_一鍵安裝ESP8266環境.bat」。
    pause
    exit /b 1
)

:: 2. 決定要燒錄的程式資料夾（支援拖曳資料夾，或互動選單）
set "SKETCH_DIR="
if not "%~1"=="" (
    set "SKETCH_DIR=%~1"
) else (
    echo 請選擇要編譯並燒錄的教學程式：
    echo   [1] Stage1_HardwareCheck      （單元三：硬體聲光自檢程式）
    echo   [2] Stage2_CoreSSE_SpeedTapper（單元四：無線 SoftAP＋SSE 手速王）
    echo   [3] Stage3_InfinityBase_AI    （單元五：AI 無限城創作萬用底座）
    echo.
    set /p "CHOICE=請輸入數字 1~3（直接按 Enter 預設為 1）："
    if "!CHOICE!"=="" set "CHOICE=1"
    if "!CHOICE!"=="1" set "SKETCH_DIR=%ROOT_DIR%\03_階段式教學程式\Stage1_HardwareCheck"
    if "!CHOICE!"=="2" set "SKETCH_DIR=%ROOT_DIR%\03_階段式教學程式\Stage2_CoreSSE_SpeedTapper"
    if "!CHOICE!"=="3" set "SKETCH_DIR=%ROOT_DIR%\03_階段式教學程式\Stage3_InfinityBase_AI"
)

if not exist "%SKETCH_DIR%" (
    echo.
    echo ❌ 找不到程式資料夾：%SKETCH_DIR%
    echo （若該階段程式尚未下載，請先確認專案資料夾。）
    pause
    exit /b 1
)

echo.
echo 📂 目標專案：%SKETCH_DIR%
echo.

:: 3. 自動偵測 COM 埠
echo 🔎 正在掃描連接中的按鈕（Type-C USB 埠）...
"%ACLI%" board list
echo.

set "AUTO_PORT="
for /f "tokens=1" %%P in ('"%ACLI%" board list ^| findstr /R "^COM[0-9]"') do (
    set "AUTO_PORT=%%P"
)

if not "%AUTO_PORT%"=="" (
    echo ✨ 自動偵測到連接埠：%AUTO_PORT%
    set /p "PORT=直接按 Enter 使用 %AUTO_PORT%，或手動輸入其他 COM 埠（如 COM4）："
    if "!PORT!"=="" set "PORT=%AUTO_PORT%"
) else (
    echo ⚠️ 未自動偵測到 COM 埠！請檢查：
    echo    1. Type-C 線是否具備「資料傳輸」功能（不可用純充電線）
    echo    2. 是否已安裝 CH340 USB 驅動程式
    echo    3. 插電時切勿按住大按鈕（GPIO0）
    echo.
    set /p "PORT=請手動輸入 COM 埠名稱（例如 COM3，或按 Ctrl+C 取消）："
)

if "%PORT%"=="" (
    echo ❌ 未指定 COM 埠，已取消燒錄。
    pause
    exit /b 1
)

:: 4. 開始編譯
echo.
echo 🔨 [步驟 1/2] 正在編譯程式碼（使用安全預設 %FQBN%）...
"%ACLI%" compile --fqbn "%FQBN%" "%SKETCH_DIR%"
if %errorlevel% neq 0 (
    echo.
    echo ====================================================================
    echo   ❌ 編譯失敗！
    echo   👉 省 Token 除錯撇步：把上方紅色錯誤訊息複製貼給 Antigravity AI，
    echo      請它幫你修正後，再重新雙擊本工具即可！
    echo ====================================================================
    pause
    exit /b 1
)

:: 5. 開始燒錄
echo.
echo ⚡ [步驟 2/2] 正在燒錄至 %PORT%（燒錄中請勿拔線、勿按按鈕）...
"%ACLI%" upload -p "%PORT%" --fqbn "%FQBN%" "%SKETCH_DIR%"
if %errorlevel% neq 0 (
    echo.
    echo ====================================================================
    echo   ❌ 燒錄失敗！常見排解：
    echo   1. 確認沒有其他軟體（如序列埠監控視窗）佔用 %PORT%
    echo   2. 按一下板子左下角 RST 重置鍵後重試
    echo   3. 確認沒有壓住大按鈕（GPIO0）
    echo ====================================================================
    pause
    exit /b 1
)

echo.
echo ====================================================================
echo   🎉 燒錄大成功！快聽聽開機 Do-Mi-Sol-Do 並拍拍看大按鈕吧！
echo ====================================================================
echo.
pause
