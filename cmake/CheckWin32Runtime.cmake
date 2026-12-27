set(missing)
foreach(path IN LISTS dlls)
  if(NOT EXISTS "${path}" OR IS_DIRECTORY "${path}")
    list(APPEND missing "${path}")
  endif()
endforeach()
if(missing)
  string(REPLACE ";" "\n  " details "${missing}")
  message(FATAL_ERROR
    "Missing Win32 x86 runtime DLLs:\n  ${details}\n"
    "Check sdk/Release.win32 and SPIRE_WIN32_LEGACY_CRT_DIR. See README.md.")
endif()
