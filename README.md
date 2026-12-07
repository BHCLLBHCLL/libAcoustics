

libAcoustics - library for far-field noise computation. At current time contains 3 kind of far-field predictions:

1. **Curle analogy**

2. **Ffowcs Williams Hawkings analogy**

3. **CFD-BEM coupling** 

The library is available for next OpenFOAM versions:

* OpenFOAM 3.0, 4.1 versions are stored in the master branch

* OpenFOAM+ v.1812 is in the digitef-dev-1812 branch of the repository

* OpenFOAM+ v.1912 is in the digitef-dev-1912 branch of the repository

Hardware notes for the in-situ FWH run are separate chapters and do not revise each other: [docs/performance-fwh-2026-12-07.md](docs/performance-fwh-2026-12-07.md) (FWH cost) and [docs/performance-hw-2026-12-08.md](docs/performance-hw-2026-12-08.md) (2026-12-08 host utilisation; also `libAcoustics_analysis.md` §18).

When using this library in your research, please cite next articles:

DOI: 10.1016/j.procs.2015.11.018 
 
Epikhin, A., Evdokimov, I., Kraposhin, M., Kalugin, M., Strijhak, S. Development of a Dynamic Library for Computational Aeroacoustics Applications Using the OpenFOAM Open Source Package // Procedia Computer ScienceVolume 66, 2015, Pages 150-157
https://www.sciencedirect.com/science/article/pii/S1877050915033670

