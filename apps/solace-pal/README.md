# solace-pal (PAL smoke test + cross-target test subset)

Exercises the `solace-x64` PAL seams: per-thread TLS, contended Park/Wake,
`std.sys.Thread` create/join, `fails { Errno }` status_t translation,
create/write/read/stat/unlink/rmdir, directory listing (`getdents64`), clocks,
args/env, spawn + `Stream.Capture` (poll(2)+pipe Poller/Waker), signals and raw
poll. See `docs/design/blood-b2c-pal.md` in the Solace tree.

```sh
# Stage a narrow libroot-only directory (not inside the package).
mkdir -p /tmp/opencode/solace-libroot
cp <solace>/generated.x86_64/objects/haiku/x86_64/release/system/libroot/libroot.so \
   /tmp/opencode/solace-libroot/
BLOOD_SOLACE_LIBROOT=/tmp/opencode/solace-libroot \
  blood build --target solace-x64 apps/solace-pal -o /tmp/solace-pal
scp /tmp/solace-pal user@192.168.122.150:/tmp/solace-pal
ssh user@192.168.122.150 'unset LIBRARY_PATH; chmod +x /tmp/solace-pal; /tmp/solace-pal; echo rc=$?'
```

`argv[1]` selects a section: `tls`, `park`, `threads`, `errno`, `fs`, `fs_read`,
`clock`, `args`, `env`, `spawn`, `signal`, `poll`, `trap`, or `all` (default).
Each prints `ok <name>`; failures print `FAIL <detail>` and exit non-zero.

Cross-target `blood test` subset (builds a real Solace test batch and runs it over SSH):

```sh
BLOOD_NATIVE_TARGET=solace-x64 BLOOD_TEST_REMOTE=user@192.168.122.150 \
  BLOOD_SOLACE_LIBROOT=/tmp/opencode/solace-libroot \
  blood test apps/solace-pal/solace_pal_tests.blood --engine native
```
