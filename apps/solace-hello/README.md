# solace-hello (B1 smoke test)

Minimal `solace-x64` program for milestone B1: prints two lines through
`std.sys.Stdio` (buffered stdout + Blood's allocator/TLS) and exits 0.

```sh
# 1. Stage a narrow libroot-only directory outside the package.
mkdir -p /tmp/opencode/solace-libroot
cp <solace>/generated.x86_64/objects/haiku/x86_64/release/system/libroot/libroot.so \
   /tmp/opencode/solace-libroot/

# 2. Cross-build from Linux (compiler built from this branch).
BLOOD_SOLACE_LIBROOT=/tmp/opencode/solace-libroot \
  blood build --target solace-x64 apps/solace-hello -o /tmp/solace-hello

# 3. Run on solace-build.
scp /tmp/solace-hello user@192.168.122.150:/tmp/solace-hello
ssh user@192.168.122.150 'unset LIBRARY_PATH; chmod +x /tmp/solace-hello; /tmp/solace-hello; echo rc=$?'
```

`solace_abi.c` supplies the Haiku ABI marker globals, `__emutls_get_address`
(clang `-femulated-tls`), and Linux-shaped libc shims (`__errno_location`,
`getauxval`, `syscall`) that Solace libroot does not export.
