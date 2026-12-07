@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion
title [按鈕無限城] 01 一鍵安裝 ESP8266 開發環境（0 Token）

echo ====================================================================
echo   ⚡ 《AI 創意程式設計：按鈕無限城》
echo   🛠️ 01 一鍵安裝 ESP8266 編譯環境（完全不消耗 AI Token！）
echo ====================================================================
echo.

:: 0. 檢查並安裝 Git（若尚未安裝）
where git >nul 2>&1
if %errorlevel% neq 0 (
    echo [步驟 0/3] 未偵測到 Git，嘗試透過 winget 自動安裝...
    where winget >nul 2>&1
    if %errorlevel%==0 (
        winget install --id Git.Git -e --accept-source-agreements --accept-package-agreements
    ) else (
        echo ⚠️ 無法自動安裝 Git，稍後可手動安裝。
    )
) else (
    echo ✅ [步驟 0/3] 已偵測到 Git！
)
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
    echo [步驟 1/3] 未偵測到 arduino-cli，嘗試透過 winget 自動安裝...
    where winget >nul 2>&1
    if %errorlevel%==0 (
        winget install --id ArduinoSA.CLI -e --accept-source-agreements --accept-package-agreements
        if exist "C:\Program Files\Arduino CLI\arduino-cli.exe" (
            set "ACLI=C:\Program Files\Arduino CLI\arduino-cli.exe"
        ) else (
            set "ACLI=arduino-cli"
        )
    ) else (
        echo.
        echo ❌ 此電腦無法使用 winget 自動安裝。
        echo 👉 請直接使用現場隨身碟的「免安裝綠色隨身包」，或手動安裝 Arduino CLI！
        echo.
        pause
        exit /b 1
    )
) else (
    echo ✅ [步驟 1/3] 已找到 Arduino CLI：%ACLI%
)

echo.
echo [步驟 2/3] 設定 ESP8266 開發板管理員網址並更新索引...
"%ACLI%" config init --overwrite >nul 2>&1
"%ACLI%" config add board_manager.additional_urls https://arduino.esp8266.com/stable/package_esp8266com_index.json
"%ACLI%" core update-index
if %errorlevel% neq 0 (
    echo ❌ 索引更新失敗，請確認網路連線（或改用現場離線隨身碟包）。
    pause
    exit /b 1
)

echo.
echo [步驟 3/3] 安裝 ESP8266 開發板核心（首次約需 1~3 分鐘，請稍候）...
"%ACLI%" core install esp8266:esp8266
if %errorlevel% neq 0 (
    echo ❌ ESP8266 核心安裝失敗，請確認網路或舉手請講師協助。
    pause
    exit /b 1
)

echo.
echo ====================================================================
echo   🎉 恭喜！ESP8266 開發環境已安裝完成（消耗 0 AI Token！）
echo ====================================================================
echo.
echo 🔎 目前已偵測到的 USB 裝置（請確認是否有出現 COM 埠）：
"%ACLI%" board list
echo.
echo 👉 下一步：雙擊「02_一鍵編譯並燒錄按鈕.bat」即可燒錄 Stage 1 自檢程式！
pause
