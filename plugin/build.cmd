@echo off
rem Builds build\vise-phone-folder.asi, build\vise-mod-settings.asi and their tests with MSVC, without CMake.
rem Needs Visual Studio 2022 (any edition) with "Desktop development with C++".
setlocal
cd /d "%~dp0"

where cl >nul 2>nul
if not errorlevel 1 goto build
for %%e in (Community Professional Enterprise BuildTools) do (
    if exist "%ProgramFiles%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvars64.bat" (
        call "%ProgramFiles%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
        goto build
    )
)
echo Visual Studio 2022 with C++ tools not found.
exit /b 1

:build
if not exist build\tests mkdir build\tests
cl /nologo /std:c++20 /O2 /MT /EHsc /W4 /permissive- /utf-8 /LD ^
   /I third_party\vise-include ^
   src\plugin.cpp ^
   /Fo"build\\" /Fe"build\vise-phone-folder.asi" ^
   /link /NOLOGO
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /O2 /MT /EHsc /W4 /permissive- /utf-8 /LD ^
   /I third_party\vise-sdk-0.6.2 ^
   src\settings_tab.cpp ^
   /Fo"build\\" /Fe"build\vise-mod-settings.asi" ^
   /link /NOLOGO
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /O2 /MT /EHsc /W4 /permissive- /utf-8 ^
   /I src tests\tests.cpp ^
   /Fo"build\tests\\" /Fe"build\tests\tests.exe" ^
   /link /NOLOGO
if errorlevel 1 exit /b 1
build\tests\tests.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /O2 /MT /EHsc /W4 /permissive- /utf-8 ^
   /I src tests\settings_tests.cpp ^
   /Fo"build\tests\\" /Fe"build\tests\settings_tests.exe" ^
   /link /NOLOGO
if errorlevel 1 exit /b 1
build\tests\settings_tests.exe
if errorlevel 1 exit /b 1
echo.
echo Done: build\vise-phone-folder.asi  (goes into the runner's plugins\ folder)
echo       build\vise-mod-settings.asi
