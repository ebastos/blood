# solace-sync

Pure-Blood verification gate and reproducible native bundle assembler for the `solace-x64` target on `solace-native`.

## Commands

```sh
# Post-rebase verification gate on solace-native:
#   1. checks Solace anchor files exist
#   2. runs <blood> --all-errors check compiler/ std/ pkg/ apps/ (BLOOD_STD_STORE=0)
#   3. runs the Solace drift and invariant test suites
#   4. optionally cross-builds apps/solace-hello & apps/solace-pal (--libroot)
#      and runs apps/solace-pal/solace_pal_tests.blood over SSH (--remote)
blood run solace_sync.main -- verify \
  --blood ~/.blood/toolchains/solace-host-bootstrap \
  --libroot /tmp/opencode/solace-libroot \
  --remote user@192.168.122.150

# Assemble a self-contained native Solace bundle with sorted SHA256SUMS.txt:
blood run solace_sync.main -- bundle \
  --blood-bin /tmp/solace-blood-bundle/blood \
  --llvm-dist /tmp/solace-llvm23/dist \
  --std-store /path/to/std-store \
  --out /tmp/solace-bundle-verified
```

## Bundle layout

```text
<tc_dir>/
  blood                      # native Solace x86_64 Blood compiler ELF
  ld.lld                     # native Solace LLD ELF (sibling of blood)
  lib/
    libLLVM.so.23.1          # LLVM 23.1 dylib (TO.EmulatedTLS = true for *-unknown-solace)
    libLLVM.so -> libLLVM.so.23.1
    libblood_solace_rt.a     # built from std/rt/solace/solace_abi.c
  std-store/                 # optional; sealed on Solace with `blood build --std-store`
  SHA256SUMS.txt             # sorted lowercase SHA-256 digests of regular bundle files
```
