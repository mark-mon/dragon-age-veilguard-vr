@echo off
rem SPDX-License-Identifier: GPL-3.0-only
rem Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR); includes changes Copyright (C) 2026 Indath - GPL-3.0, see LICENSE
rem
rem Builds version.dll with Visual Studio 2019/2022/2026 (run from an "x64 Native Tools Command Prompt").
rem Output: dist\version.dll (+ pdb) and dist\openxr_loader.dll. Copy both next to "Dragon Age The Veilguard.exe".
rem This mirrors build.sh (the Linux clang-cl cross build used for the releases): same sources, same libraries.
rem NOMENU=1 -> build without the vrkit settings menu (src\menu_stub.cpp instead of src\menu.cpp).
setlocal
cd /d "%~dp0"
if not exist build mkdir build
if not exist dist mkdir dist

set MENU_SRC=src\menu.cpp vrkit\vrkit_options.cpp vrkit\vrkit_input.cpp vrkit\vrkit_menu.cpp vrkit\vrkit_menu_core.cpp ^
 vrkit\third_party\imgui\imgui.cpp vrkit\third_party\imgui\imgui_draw.cpp vrkit\third_party\imgui\imgui_tables.cpp ^
 vrkit\third_party\imgui\imgui_widgets.cpp vrkit\third_party\imgui\imgui_impl_dx11.cpp
set EXTRA=
if "%NOMENU%"=="1" (
  set MENU_SRC=src\menu_stub.cpp
  set EXTRA=/DDAVG_NO_MENU
)

set SRC=src\main.cpp src\proxy.cpp src\log.cpp src\config.cpp src\crash.cpp src\modwatch.cpp src\dx12_hooks.cpp ^
 src\triggers.cpp src\xr_host.cpp src\fbview.cpp src\replay.cpp src\replay_classic.cpp src\replay_v2.cpp src\rebuild.cpp src\slhook.cpp src\fovdlss.cpp src\vrs.cpp ^
 src\resolver.cpp src\gameguards.cpp src\window_size.cpp src\dred.cpp src\limiter.cpp src\vtbl12.c %MENU_SRC% ^
 third_party\minhook\src\buffer.c third_party\minhook\src\hook.c third_party\minhook\src\trampoline.c ^
 third_party\minhook\src\hde\hde64.c

cl /nologo /O2 /Zi /W3 /std:c++17 /EHsc /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS %EXTRA% ^
 /Ithird_party\openxr\include /Ithird_party\minhook\include /Ivrkit /Ivrkit\third_party\imgui ^
 /LD /Fobuild\ /Fdbuild\davgvr.pdb %SRC% /Fedist\version.dll ^
 /link /DEF:src\exports.def /DEBUG /PDB:dist\version.pdb ^
 user32.lib dxgi.lib d3d12.lib d3d11.lib d3dcompiler.lib dxguid.lib advapi32.lib ole32.lib shell32.lib
if errorlevel 1 exit /b 1

copy /y third_party\openxr_loader\x64\bin\openxr_loader.dll dist\openxr_loader.dll >nul
echo Built dist\version.dll and dist\openxr_loader.dll
