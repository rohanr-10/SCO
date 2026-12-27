# Build and reproduce v0.9.8

## Build and consume

Requires CMake 3.20+, a C++20 compiler and, for optional benchmarks, Python
3.11+. No third-party runtime libraries or network downloads are required by
SCO's native build. Use separate build directories for each compiler/ABI.

From the repository root, using Visual Studio 2022 Build Tools and PowerShell:

```powershell
$python = py -3.13 -c "import sys; print(sys.executable)"
cmake -S . -B build-release -G "Visual Studio 17 2022" -A x64 `
    -DSCO_BUILD_BENCHMARKS=ON "-DPython3_EXECUTABLE=$python"
cmake --build build-release --config Release -- /p:VcpkgEnabled=false
ctest --test-dir build-release -C Release --output-on-failure --no-tests=error
cmake --install build-release --config Release --prefix "$PWD/out/release"
cmake -S tests/consumer -B build-release-consumer -G "Visual Studio 17 2022" -A x64 `
    "-DCMAKE_PREFIX_PATH=$PWD/out/release"
cmake --build build-release-consumer --config Release -- /p:VcpkgEnabled=false
& .\build-release-consumer\Release\consumer.exe
```

Stop on any nonzero external-command exit code. Expected registered suite:
210 CTest cases, plus successful installed consumer. On Linux use Ninja with
`-DCMAKE_BUILD_TYPE=Release` and `-DSCO_BUILD_BENCHMARKS=ON`, then build, run
CTest and install with a matching toolchain.

In a downstream CMake project (after installing):

```cmake
cmake_minimum_required(VERSION 3.20)
project(example LANGUAGES CXX)
find_package(SCO 0.9.8 EXACT CONFIG REQUIRED)
add_executable(example main.cpp)
target_link_libraries(example PRIVATE SCO::core)
```

`main.cpp` — supported plain-text validation only, not automatic optimization:

```cpp
#include <sco/context.hpp>
#include <array>

int main() {
    const std::array messages{
        sco::MessageView{1, sco::Role::user, "Keep this context.",
                         sco::MessageKind::plain_text}
    };
    const auto result = sco::prepare_context(messages);
    if (!result.ok()) return 1;
    return result.messages.size() == 1 &&
           result.messages[0].text == messages[0].text ? 0 : 1;
}
```

Set `CMAKE_PREFIX_PATH` to the install prefix. See the actual consumer in
[`tests/consumer/main.cpp`](../tests/consumer/main.cpp) for additional API
examples; its mock task/cache assessments are test-only and must never be
copied as live authority. Read the [compiler](phase5-compiler.md),
[verification](phase7-verification.md) and [projection gate](phase8-projection-gate.md)
contracts before extending the example.

## Historical experiment reproduction (optional, not a release gate)

The final protocol requires the original v0.9.7 expanded executable and its
matching captured JSON, and checks the exact runner, model and engine bytes.
Do not rebuild an executable and claim it is the original. If unavailable,
create a new registered capture from the v0.9.7 source tree and carry its
exact executable forward to the measured v0.9.8 tree. A new run is a new
measurement, not reproduction of historical timing or exact file digests.

Use the pinned identities in [research closure](research-closure-v0.9.8.md).
The model and engine are not shipped. Model file access and compatible
llama.cpp build are prerequisites. Run the matching server in a separate
terminal, bound to loopback and dedicated exclusively to the experiment:

```powershell
& $engine -m $model --host 127.0.0.1 --port 8087 -c 8192 -np 1 -ngl 0 -t 6 `
    --reasoning off --cache-ram 0 --cache-reuse 0
```

Here `$engine` and `$model` are operator-supplied absolute paths to the pinned
server binary and model file. Verify `/health` returns `ok`. From the original
v0.9.7 checkout (or a verified byte-identical runner set), with `$exe` the
matching expanded benchmark executable and `$revision` the pinned engine
revision, create a fresh output path:

```powershell
py -3.13 -B benchmarks/run_projection_expanded.py `
    --exe $exe --model-file $model --engine-bin $engine `
    --source-tree ae610d881b1610265fc7611d60d52d2f7d0fbcf7 `
    --engine-revision $revision --output out/expanded-new.json --port 8087
```

Ensure the output directory exists; stop if the command fails. Then in the
measured v0.9.8 checkout, verify the actual source tree and use the preserved
same `$exe`, capture, model and engine. `$historical` is the capture path;
`$tree` must equal the actual measured checkout tree, not an invented label.

```powershell
py -3.13 -B benchmarks/run_projection_final.py `
    --historical $historical --exe $exe --model-file $model --engine-bin $engine `
    --source-tree $tree --engine-revision $revision `
    --output out/final-new.json --port 8087 --timeout 300 --exclusive-server
```

Outputs must not already exist. Preserve partial reports, raw answers and
identity metadata. The registered renderer pins the date to 25 Dec 2026;
do not silently change templates or substitute model weights. See the
[final protocol](phase8-projection-final.md) for pre/postflight checks,
scoring, measurement boundaries and fixed decision rule. A successful
exit reports completion, not production qualification. No server is needed
for ordinary CTest or for the read-only historical answer audit.
