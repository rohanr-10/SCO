# Phase 1 initial qualification — 2026-12-24

Executed in Linux build environment, with CMake 3.31.6 and Ninja:

| Configuration | Result |
| --- | --- |
| GCC 14.2.0 Release, warnings as errors | 20/20 CTest cases passed |
| Clang 17.0.0 Release, warnings as errors | 20/20 CTest cases passed |
| Clang 17.0.0 Debug, AddressSanitizer + UndefinedBehaviorSanitizer | 20/20 CTest cases passed |
| GCC installation and separate CMake consumer | Configured, linked, executed successfully |

The separate consumer fixture is included under `tests/consumer`. To reproduce
after installing with the same compiler and configuration, run:

```powershell
cmake -S tests/consumer -B build-consumer-msvc -G "Visual Studio 17 2022" -A x64 "-DCMAKE_PREFIX_PATH=$PWD/out/msvc"
cmake --build build-consumer-msvc --config Release
& .\build-consumer-msvc\Release\consumer.exe
```

Not executed: Windows MSVC/MinGW builds, actual llama.cpp integration,
allocation-failure injection, ThreadSanitizer, fuzzing, resource/performance
benchmarks, and natural-language optimization quality tests. No claim is made
that this initial qualification is full production readiness.
