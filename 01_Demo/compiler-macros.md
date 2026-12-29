# Compiler Predefined Macros — Commands & Reference

Read-only commands to **list/display** all predefined preprocessor macros across compilers and shells.

> **Safety note (nothing is deleted or modified):**
> - `-dM` does **not** mean "delete macro" — in GCC/Clang it stands for **"display/dump macro definitions"** (prints `#define ...` lines to stdout).
> - `-E` stops after preprocessing and does not write or alter any files.
> - `/dev/null` (Linux/macOS/MSYS2/Git Bash) and `NUL` (Windows PowerShell/CMD) are only empty read-only inputs so the preprocessor outputs the compiler's built-in macros.
> - None of these commands delete, undefine, or modify any macros, compiler settings, or project files.
>
> **Shell note:** On Linux/macOS/MSYS2/Git Bash use `/dev/null` (and `grep` when filtering). On Windows PowerShell/CMD use `NUL` (and `Select-String` / `findstr` when filtering).

---

## Quick Reference Table

| Compiler | Command (Linux / macOS / Bash) | Command (Windows PowerShell / CMD) |
| --- | --- | --- |
| GCC (C) | `gcc -dM -E -x c /dev/null` | `gcc -dM -E -x c NUL` |
| G++ (C++) | `g++ -dM -E -x c++ /dev/null` | `g++ -dM -E -x c++ NUL` |
| Clang (C) | `clang -dM -E -x c /dev/null` | `clang -dM -E -x c NUL` |
| Clang++ (C++) | `clang++ -dM -E -x c++ /dev/null` | `clang++ -dM -E -x c++ NUL` |
| Apple Clang++ | `clang++ -dM -E -x c++ /dev/null` | — |
| `clang-cl` (MSVC ABI) | — | `clang-cl -Xclang -dM -E -x c++ NUL` |
| MSVC `cl.exe` | — | No `-dM` flag (see [MSVC section](#msvc-clexe)) |
| Intel oneAPI (`icx`/`icpx`) | `icpx -dM -E -x c++ /dev/null` | `icpx -Xclang -dM -E -x c++ NUL` |
| Android NDK Clang++ | `<ndk-triple>-clang++ -dM -E -x c++ /dev/null` | `<ndk-triple>-clang++.cmd -dM -E -x c++ NUL` |
| iOS Device Clang++ | `xcrun --sdk iphoneos clang++ -dM -E -x c++ /dev/null` | — |
| iOS Simulator Clang++ | `xcrun --sdk iphonesimulator clang++ -dM -E -x c++ /dev/null` | — |
| Emscripten (`em++`) | `em++ -dM -E -x c++ /dev/null` | `em++ -dM -E -x c++ NUL` |
| MinGW Cross (from Linux) | `x86_64-w64-mingw32-g++ -dM -E -x c++ /dev/null` | — |
| NVIDIA `nvcc` (GCC/Clang host) | `nvcc -Xcompiler -dM -E -x cu /dev/null` | See [CUDA note](#nvidia-cuda-nvcc) |

> Add language/build flags (e.g. `-std=c++23`, `-O2`, `-m32`, `-DNDEBUG`, `-arch arm64`) before `-dM` because those flags change the predefined macros.

---

## GCC / G++ (Linux, macOS, MinGW)

### Dump all macros
```shell
# Bash / Zsh / MSYS2 / Git Bash (C++)
g++ -dM -E -x c++ /dev/null | sort

# Bash / Zsh / MSYS2 / Git Bash (C)
gcc -dM -E -x c /dev/null | sort

# Windows PowerShell (MinGW g++)
g++ -dM -E -x c++ NUL | Sort-Object

# Windows CMD (MinGW g++)
g++ -dM -E -x c++ NUL | sort
```

### With a specific C++ standard or flags
```shell
g++ -std=c++23 -O2 -DNDEBUG -dM -E -x c++ /dev/null | sort
```

### MinGW-w64 cross-compiler on Linux
```shell
x86_64-w64-mingw32-g++ -std=c++23 -dM -E -x c++ /dev/null | sort
```

---

## Clang / Clang++ / Apple Clang

### Dump all macros
```shell
# Linux / macOS (Bash/Zsh)
clang++ -std=c++23 -dM -E -x c++ /dev/null | sort

# Windows PowerShell / CMD
clang++ -std=c++23 -dM -E -x c++ NUL | Sort-Object
```

### Objective-C++ (`.mm` — macOS / iOS)
```shell
clang++ -std=c++23 -fobjc-arc -dM -E -x objective-c++ /dev/null | sort
```

### Target a specific architecture on macOS (universal binary check)
```shell
clang++ -arch arm64 -dM -E -x c++ /dev/null | sort
clang++ -arch x86_64 -dM -E -x c++ /dev/null | sort
```

### Show which macros are defined when using `-dD` vs `-dM`
- `-dM`: Outputs **only** macro definitions (`#define ...`).
- `-dD`: Outputs macro definitions mixed with preprocessed source.
- `-E`: Stops after preprocessing (no compilation or linking).
- `-x c++`: Tells the compiler to treat the empty input as C++ (use `-x c` for C, `-x objective-c++` for `.mm`, `-x cu` for CUDA).

---

## MSVC (`cl.exe`)

MSVC's `cl.exe` does **not** have a `-dM` flag to dump every predefined macro automatically.

### Print compiler/toolset version info
```shell
cl /Bv
```

### Option 1: Use `clang-cl` (if installed with Visual Studio / LLVM)
```shell
# PowerShell / CMD
clang-cl -Xclang -dM -E -x c++ NUL
```

### Option 2: Probe specific macros with `cl.exe`
Save as `probe.cpp`:
```cpp
#include <cstdio>

int main()
{
#ifdef _WIN32
    std::printf("_WIN32 = %d\n", _WIN32);
#endif
#ifdef _WIN64
    std::printf("_WIN64 = %d\n", _WIN64);
#endif
#ifdef _MSC_VER
    std::printf("_MSC_VER = %d\n", _MSC_VER);
#endif
#ifdef _MSC_FULL_VER
    std::printf("_MSC_FULL_VER = %d\n", _MSC_FULL_VER);
#endif
#ifdef _MSVC_LANG
    std::printf("_MSVC_LANG = %ld\n", _MSVC_LANG);
#endif
#ifdef _M_X64
    std::printf("_M_X64 = %d\n", _M_X64);
#endif
#ifdef _M_ARM64
    std::printf("_M_ARM64 = %d\n", _M_ARM64);
#endif
    return 0;
}
```
Compile and run (Developer Command Prompt / PowerShell):
```shell
cl /std:c++23 /nologo /EHsc probe.cpp
.\probe.exe
```

---

## Mobile & Other Toolchains

### Android NDK (Clang++)
```shell
# Linux / macOS
"$ANDROID_NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android26-clang++" -dM -E -x c++ /dev/null | sort

# Windows PowerShell
& "$env:ANDROID_NDK\toolchains\llvm\prebuilt\windows-x86_64\bin\aarch64-linux-android26-clang++.cmd" -dM -E -x c++ NUL | Sort-Object
```

### iOS (macOS + Xcode)
```shell
# Physical iPhone/iPad (arm64)
xcrun --sdk iphoneos clang++ -arch arm64 -dM -E -x c++ /dev/null | sort

# iOS Simulator
xcrun --sdk iphonesimulator clang++ -dM -E -x c++ /dev/null | sort

# Also check TargetConditionals.h macros (TARGET_OS_OSX, TARGET_OS_IOS, TARGET_OS_SIMULATOR)
echo '#include <TargetConditionals.h>' | xcrun --sdk iphoneos clang++ -dM -E -x c++ - | grep TARGET_OS_
```

### Intel oneAPI (`icx` / `icpx`)
```shell
# Linux
icpx -dM -E -x c++ /dev/null | sort

# Windows (uses clang-cl-style driver)
icpx -Xclang -dM -E -x c++ NUL | Sort-Object
```

### Emscripten (WebAssembly)
```shell
em++ -dM -E -x c++ /dev/null | sort
```

### NVIDIA CUDA (`nvcc`)
```shell
# Linux (passes -dM to the GCC/Clang host preprocessor)
nvcc -Xcompiler -dM -E -x cu /dev/null | sort
```
> On Windows with MSVC as the `nvcc` host compiler, `-Xcompiler -dM` is not supported because `cl.exe` has no `-dM` flag. Use a small probe file with `nvcc` (similar to the [MSVC section](#msvc-clexe)).

### FreeBSD / OpenBSD / NetBSD
```shell
c++ -dM -E -x c++ /dev/null | sort
```

---

## Filtering Examples

### Filter OS / platform macros
```shell
# Bash / Zsh / MSYS2 / Git Bash
g++ -dM -E -x c++ /dev/null | grep -iE "linux|apple|android|win|unix|posix|bsd|darwin|mach" | sort

# Windows PowerShell
g++ -dM -E -x c++ NUL | Select-String -Pattern "linux|apple|android|win|unix|posix|bsd|darwin|mach" | Sort-Object

# Windows CMD
g++ -dM -E -x c++ NUL | findstr /I "linux apple android win unix posix bsd darwin mach" | sort
```

### Filter CPU architecture macros
```shell
# Bash
g++ -dM -E -x c++ /dev/null | grep -iE "x86|amd64|i386|arm|aarch64|riscv|ppc|mips" | sort

# PowerShell
g++ -dM -E -x c++ NUL | Select-String -Pattern "x86|amd64|i386|arm|aarch64|riscv|ppc|mips" | Sort-Object
```

### Filter compiler & standard macros
```shell
# Bash
g++ -std=c++23 -dM -E -x c++ /dev/null | grep -E "__cplusplus|__GNUC|__clang|__MINGW|__MSYS|__CYGWIN|_MSC_" | sort

# PowerShell
g++ -std=c++23 -dM -E -x c++ NUL | Select-String -Pattern "__cplusplus|__GNUC|__clang|__MINGW|__MSYS|__CYGWIN|_MSC_" | Sort-Object
```

---

## Comparing Macros Between Two Configurations

```shell
# Bash: compare C++17 vs C++23 macros
diff -u <(g++ -std=c++17 -dM -E -x c++ /dev/null | sort) \
        <(g++ -std=c++23 -dM -E -x c++ /dev/null | sort)

# Bash: compare Debug vs Release (-O2 -DNDEBUG)
diff -u <(g++ -dM -E -x c++ /dev/null | sort) \
        <(g++ -O2 -DNDEBUG -dM -E -x c++ /dev/null | sort)

# PowerShell: compare C++17 vs C++23 macros
Compare-Object (g++ -std=c++17 -dM -E -x c++ NUL | Sort-Object) `
               (g++ -std=c++23 -dM -E -x c++ NUL | Sort-Object)
```

---

## Common OS & Compiler Macros Used in This Project

| Macro | Meaning |
| --- | --- |
| `_WIN32` | Windows (both 32-bit and 64-bit) |
| `_WIN64` | Windows 64-bit |
| `__linux__` | Linux kernel (also defined on Android — combine with `!defined(__ANDROID__)` for desktop Linux) |
| `__ANDROID__` | Android NDK |
| `__APPLE__` | Any Apple OS (macOS, iOS, tvOS, watchOS, visionOS) |
| `TARGET_OS_OSX` | macOS (from `<TargetConditionals.h>`) |
| `TARGET_OS_IOS` | iOS (from `<TargetConditionals.h>`) |
| `TARGET_OS_SIMULATOR` | Apple Simulator (from `<TargetConditionals.h>`) |
| `__unix__` | Unix-like OS (Linux, BSD, etc. — not defined on macOS by default) |
| `__GNUC__` | GCC (also defined by Clang and MinGW for compatibility) |
| `__clang__` | Clang / Apple Clang |
| `_MSC_VER` | MSVC (also defined by `clang-cl`) |
| `__MINGW32__` / `__MINGW64__` | MinGW-w64 toolchain |
| `__cplusplus` | C++ standard version (`201703L`, `202002L`, `202302L`, etc.; MSVC uses `/Zc:__cplusplus` or `_MSVC_LANG`) |
