/*---------------------------------------------------------------------------*\
  Compatibility for the OpenFOAM Windows runtime.

  GCC 13 MinGW <iostream> emits an undefined reference to
  std::ios_base_library_init. The win64Mingw OpenFOAM package ships the
  GCC 7 libstdc++, which does not export that symbol, and LoadLibrary then
  fails. The definition below keeps the reference inside this DLL.
  Iostream objects are still constructed by the libstdc++ that is loaded
  with the OpenFOAM libraries.

  On Linux (and on any libstdc++ that defines the symbol itself) this
  definition is not built: a second definition in a shared library could
  interpose the libstdc++ initialiser.
\*---------------------------------------------------------------------------*/

#if defined(_WIN32) || defined(__MINGW32__) || defined(__MINGW64__)

namespace std
{

void ios_base_library_init()
{}

}

#endif

// ************************************************************************* //
