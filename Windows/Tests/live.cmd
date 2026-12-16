@echo off
rem Dev loop in the VM (start from Win+R: Z:\LightKey\Windows\Tests\live.cmd): restart the freshly built LightKey, run the live test.
taskkill /IM LightKey.exe /F >nul 2>&1
start "" C:\vk\build\App\LightKey.exe
timeout /t 3 /nobreak >nul
call Z:\LightKey\Windows\Tests\run_livetest.cmd
