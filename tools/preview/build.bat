@echo off
rem Builds and runs the menu preview with MSVC: tools\preview\build.bat <output folder>
setlocal
set ROOT=%~dp0..\..
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist "%ROOT%\build" mkdir "%ROOT%\build"
cl /nologo /O2 /W3 /wd4996 /wd4244 /wd4305 /FI"%ROOT%\tools\preview\msvc_shim.h" /I"%ROOT%\src" ^
   "%ROOT%\tools\preview\preview.c" "%ROOT%\tests\game_fake.c" "%ROOT%\src\fc4_features.c" ^
   "%ROOT%\src\menu\menu.c" "%ROOT%\src\menu\config.c" "%ROOT%\src\render\drawlist.c" ^
   "%ROOT%\src\render\quads.c" "%ROOT%\src\render\font.c" "%ROOT%\src\render\font_data.c" "%ROOT%\src\render\anim.c" ^
   /Fo"%ROOT%\build\\" /Fe"%ROOT%\build\preview.exe" || exit /b 1
"%ROOT%\build\preview.exe" %1
