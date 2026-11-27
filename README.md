libAcoustics - library for far-field noise computation. At current time contains 3 kind of far-field predictions:

1. **Curle analogy**

2. **Ffowcs Williams Hawkings analogy**

3. **CFD-BEM coupling**

The library is available for next OpenFOAM versions:

* OpenFOAM 3.0, 4.1 versions are stored in the master branch

* OpenFOAM+ v.1812 is in the digitef-dev-1812 branch of the repository

* OpenFOAM+ v.1912 is in the digitef-dev-1912 branch of the repository

* openfoam.org OpenFOAM-14 is in the port-of14 branch (this branch)

## OpenFOAM-14 (openfoam.org) build

This branch is ported from OpenFOAM.com v2412 to openfoam.org OpenFOAM-14.
The build, installation and indexing are done by one script:

    ./makeLibrary.sh

It builds Sources/lib and cfdBEM/app/surfaceNoise, installs them into
`${FOAM_ACOUSTICS_DIR:-$HOME/OpenFOAM-14}` and links them into
`$FOAM_USER_LIBBIN` / `$FOAM_USER_APPBIN` so that a normal OpenFOAM-14
environment finds them:

    source /home/ubuntu/programs/OpenFOAM-14/etc/bashrc
    # then in a case dictionary:
    #   foo { type FfowcsWilliamsHawkings; libs ("libAcoustics.so"); ... }

The OpenFOAM-14 port adds a backwards-compatible `sampledTriSurfaceMesh`
sampled-surface name, so dictionaries written for OpenFOAM.com keep working.

See [docs/OpenFOAM-14-port.md](docs/OpenFOAM-14-port.md) (Chinese) for the
complete list of API changes, the validation results and the case-dictionary
differences.

Useful scripts:

* `./makeLibrary.sh` - build, install and index
* `./indexLibrary.sh` - re-create the index links after moving the install
* `./cleanLibrary.sh` - remove build products (`--all`: also the install)

When using this library in your research, please cite next articles:

DOI: 10.1016/j.procs.2015.11.018

Epikhin, A., Evdokimov, I., Kraposhin, M., Kalugin, M., Strijhak, S. Development of a Dynamic Library for Computational Aeroacoustics Applications Using the OpenFOAM Open Source Package // Procedia Computer ScienceVolume 66, 2015, Pages 150-157
https://www.sciencedirect.com/science/article/pii/S1877050915033670
