# solace-cli

B3 cross-target CLI smoke program (`docs/design/blood-b3-compiler.md` in the
Solace tree). One small CLI (args/env/fs/fs_read/clock/text formatting), built
for both the host Linux target and `solace-x64` so outputs can be diffed:

```sh
# Solace: point BLOOD_SOLACE_LIBROOT at a directory containing libroot.so, then cross-build
mkdir -p /tmp/opencode/solace-libroot
cp <solace>/generated.x86_64/objects/haiku/x86_64/release/system/libroot/libroot.so /tmp/opencode/solace-libroot/
BLOOD_SOLACE_LIBROOT=/tmp/opencode/solace-libroot \
  /tmp/opencode/blood-new build --target solace-x64 apps/solace-cli -o /tmp/opencode/solace-cli
scp /tmp/opencode/solace-cli user@192.168.122.150:/tmp/ && ssh user@192.168.122.150 'unset LIBRARY_PATH; /tmp/solace-cli /tmp/solace-cli-fixture'

# Host twin: apps/solace-cli-host builds the same main.blood for Linux
/tmp/opencode/blood-new build apps/solace-cli-host -o /tmp/opencode/solace-cli-host-bin
```

`solace_abi.c` is a copy of `apps/solace-pal/solace_abi.c` (per-thread emutls +
Linux-to-Haiku libc translations) until the shim moves into a shared sysroot.
