/*---------------------------------------------------------------------------*\
  =========                 |
  \\      /  F ield         | OpenFOAM: The Open Source CFD Toolbox
   \\    /   O peration     | Website:  https://openfoam.org
    \\  /    A nd           | Copyright (C) 2011-2026 OpenFOAM Foundation
     \\/     M anipulation  |
-------------------------------------------------------------------------------
License
    This file is part of OpenFOAM.

    OpenFOAM is free software: you can redistribute it and/or modify it
    under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    OpenFOAM is distributed in the hope that it will be useful, but WITHOUT
    ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
    FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
    for more details.

    You should have received a copy of the GNU General Public License
    along with OpenFOAM.  If not, see <http://www.gnu.org/licenses/>.

Class
    Foam::sampledSurfaces::sampledTriSurfaceMesh

Description
    Backwards-compatible name for the OpenFOAM-14 sampledSurfaces::triSurface.

    OpenFOAM.com (v2412 and earlier) called this sampled surface
    "sampledTriSurfaceMesh"; openfoam.org calls it "triSurface".  Registering
    the old name lets existing libAcoustics case dictionaries run unchanged.

SourceFiles
    sampledTriSurfaceMeshCompat.C

\*---------------------------------------------------------------------------*/

#include "sampledTriSurface.H"
#include "addToRunTimeSelectionTable.H"

// * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * //

namespace Foam
{
namespace sampledSurfaces
{

/*---------------------------------------------------------------------------*\
              Class sampledTriSurfaceMesh Declaration
\*---------------------------------------------------------------------------*/

class sampledTriSurfaceMesh
:
    public triSurface
{
public:

    //- Runtime type information
    TypeName("sampledTriSurfaceMesh");


    // Constructors

        //- Construct from dictionary
        sampledTriSurfaceMesh
        (
            const word& name,
            const polyMesh& mesh,
            const dictionary& dict
        )
        :
            triSurface(name, mesh, dict)
        {}


    //- Destructor
    virtual ~sampledTriSurfaceMesh()
    {}
};


// * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * //

defineTypeNameAndDebug(sampledTriSurfaceMesh, 0);
addToRunTimeSelectionTable(sampledSurface, sampledTriSurfaceMesh, word);

} // End namespace sampledSurfaces
} // End namespace Foam

// ************************************************************************* //
