#!/bin/bash
#
# Index the libAcoustics installation in ${FOAM_ACOUSTICS_DIR:-$HOME/OpenFOAM-14}
# into the OpenFOAM-14 environment:
#
#   - libAcoustics.so  is linked into $FOAM_USER_LIBBIN
#   - surfaceNoise     is linked into $FOAM_USER_APPBIN
#   - etc/config.sh    is written for use outside a sourced OpenFOAM shell
#
# Both OpenFOAM user directories are already on LD_LIBRARY_PATH and PATH after
# sourcing $WM_PROJECT_DIR/etc/bashrc, so the links are all that is needed.
#

if [ "${WM_PROJECT_VERSION:-}" != "14" ]
then
    for d in \
        "${FOAM14_DIR:-}" \
        "$HOME/programs/OpenFOAM-14" \
        "$HOME/OpenFOAM/OpenFOAM-14" \
        "/opt/OpenFOAM/OpenFOAM-14" \
        "/usr/lib/openfoam/openfoam14"
    do
        if [ -n "$d" ] && [ -f "$d/etc/bashrc" ]
        then
            . "$d/etc/bashrc" >/dev/null 2>&1
            if [ "${WM_PROJECT_VERSION:-}" = "14" ]
            then
                break
            fi
        fi
    done
fi

INSTALL="${FOAM_ACOUSTICS_DIR:-$HOME/OpenFOAM-14}"
LIBBIN="${FOAM_USER_LIBBIN:-$INSTALL/lib}"
APPBIN="${FOAM_USER_APPBIN:-$INSTALL/bin}"

if [ ! -f "$INSTALL/lib/libAcoustics.so" ]
then
    echo "indexLibrary: $INSTALL/lib/libAcoustics.so not found." >&2
    echo "Build it first with ./makeLibrary.sh" >&2
    exit 1
fi

mkdir -p "$LIBBIN" "$APPBIN"

ln -sfn "$INSTALL/lib/libAcoustics.so" "$LIBBIN/libAcoustics.so"
echo "indexed $LIBBIN/libAcoustics.so -> $INSTALL/lib/libAcoustics.so"

if [ -f "$INSTALL/bin/surfaceNoise" ]
then
    ln -sfn "$INSTALL/bin/surfaceNoise" "$APPBIN/surfaceNoise"
    echo "indexed $APPBIN/surfaceNoise -> $INSTALL/bin/surfaceNoise"
fi

# Environment file for shells that do not source the OpenFOAM bashrc
mkdir -p "$INSTALL/etc"
cat > "$INSTALL/etc/config.sh" <<CONFIG
# Source this file to use the libAcoustics build installed in
# $INSTALL without sourcing the OpenFOAM-14 environment.
export LD_LIBRARY_PATH="$INSTALL/lib\${LD_LIBRARY_PATH:+:\$LD_LIBRARY_PATH}"
export PATH="$INSTALL/bin\${PATH:+:\$PATH}"
CONFIG

echo "wrote $INSTALL/etc/config.sh"

# Link the source tree so headers and tutorials are reachable from the install
REPO_DIR="$(cd "$(dirname "$0")" && pwd)"
ln -sfn "$REPO_DIR" "$INSTALL/src"
echo "indexed $INSTALL/src -> $REPO_DIR"

#
#END-OF-FILE
#
