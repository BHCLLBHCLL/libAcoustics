#!/bin/bash
#
# Remove the libAcoustics build products.
#
#   ./cleanLibrary.sh        remove object files, dependencies and lnInclude
#   ./cleanLibrary.sh --all  also remove the installation and the index links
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

cd "$(dirname "$0")" || exit 1

( cd Sources/lib && ./wcleanAll )
( cd cfdBEM/app/surfaceNoise && wclean )

rm -rf Sources/lib/Make/linux* Sources/lib/lnInclude
rm -rf cfdBEM/app/surfaceNoise/Make/linux*

if [ "$1" = "--all" ] || [ "$1" = "-a" ]
then
    INSTALL="${FOAM_ACOUSTICS_DIR:-$HOME/OpenFOAM-14}"

    if [ -n "${FOAM_USER_LIBBIN:-}" ]
    then
        rm -f "$FOAM_USER_LIBBIN/libAcoustics.so"
    fi
    if [ -n "${FOAM_USER_APPBIN:-}" ]
    then
        rm -f "$FOAM_USER_APPBIN/surfaceNoise"
    fi

    rm -rf "$INSTALL"
    echo "removed $INSTALL and the index links"
fi

#
#END-OF-FILE
#
