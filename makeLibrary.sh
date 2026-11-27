#!/bin/bash
#
# Build libAcoustics (and the cfdBEM surfaceNoise utility) against
# openfoam.org OpenFOAM-14, install the result into
# ${FOAM_ACOUSTICS_DIR:-$HOME/OpenFOAM-14} and index it into the OpenFOAM
# user directories so that it is found by the standard environment.
#
# Environment overrides:
#   FOAM14_DIR           location of the OpenFOAM-14 installation
#   FFTW_ARCH_PATH       FFTW 3.x prefix (include/ and lib/)
#   FOAM_ACOUSTICS_DIR   installation prefix (default: $HOME/OpenFOAM-14)
#

# Locate an OpenFOAM-14 environment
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

if [ "${WM_PROJECT_VERSION:-}" != "14" ]
then
    echo "makeLibrary: no OpenFOAM-14 environment found." >&2
    echo "Set FOAM14_DIR or source \$WM_PROJECT_DIR/etc/bashrc first." >&2
    exit 1
fi

echo "Using OpenFOAM-$WM_PROJECT_VERSION from $WM_PROJECT_DIR"

# FFTW
if [ -z "${FFTW_ARCH_PATH:-}" ]
then
    for d in "$WM_THIRD_PARTY_DIR"/platforms/*/fftw-*
    do
        if [ -f "$d/include/fftw3.h" ]
        then
            FFTW_ARCH_PATH="$d"
            break
        fi
    done
fi

if [ -z "${FFTW_ARCH_PATH:-}" ] || [ ! -f "$FFTW_ARCH_PATH/include/fftw3.h" ]
then
    echo "makeLibrary: FFTW 3 headers not found." >&2
    echo "Set FFTW_ARCH_PATH to an FFTW installation prefix." >&2
    echo "For example: ThirdParty-14/platforms/linux64Gcc/fftw-3.3.10" >&2
    exit 1
fi

export FFTW_ARCH_PATH
echo "Using FFTW from $FFTW_ARCH_PATH"

# Installation directory
FOAM_ACOUSTICS_DIR="${FOAM_ACOUSTICS_DIR:-$HOME/OpenFOAM-14}"
USER_LIBBIN_ORIG="$FOAM_USER_LIBBIN"
USER_APPBIN_ORIG="$FOAM_USER_APPBIN"

export FOAM_USER_LIBBIN="$FOAM_ACOUSTICS_DIR/lib"
export FOAM_USER_APPBIN="$FOAM_ACOUSTICS_DIR/bin"
mkdir -p "$FOAM_USER_LIBBIN" "$FOAM_USER_APPBIN"

# Build
cd "$(dirname "$0")" || exit 1

echo "Building libAcoustics..."
( cd Sources/lib && ./wmakeAll ) || exit 1

echo "Building surfaceNoise..."
( cd cfdBEM/app/surfaceNoise && wmake ) || exit 1

# Index the build into the OpenFOAM user directories
FOAM_USER_LIBBIN="$USER_LIBBIN_ORIG" \
FOAM_USER_APPBIN="$USER_APPBIN_ORIG" \
FOAM_ACOUSTICS_DIR="$FOAM_ACOUSTICS_DIR" \
    ./indexLibrary.sh || exit 1

echo
echo "libAcoustics installed in $FOAM_ACOUSTICS_DIR"
echo "  library : $FOAM_ACOUSTICS_DIR/lib/libAcoustics.so"
echo "  utility : $FOAM_ACOUSTICS_DIR/bin/surfaceNoise"
echo
echo "Source $FOAM_ACOUSTICS_DIR/etc/config.sh, or source the OpenFOAM-14"
echo "bashrc, to put it on PATH and LD_LIBRARY_PATH."

#
#END-OF-FILE
#
