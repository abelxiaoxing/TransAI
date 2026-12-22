#!/usr/bin/env bash
# Package a built Linux TransAI tree into both:
#   1. A self-contained AppImage:  <out_dir>/TransAI-<tag>-linux-x86_64.AppImage
#   2. A self-contained tarball:   <out_dir>/TransAI-<tag>-linux-x86_64.tar.gz
#
# Both bundles embed the Qt 6 runtime, required QML modules/plugins, bundled
# PP-OCR models, and third-party license texts so users on Ubuntu 24.04+,
# Debian, Fedora, Arch, etc. can run without installing Qt 6.9.
#
# Usage:
#   scripts/linux-package.sh \
#     --build-dir build-linux \
#     --qt-prefix /opt/Qt/6.9.2/gcc_64 \
#     --tag v1.0.0 \
#     --out-dir dist \
#     [--smoke-test]

set -euo pipefail

BUILD_DIR=""
QT_PREFIX=""
TAG="v1.0.0"
OUT_DIR="dist"
SMOKE_TEST=0

while [[ $# -gt 0 ]]; do
    case "$1" in
        --build-dir) BUILD_DIR="$2"; shift 2 ;;
        --qt-prefix) QT_PREFIX="$2"; shift 2 ;;
        --tag) TAG="$2"; shift 2 ;;
        --out-dir) OUT_DIR="$2"; shift 2 ;;
        --smoke-test) SMOKE_TEST=1; shift ;;
        *) echo "Unknown argument: $1" >&2; exit 2 ;;
    esac
done

if [[ -z "$BUILD_DIR" || ! -d "$BUILD_DIR" ]]; then
    echo "Error: --build-dir is required and must exist" >&2
    exit 1
fi
if [[ -z "$QT_PREFIX" || ! -d "$QT_PREFIX/lib" ]]; then
    echo "Error: --qt-prefix is required and must contain lib/" >&2
    exit 1
fi
if ! command -v patchelf >/dev/null 2>&1; then
    echo "Error: patchelf is required for self-contained Linux packaging" >&2
    exit 1
fi

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="$(mkdir -p "$OUT_DIR" && cd "$OUT_DIR" && pwd)"
WORK_DIR="$(mktemp -d)"
trap 'rm -rf "$WORK_DIR"' EXIT

PKG_NAME="TransAI-${TAG}-linux-x86_64"
APPDIR="$WORK_DIR/AppDir"
PREFIX="$APPDIR/usr"

echo "[1/6] Installing build output into staging AppDir..."
cmake --install "$BUILD_DIR" --prefix "$PREFIX"

if [[ ! -x "$PREFIX/bin/TransAI" ]]; then
    echo "Error: installed binary not found at $PREFIX/bin/TransAI" >&2
    exit 1
fi

mkdir -p "$PREFIX/lib" "$PREFIX/plugins" "$PREFIX/qml"

echo "[2/6] Deploying Qt plugins and QML modules from $QT_PREFIX..."
copy_plugin_dir() {
    local sub="$1"
    if [[ -d "$QT_PREFIX/plugins/$sub" ]]; then
        mkdir -p "$PREFIX/plugins/$sub"
        cp -a "$QT_PREFIX/plugins/$sub/." "$PREFIX/plugins/$sub/"
    fi
}

# Platform backends (X11 + Wayland + offscreen for headless checks)
mkdir -p "$PREFIX/plugins/platforms"
for plat in libqxcb.so libqwayland-generic.so libqwayland-egl.so libqoffscreen.so; do
    if [[ -f "$QT_PREFIX/plugins/platforms/$plat" ]]; then
        cp -a "$QT_PREFIX/plugins/platforms/$plat" "$PREFIX/plugins/platforms/"
    fi
done
copy_plugin_dir "xcbglintegrations"
copy_plugin_dir "wayland-decoration-client"
copy_plugin_dir "wayland-graphics-integration-client"
copy_plugin_dir "wayland-shell-integration"
copy_plugin_dir "platforminputcontexts"
copy_plugin_dir "platformthemes"
copy_plugin_dir "tls"
copy_plugin_dir "networkinformation"
copy_plugin_dir "iconengines"

mkdir -p "$PREFIX/plugins/imageformats"
for img in libqjpeg.so libqpng.so libqico.so libqgif.so libqsvg.so; do
    if [[ -f "$QT_PREFIX/plugins/imageformats/$img" ]]; then
        cp -a "$QT_PREFIX/plugins/imageformats/$img" "$PREFIX/plugins/imageformats/"
    fi
done

copy_qml_module() {
    local rel="$1"
    if [[ -d "$QT_PREFIX/qml/$rel" ]]; then
        mkdir -p "$PREFIX/qml/$(dirname "$rel")"
        cp -a "$QT_PREFIX/qml/$rel" "$PREFIX/qml/$rel"
    fi
}

copy_qml_module "QtQml"
copy_qml_module "Qt/labs/platform"
mkdir -p "$PREFIX/qml/QtQuick"
for item in qmldir libqtquick2plugin.so plugins.qmltypes Window Layouts Templates Effects; do
    if [[ -e "$QT_PREFIX/qml/QtQuick/$item" ]]; then
        cp -a "$QT_PREFIX/qml/QtQuick/$item" "$PREFIX/qml/QtQuick/"
    fi
done
mkdir -p "$PREFIX/qml/QtQuick/Controls"
for item in qmldir libqtquickcontrols2plugin.so plugins.qmltypes Basic Material impl; do
    if [[ -e "$QT_PREFIX/qml/QtQuick/Controls/$item" ]]; then
        cp -a "$QT_PREFIX/qml/QtQuick/Controls/$item" "$PREFIX/qml/QtQuick/Controls/"
    fi
done

# Drop QML debug/cache artifacts not needed at runtime.
find "$PREFIX/qml" "$PREFIX/plugins" -type f \( -name "*.debug" -o -name "*.a" \) -delete

echo "[3/6] Resolving and bundling Qt/ICU/OpenMP shared libraries..."
copy_soname_from_qt() {
    local soname="$1"
    local src="$QT_PREFIX/lib/$soname"
    if [[ ! -e "$src" ]]; then
        return 1
    fi
    local real_path
    real_path="$(readlink -f "$src")"
    local real_name
    real_name="$(basename "$real_path")"
    if [[ ! -e "$PREFIX/lib/$real_name" ]]; then
        cp -L "$real_path" "$PREFIX/lib/$real_name"
    fi
    if [[ "$soname" != "$real_name" && ! -e "$PREFIX/lib/$soname" ]]; then
        ln -sf "$real_name" "$PREFIX/lib/$soname"
    fi
    return 0
}

# Iteratively scan TransAI + all staged plugins/qml/libs and pull every NEEDED
# library that resides in $QT_PREFIX/lib (Qt6 + bundled ICU). System libraries
# (glibc, libGL, libX11, libdbus, libsecret, libstdc++, etc.) intentionally
# stay provided by the host distribution.
changed=1
while [[ "$changed" -eq 1 ]]; do
    changed=0
    while IFS= read -r -d '' elf; do
        while IFS= read -r needed; do
            [[ -z "$needed" ]] && continue
            if [[ -e "$QT_PREFIX/lib/$needed" && ! -e "$PREFIX/lib/$needed" ]]; then
                if copy_soname_from_qt "$needed"; then
                    changed=1
                fi
            fi
        done < <(readelf -d "$elf" 2>/dev/null | sed -n 's/.*Shared library: \[\(.*\)\].*/\1/p')
    done < <(find "$PREFIX/bin" "$PREFIX/lib" "$PREFIX/plugins" "$PREFIX/qml" -type f \( -name "*.so*" -o -name "TransAI" \) -print0)
done

# Bundle libgomp only if TransAI links OpenMP (keeps OCR multi-threaded even on
# minimal distros that lack libgomp1).
if readelf -d "$PREFIX/bin/TransAI" 2>/dev/null | grep -q 'libgomp\.so\.1'; then
    gomp_path="$(ldconfig -p | awk '/libgomp\.so\.1 .*x86-64/{print $NF; exit}')"
    if [[ -n "$gomp_path" && -e "$gomp_path" ]]; then
        cp -L "$gomp_path" "$PREFIX/lib/libgomp.so.1"
    fi
fi

echo "[4/6] Patching ELF RPATHs and writing qt.conf..."
cat > "$PREFIX/bin/qt.conf" <<'EOF'
[Paths]
Prefix = ..
Plugins = plugins
QmlImports = qml
EOF

patchelf --set-rpath '$ORIGIN/../lib' "$PREFIX/bin/TransAI"
while IFS= read -r -d '' lib; do
    patchelf --set-rpath '$ORIGIN' "$lib" 2>/dev/null || true
done < <(find "$PREFIX/lib" -type f -name "*.so*" -print0)

while IFS= read -r -d '' mod; do
    rel_dir="$(python3 -c 'import os,sys; print(os.path.relpath(sys.argv[1], os.path.dirname(sys.argv[2])))' "$PREFIX/lib" "$mod")"
    patchelf --set-rpath "\$ORIGIN/$rel_dir:\$ORIGIN" "$mod" 2>/dev/null || true
done < <(find "$PREFIX/plugins" "$PREFIX/qml" -type f -name "*.so*" -print0)

# Verify no unresolved Qt/ICU symbols remain when QT_PREFIX is hidden.
if env -i PATH=/usr/bin:/bin ldd "$PREFIX/bin/TransAI" | grep -E 'not found'; then
    echo "Error: unresolved shared libraries in $PREFIX/bin/TransAI" >&2
    exit 1
fi

echo "[5/6] Creating self-contained tarball..."
TAR_STAGE="$WORK_DIR/$PKG_NAME"
cp -a "$PREFIX" "$TAR_STAGE"
cat > "$TAR_STAGE/README.txt" <<EOF
TransAI ${TAG} — Linux x86_64 (Self-contained)

Run:
  ./bin/TransAI

This archive bundles the Qt 6 runtime, QML modules, PP-OCR offline models
(share/TransAI/ocr/models), and third-party license texts
(share/TransAI/licenses). No separate Qt installation is required.
EOF

TAR_PATH="$OUT_DIR/${PKG_NAME}.tar.gz"
tar -czf "$TAR_PATH" -C "$WORK_DIR" "$PKG_NAME"
echo "Created: $TAR_PATH ($(du -h "$TAR_PATH" | cut -f1))"

echo "[6/6] Building AppImage..."
cat > "$APPDIR/AppRun" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
export QT_PLUGIN_PATH="$HERE/usr/plugins"
export QML2_IMPORT_PATH="$HERE/usr/qml"
export QML_IMPORT_PATH="$HERE/usr/qml"
exec "$HERE/usr/bin/TransAI" "$@"
EOF
chmod +x "$APPDIR/AppRun"

cat > "$APPDIR/transai.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=TransAI
Comment=AI translation utility (selection & screenshot translation)
Exec=TransAI
Icon=transai
Categories=Utility;
Terminal=false
StartupWMClass=TransAI
EOF
mkdir -p "$PREFIX/share/applications" "$PREFIX/share/icons/hicolor/256x256/apps"
cp "$APPDIR/transai.desktop" "$PREFIX/share/applications/transai.desktop"
cp "$REPO_ROOT/res/logo/logo.png" "$APPDIR/transai.png"
cp "$REPO_ROOT/res/logo/logo.png" "$APPDIR/.DirIcon"
cp "$REPO_ROOT/res/logo/logo.png" "$PREFIX/share/icons/hicolor/256x256/apps/transai.png"

APPIMAGE_PATH="$OUT_DIR/${PKG_NAME}.AppImage"
if command -v appimagetool >/dev/null 2>&1; then
    RUNTIME_ARGS=()
    if [[ -n "${APPIMAGE_RUNTIME_FILE:-}" && -f "${APPIMAGE_RUNTIME_FILE}" ]]; then
        RUNTIME_ARGS=(--runtime-file "${APPIMAGE_RUNTIME_FILE}")
    elif [[ -f /usr/local/share/appimage/runtime-x86_64 ]]; then
        RUNTIME_ARGS=(--runtime-file /usr/local/share/appimage/runtime-x86_64)
    fi
    ARCH=x86_64 appimagetool --appimage-extract-and-run --no-appstream "${RUNTIME_ARGS[@]}" "$APPDIR" "$APPIMAGE_PATH"
    chmod +x "$APPIMAGE_PATH"
    echo "Created: $APPIMAGE_PATH ($(du -h "$APPIMAGE_PATH" | cut -f1))"
else
    echo "Error: appimagetool not found on PATH" >&2
    exit 1
fi

if [[ "$SMOKE_TEST" -eq 1 ]]; then
    echo "[Smoke] Testing extracted tarball and AppImage without system Qt..."
    SMOKE_DIR="$WORK_DIR/smoke"
    mkdir -p "$SMOKE_DIR"
    tar -xzf "$TAR_PATH" -C "$SMOKE_DIR"

    run_smoke() {
        local label="$1"
        shift
        local err_log="$WORK_DIR/smoke-${label}.err"
        local home_dir="$WORK_DIR/home-${label}"
        local xdg_rt="$WORK_DIR/rt-${label}"
        mkdir -p "$home_dir" "$xdg_rt"
        chmod 700 "$xdg_rt"

        env -i \
            HOME="$home_dir" \
            XDG_RUNTIME_DIR="$xdg_rt" \
            PATH=/usr/bin:/bin \
            QT_QPA_PLATFORM=offscreen \
            QT_QUICK_BACKEND=software \
            QT_FORCE_STDERR_LOGGING=1 \
            timeout 25 "$@" --background > /dev/null 2> "$err_log" &
        local pid=$!
        sleep 4
        env -i \
            HOME="$home_dir" \
            XDG_RUNTIME_DIR="$xdg_rt" \
            PATH=/usr/bin:/bin \
            QT_QPA_PLATFORM=offscreen \
            QT_QUICK_BACKEND=software \
            timeout 12 "$@" --translate-selection
        local status=$?
        kill "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true

        if [[ "$status" -ne 0 ]]; then
            echo "Smoke [$label] failed: command forwarding exited $status" >&2
            cat "$err_log" >&2
            exit 1
        fi
        if grep -Eq 'is not defined|TypeError|ReferenceError|Unable to assign|Cannot assign|failed to load component|is not a type|qrc:/qml/.*\.qml:[0-9]+:' "$err_log"; then
            echo "Smoke [$label] failed: QML runtime error detected" >&2
            cat "$err_log" >&2
            exit 1
        fi
        echo "Smoke [$label] passed!"
    }

    run_smoke "tarball" "$SMOKE_DIR/$PKG_NAME/bin/TransAI"
    run_smoke "appimage" "$APPIMAGE_PATH" --appimage-extract-and-run
fi
