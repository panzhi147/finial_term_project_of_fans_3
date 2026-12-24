@echo off
setlocal
pushd "%~dp0..\.." || exit /b 1
for /f "usebackq tokens=*" %%v in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%v"
if not defined VS exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" x86 || exit /b 1
set "QA=%CD%\battle\QA"
set "OUT=%CD%\build\qa32"
set "ENGINE=%CD%\cocos2dx\cocos2d-x-cocos2d-x-3.17\cocos2d-x-cocos2d-x-3.17"
set "EXT=%OUT%\external"
if not exist "%OUT%\Release.win32\libcocos2d.lib" exit /b 2
pushd "%OUT%\Release.win32" || exit /b 1
cl /nologo /c /std:c++17 /utf-8 /EHsc /MD /O2 /DNDEBUG /DWIN32 /D_WINDOWS /DNOMINMAX /DCC_ENABLE_CHIPMUNK_INTEGRATION=1 /W4 /WX /external:W0 /external:I"%ENGINE%\cocos" /external:I"%ENGINE%\cocos\editor-support" /external:I"%EXT%" /external:I"%EXT%\win32-specific\gles\include\OGLES" /external:I"%EXT%\glfw3\include\win32" /I"%QA%" "%QA%\battle_interaction_*.cpp" "%QA%\tests\interaction_win32.cpp" || exit /b 1
lib /nologo /WX /machine:x86 /out:battle_interaction.lib battle_interaction_layer.obj battle_interaction_actions.obj battle_interaction_service.obj battle_interaction_input.obj || exit /b 1
link /nologo /WX /machine:x86 /out:interaction_win32.exe interaction_win32.obj battle_interaction.lib "%QA%\spire_battle.lib" libcocos2d.lib || exit /b 1
dumpbin /headers interaction_win32.exe | findstr /i "14C" || exit /b 1
popd
popd
exit /b 0
