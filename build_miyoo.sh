#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
DL="$ROOT/dl"
WORK="$ROOT/build_arm"
OUT="$ROOT/dist_arm"
JOBS="$(nproc)"

mkdir -p "$WORK" "$OUT"

# 1. Extract toolchain
TC_DIR="$WORK/gcc-arm-8.2-2018.08-x86_64-arm-linux-gnueabihf"
if [ ! -d "$TC_DIR" ]; then
    echo "[1/6] Extracting ARMv7 glibc 2.28 toolchain..."
    tar -xf "$DL/gcc-arm-8.2.tar.xz" -C "$WORK"
fi
export PATH="$TC_DIR/bin:$PATH"
arm-linux-gnueabihf-gcc --version | head -n 1

# 2. Extract zlib & Python
if [ ! -d "$WORK/zlib-1.3.1" ]; then
    echo "[2/6] Extracting zlib and Python 3.12.8..."
    tar -xf "$DL/zlib-1.3.1.tar.gz" -C "$WORK"
fi
if [ ! -d "$WORK/Python-3.12.8" ]; then
    tar -xf "$DL/Python-3.12.8.tar.xz" -C "$WORK"
fi

# 3. Build host Python 3.12 (required by CPython 3.12 cross-compile)
HOST_PY_PREFIX="$WORK/host-python"
if [ ! -x "$HOST_PY_PREFIX/bin/python3.12" ]; then
    echo "[3/6] Building host Python 3.12..."
    rm -rf "$WORK/build-host-py"
    mkdir -p "$WORK/build-host-py"
    cd "$WORK/build-host-py"
    py_cv_module__ssl=n/a py_cv_module__hashlib=n/a \
    "$WORK/Python-3.12.8/configure" \
        --prefix="$HOST_PY_PREFIX" \
        --disable-test-modules \
        --without-ensurepip >/dev/null
    make -j"$JOBS" >/dev/null
    make install >/dev/null
fi

# 4. Cross-compile zlib (static, PIC)
ZLIB_PREFIX="$WORK/arm-deps"
if [ ! -f "$ZLIB_PREFIX/lib/libz.a" ]; then
    echo "[4/6] Cross-compiling zlib for ARMv7..."
    cd "$WORK/zlib-1.3.1"
    make distclean >/dev/null 2>&1 || true
    CC=arm-linux-gnueabihf-gcc \
    AR=arm-linux-gnueabihf-ar \
    RANLIB=arm-linux-gnueabihf-ranlib \
    CFLAGS="-O2 -march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=hard -fPIC" \
    ./configure --prefix="$ZLIB_PREFIX" --static >/dev/null
    make -j"$JOBS" >/dev/null
    make install >/dev/null
fi

# 5. Cross-compile Python 3.12.8 for ARMv7
ARM_PY_PREFIX="$OUT/python3"
if [ ! -x "$ARM_PY_PREFIX/bin/python3.12" ]; then
    echo "[5/6] Cross-compiling Python 3.12.8 for ARMv7..."
    rm -rf "$WORK/build-arm-py"
    mkdir -p "$WORK/build-arm-py"
    cd "$WORK/build-arm-py"
    cat > config.site <<'EOF'
ac_cv_file__dev_ptmx=yes
ac_cv_file__dev_ptc=no
ac_cv_have_long_long_format=yes
EOF
    CONFIG_SITE="$WORK/build-arm-py/config.site" \
    PKG_CONFIG=false \
    py_cv_module__bz2=n/a \
    py_cv_module__lzma=n/a \
    py_cv_module_readline=n/a \
    py_cv_module__ssl=n/a \
    py_cv_module__hashlib=n/a \
    py_cv_module__sqlite3=n/a \
    py_cv_module__curses=n/a \
    py_cv_module__curses_panel=n/a \
    py_cv_module__dbm=n/a \
    py_cv_module__gdbm=n/a \
    py_cv_module__tkinter=n/a \
    py_cv_module__uuid=n/a \
    py_cv_module_nis=n/a \
    py_cv_module__ctypes=n/a \
    py_cv_module__blake2=n/a \
    CC=arm-linux-gnueabihf-gcc \
    CXX=arm-linux-gnueabihf-g++ \
    AR=arm-linux-gnueabihf-ar \
    RANLIB=arm-linux-gnueabihf-ranlib \
    READELF=arm-linux-gnueabihf-readelf \
    CFLAGS="-O2 -march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=hard -I$ZLIB_PREFIX/include" \
    LDFLAGS="-L$ZLIB_PREFIX/lib" \
    "$WORK/Python-3.12.8/configure" \
        --host=arm-linux-gnueabihf \
        --build="$(uname -m)-pc-linux-gnu" \
        --prefix="$ARM_PY_PREFIX" \
        --with-build-python="$HOST_PY_PREFIX/bin/python3.12" \
        --disable-ipv6 \
        --disable-test-modules \
        --without-ensurepip \
        --without-doc-strings \
        --enable-optimizations=no >/dev/null
    make -j"$JOBS" >/dev/null
    make install >/dev/null

    # Strip bloat from ARM Python install (keep it super small for SD card!)
    rm -rf "$ARM_PY_PREFIX/lib/python3.12/test" \
           "$ARM_PY_PREFIX/lib/python3.12/idlelib" \
           "$ARM_PY_PREFIX/lib/python3.12/tkinter" \
           "$ARM_PY_PREFIX/lib/python3.12/turtledemo" \
           "$ARM_PY_PREFIX/lib/python3.12/pydoc_data" \
           "$ARM_PY_PREFIX/lib/python3.12/ensurepip" \
           "$ARM_PY_PREFIX/lib/python3.12/lib2to3" \
           "$ARM_PY_PREFIX/lib/python3.12/config-"* \
           "$ARM_PY_PREFIX/share"
    find "$ARM_PY_PREFIX" -name "*.a" -delete
    find "$ARM_PY_PREFIX" -name "__pycache__" -exec rm -rf {} + 2>/dev/null || true
    arm-linux-gnueabihf-strip "$ARM_PY_PREFIX/bin/python3.12" || true
    find "$ARM_PY_PREFIX/lib/python3.12/lib-dynload" -name "*.so" -exec arm-linux-gnueabihf-strip {} + || true
fi

# 6. Cross-compile _pyxel_native.so for Miyoo Mini
echo "[6/6] Cross-compiling _pyxel_native.so for Miyoo Mini..."
PY_INC="$ARM_PY_PREFIX/include/python3.12"
arm-linux-gnueabihf-gcc -O2 -march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=hard \
    -DMIYOO_DEVICE -shared -fPIC \
    -I"$PY_INC" \
    "$ROOT/src/pyxel_native.c" \
    -o "$OUT/_pyxel_native.so" \
    -lm -lpthread
arm-linux-gnueabihf-strip "$OUT/_pyxel_native.so"

# Verify ARM ELF + glibc <= 2.28
echo "[VERIFY] Checking ELF headers and glibc ABI..."
python3 - "$ARM_PY_PREFIX/bin/python3.12" "$OUT/_pyxel_native.so" <<'PY'
import re, struct, subprocess, sys
for path in sys.argv[1:]:
    with open(path, 'rb') as f:
        h = f.read(52)
    kind, machine = struct.unpack_from('<HH', h, 16)
    flags = struct.unpack_from('<I', h, 36)[0]
    assert h[:6] == b'\x7fELF\x01\x01' and machine == 40 and (flags & 0x400), f"Bad ARM ELF: {path}"
    out = subprocess.check_output(['readelf', '--version-info', path], text=True)
    vers = [tuple(map(int, m.split('.'))) for m in re.findall(r'GLIBC_(\d+\.\d+(?:\.\d+)?)', out)]
    max_v = max(vers) if vers else (0, 0)
    print(f"  OK: {path} (ARM hard-float, max GLIBC={'.'.join(map(str, max_v))})")
    assert max_v <= (2, 28), f"ABI newer than glibc 2.28: {path} -> {max_v}"
PY
du -sh "$ARM_PY_PREFIX" "$OUT/_pyxel_native.so"
echo "=== ARMv7 BUILD COMPLETE ==="
