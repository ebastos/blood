# Build targets

Pass a short name or an LLVM triple to `--target` on `blood build`, `blood run` or `blood profile`.
The compiler reads every target from `TARGET_PROFILES` in
[`compiler/codegen/target_profile.blood`](../compiler/codegen/target_profile.blood).

## Supported targets

| Short name | Canonical LLVM triple | Outputs (`--emit`) | Status |
| --- | --- | --- | --- |
| `macos-arm64` | `aarch64-apple-darwin` | `exe`, `cdylib`, `staticlib`, `dylib`, `ir` | Tested in CI (macOS 15.0 floor); release binary |
| `macos-x64` | `x86_64-apple-darwin` | `exe`, `cdylib`, `dylib`, `ir` | Cross-compile only (15.0 floor; no `staticlib`, no CI) |
| `linux-x64` | `x86_64-unknown-linux-gnu` | `exe`, `cdylib`, `staticlib`, `dylib`, `ir` | Tested in CI (Ubuntu 24.04); release binary |
| `linux-arm64` | `aarch64-unknown-linux-gnu` | `exe`, `cdylib`, `staticlib`, `dylib`, `ir` | Release CI (cross-built, QEMU-smoked) |
| *(triple only)* | `x86_64-unknown-linux-musl` | `exe`, `staticlib`, `ir` | Cross-compile (needs `musl-dev` or `BLOOD_MUSL_SYSROOT`) |
| *(triple only)* | `aarch64-unknown-linux-musl` | `exe`, `staticlib`, `ir` | Cross-compile (needs `musl-dev` or `BLOOD_MUSL_SYSROOT`) |
| `windows-x64` | `x86_64-pc-windows-msvc` | `exe`, `cdylib`, `dylib`, `ir` | Experimental; tested in CI (`windows.yml`) |
| `windows-arm64` | `aarch64-pc-windows-msvc` | `exe`, `cdylib`, `dylib`, `ir` | Experimental, cross-compile only (ABI checks only) |
| `wasm32-unknown` | `wasm32-unknown-unknown` | `exe`, `cdylib`, `ir` | Tested in CI (`ui-preview`); needs `wasm-ld` |
| `wasm32-wasi` | `wasm32-wasip1` | `exe`, `cdylib`, `ir` | Cross-compile (no syscalls linked); needs `wasm-ld` |
| `ios-arm64` | `arm64-apple-ios17.4` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `ios-sim-arm64` | `arm64-apple-ios17.4-simulator` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `maccatalyst-arm64` | `arm64-apple-ios17.4-macabi` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `tvos-arm64` | `arm64-apple-tvos17.4` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `tvos-sim-arm64` | `arm64-apple-tvos17.4-simulator` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `visionos-arm64` | `arm64-apple-xros1.1` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `visionos-sim-arm64` | `arm64-apple-xros1.1-simulator` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `watchos-arm64` | `arm64-apple-watchos26.0` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK; 26.0+ only) |
| `watchos-sim-arm64` | `arm64-apple-watchos10.4-simulator` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `android-arm64` | `aarch64-unknown-linux-android28` | `exe`, `cdylib`, `dylib`, `ir` | Cross-compile (Android NDK API 28+, no `staticlib`) |
| `solace-x64` | `x86_64-unknown-solace` | `exe`, `ir` | Experimental (Solace/Haiku ELF, `libroot.so`, emulated TLS; Clang-free via `ld.lld` + auto-linked `libblood_solace_rt.a` + `--as-needed libnetwork.so`; set `BLOOD_SOLACE_LIBROOT` to an absolute directory holding `libroot.so` when cross-compiling) |

## Other accepted spellings

- **WebAssembly aliases:** `wasm32` maps to `wasm32-unknown-unknown`; `wasi` and `wasip1` map to `wasm32-wasip1`.
- **Linux triples:** Vendor tokens from `clang -dumpmachine`, `amd64`, and `arm64` are accepted.
- **Apple triples:** Omitted or newer versions normalize to the floor (macOS 15.0 / `darwin24`); lower `macos`/`macosx`, `darwin<N>` and Apple app versions are refused. Override macOS with `MACOSX_DEPLOYMENT_TARGET` ([defaults](blood-defaults.md#macos-version)). `arm64_32`, `arm64e` and 32-bit Apple targets are unsupported.
- **Android triples:** `android` defaults to API 28; `android<N>` is accepted for `N >= 28`. Set `ANDROID_NDK_HOME`, `ANDROID_HOME` or `BLOOD_CC` when linking.

## Notes

- `staticlib` works only for arm64 Apple and Linux ELF (glibc/musl) targets.
- Linux glibc cross-builds: if Clang lacks a sysroot, set `BLOOD_CC` to a wrapper named `clang` or `<triple>-clang` (no `.sh` suffix) passing `--target=<triple> --sysroot=<dir>` (optional `-B<gcc-dir>`).
- Linux musl isolates `c_sources` via `-nostdlibinc -isystem` (`musl-dev`, native musl, or `BLOOD_MUSL_SYSROOT`); `--emit ir` is host-free.
- Apple app targets (iOS, Mac Catalyst, tvOS, visionOS, watchOS) emit only `staticlib` and `ir`.
- `dylib` (`--emit dylib`) is a hot-reload image paired with a native `--export-rt` host built by the same Blood version.
- WebAssembly links (`exe`, `cdylib`; not `ir`) need `wasm32` Clang and `wasm-ld`; on macOS, `brew install llvm lld` or set `BLOOD_CC`/`BLOOD_WASM_LD`.
- See [`guide/ffi.md`](guide/ffi.md) for C library, Apple SDK and WebAssembly details, and [`windows-bootstrap.md`](windows-bootstrap.md) for Windows builds.

## Solace (`solace-x64`)

The `solace-native` branch layers three atomic commits on top of `origin/dev`:

1. **Target & PAL:** `solace-x64` (`std.os.Os.Solace` tag `4`, `@target` bit `16`), `Ffi.solace`, `BLOOD_SOLACE_LIBROOT`, `BLOOD_TEST_REMOTE`, canonical `std/rt/solace/solace_abi.c`, and `apps/solace-{hello,pal,cli}`.
2. **Clang-free native toolchain:** `std.os.self_path()` via `_get_next_image_info` and `std.os.physical_path()`, native `libLLVM` (`RTLD_*` & `TO.EmulatedTLS = true` for `*-unknown-solace`), direct `ld.lld` linking (`compiler/drive_core/toolchain/solace.blood`) auto-linking `libblood_solace_rt.a`, `-l:libroot.so`, and `--as-needed -l:libnetwork.so`, plus `std.sys.actions_dir` (`posix_spawn_file_actions_addchdir`).
3. **Sync & bundle tooling:** pure-Blood `apps/solace-sync` (`verify` and `bundle` with sorted `SHA256SUMS.txt`).

Native bundle layout (`/boot/home/.blood/toolchains/<ver>/`):

- `blood` — native Solace `x86_64` compiler ELF (`NEEDED: libroot.so`)
- `ld.lld` — native Solace LLD sibling (never resolved from relative `PATH` entries such as `.`)
- `lib/libLLVM.so.23.1`, symlink `lib/libLLVM.so -> libLLVM.so.23.1`, and `lib/libblood_solace_rt.a`
- `std-store/` — sealed natively on Solace with `blood build --std-store <tc_dir>/std-store`

Rebasing `solace-native` onto `origin/dev`:

- Keep a saved host Solace-capable compiler binary (for example `~/.blood/toolchains/solace-host-bootstrap`); future rebases onto `origin/dev` do not need a stage0 worktree unless upstream adds a new manifest field or `std.os.Os` / `Ffi` syntax the saved binary does not yet know.
- Run `blood run solace_sync.main -- verify --blood <host-bin> [--libroot <dir>] [--remote user@host]` after rebasing, and assemble release bundles with `blood run solace_sync.main -- bundle` (see [`apps/solace-sync/README.md`](../apps/solace-sync/README.md)).
