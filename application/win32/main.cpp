/****************************************************************************
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
 
 http://www.cocos2d-x.org
 
 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:
 
 The above copyright notice and this permission notice shall be included in
 all copies or substantial portions of the Software.
 
 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 THE SOFTWARE.
 ****************************************************************************/

#include "main.h"
#include <shellapi.h>
#include "shared/EventLog.h"
namespace spire::cli { int runConsole(); }
#include <filesystem>
#include "application/AppDelegate.h"
#include "cocos2d.h"

USING_NS_CC;

int WINAPI _tWinMain(HINSTANCE hInstance,
                       HINSTANCE hPrevInstance,
                       LPTSTR    lpCmdLine,
                       int       nCmdShow)
{
    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(lpCmdLine);

    wchar_t exe[32768];
    const DWORD len = GetModuleFileNameW(nullptr, exe, _countof(exe));
    if (!len || len >= _countof(exe)) return EXIT_FAILURE;
    std::filesystem::current_path(std::filesystem::path(exe).parent_path());

    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool bycmd = false;
    for (int i = 1; argv && i < argc; ++i)
        if (wcscmp(argv[i], L"--bycmd") == 0) bycmd = true;
    if (argv) LocalFree(argv);
    if (bycmd) return spire::cli::runConsole();
    // Cocos also sends its OpenGL startup diagnostics to redirected CRT streams.
    std::freopen("NUL", "w", stdout);
    std::freopen("NUL", "w", stderr);
    spire::journal::open(false);
    spire::journal::view("标题");
    // create the application instance
    AppDelegate app;
    return Application::getInstance()->run();
}
