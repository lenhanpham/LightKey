@echo off
rem Runs the live typing test against the running LightKey; output to Z:\LightKey\Windows\Tests\livetest.out
C:\vk\build\App\lightkey_livetest.exe C:\vk\src\Windows\Tests\cases.tsv > Z:\LightKey\Windows\Tests\livetest.out 2>&1
echo EXIT %ERRORLEVEL% >> Z:\LightKey\Windows\Tests\livetest.out
