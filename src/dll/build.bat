@echo off
rem 引数なし: 配布版 ..\build\dsound.dll ／ build.bat test: 試験版 ..\build\test\dsound.dll（配布しない）
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
cd /d "%~dp0"
set O=..\build\release
set OUT=..\build\dsound.dll
set DEF=
set EXTRA=
if "%1"=="test" (
  set O=..\build\test
  set OUT=..\build\test\dsound.dll
  set DEF=/DHXJP_TEST
  set EXTRA=testio.c
)
if not exist %O% mkdir %O%
rc /nologo /fo %O%\hxjp.res hxjp.rc || exit /b 1
cl /nologo /source-charset:utf-8 /execution-charset:.932 /O2 /MT /W3 /LD /D_CRT_SECURE_NO_WARNINGS %DEF% /Fo%O%\ proxy.c main.c text.c font.c %EXTRA% %O%\hxjp.res /Fe%OUT% /link /DEF:dsound.def kernel32.lib user32.lib gdi32.lib || exit /b 1
