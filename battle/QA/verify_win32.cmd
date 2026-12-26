@echo off
setlocal
pushd "%~dp0..\.." || exit /b 1
if not defined COCOS317_STAGE set "COCOS317_STAGE=%CD%\build\qa32"
if not defined SPIRE_BUILD_DIR set "SPIRE_BUILD_DIR=%CD%\build\campaign317"
cmake -S . -B "%SPIRE_BUILD_DIR%" -G "Visual Studio 18 2026" -A Win32 "-Dsdk=%COCOS317_STAGE%" -DSPIRE_BUILD_TESTS=ON -DSPIRE_DESKTOP=ON || exit /b 1
cmake --build "%SPIRE_BUILD_DIR%" --config Release --parallel 4 --target qa_win32 campaign_win32 || exit /b 1
ctest --test-dir "%SPIRE_BUILD_DIR%" -C Release -R "^(qa_input|campaign_win32)$" --output-on-failure || exit /b 1
popd
exit /b 0
