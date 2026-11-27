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

\*---------------------------------------------------------------------------*/

#include "gmshSurfaceWriter.H"

#include "OFstream.H"
#include "OSspecific.H"
#include "addToRunTimeSelectionTable.H"

// * * * * * * * * * * * * * * Static Data Members * * * * * * * * * * * * * //

namespace Foam
{
namespace surfaceWriters
{
    defineTypeNameAndDebug(gmshSurfaceWriter, 0);
    addToRunTimeSelectionTable(surfaceWriter, gmshSurfaceWriter, word);
    addToRunTimeSelectionTable(surfaceWriter, gmshSurfaceWriter, dict);
}
}


// * * * * * * * * * * * * * Private Member Functions  * * * * * * * * * * * //

void Foam::surfaceWriters::gmshSurfaceWriter::writeGeometry
(
    Ostream& os,
    const pointField& points,
    const faceList& faces
)
{
    // Header
    os
        << "$MeshFormat" << nl
        << "2.2 0 " << int(sizeof(double)) << nl
        << "$EndMeshFormat" << nl;

    // Write vertex coords
    os
        << "$Nodes " << nl
        << points.size() << nl;
    forAll(points, pointI)
    {
        const point& pt = points[pointI];
        os  << pointI + 1 << ' '
            << float(pt.x()) << ' '
            << float(pt.y()) << ' '
            << float(pt.z()) << nl;
    }
    os  << "$EndNodes" << nl;


    // Write faces
    label nNodes = 0;
    forAll(faces, faceI)
    {
        nNodes += faces[faceI].size();
    }

    os
        << "$Elements" << nl
        << faces.size() << nl;

    forAll(faces, faceI)
    {
        const face& f = faces[faceI];

        os  << faceI + 1 << " 2 2 0 0 ";

        forAll(f, fp)
        {
            os << f[fp] + 1 << ' ';
        }
        os  << nl;
    }

    os  << "$EndElements" << nl;
}


void Foam::surfaceWriters::gmshSurfaceWriter::writeData
(
    Ostream& os,
    const Field<scalar>& values
)
{
    os
        << "1" << nl            // how many field components
        << values.size() << nl // number of entities (nodes or elements)
        << "0" << nl;

    forAll(values, elemI)
    {
        os  << elemI + 1 << ' '
            << float(values[elemI])
            << nl;
    }
}


void Foam::surfaceWriters::gmshSurfaceWriter::writeData
(
    Ostream& os,
    const Field<label>& values
)
{
    os
        << "1" << nl            // how many field components
        << values.size() << nl // number of entities (nodes or elements)
        << "0" << nl;

    forAll(values, elemI)
    {
        os  << elemI + 1 << ' '
            << label(values[elemI])
            << nl;
    }
}


void Foam::surfaceWriters::gmshSurfaceWriter::writeData
(
    Ostream& os,
    const Field<vector>& values
)
{
    os
        << "3" << nl            // how many field components
        << values.size() << nl // number of entities (nodes or elements)
        << "0" << nl;

    forAll(values, elemI)
    {
        const vector& v = values[elemI];
        os  << elemI + 1 << ' '
            << float(v[0]) << ' ' << float(v[1]) << ' ' << float(v[2])
            << nl;
    }
}


void Foam::surfaceWriters::gmshSurfaceWriter::writeData
(
    Ostream& os,
    const Field<sphericalTensor>& values
)
{
    os
        << "1" << nl            // how many field components
        << values.size() << nl // number of entities (nodes or elements)
        << "0" << nl;

    forAll(values, elemI)
    {
        const sphericalTensor& v = values[elemI];
        os  << elemI + 1 << ' '
            << float(v[0])
            << nl;
    }
}


void Foam::surfaceWriters::gmshSurfaceWriter::writeData
(
    Ostream& os,
    const Field<symmTensor>& values
)
{
    os
        << "6" << nl            // how many field components
        << values.size() << nl // number of entities (nodes or elements)
        << "0" << nl;

    forAll(values, elemI)
    {
        const symmTensor& v = values[elemI];
        os  << elemI + 1 << ' '
            << float(v[0]) << ' ' << float(v[1]) << ' ' << float(v[2])
            << ' '
            << float(v[3]) << ' ' << float(v[4]) << ' ' << float(v[5])
            << nl;
    }
}


void Foam::surfaceWriters::gmshSurfaceWriter::writeData
(
    Ostream& os,
    const Field<tensor>& values
)
{
    os
        << "9" << nl            // how many field components
        << values.size() << nl // number of entities (nodes or elements)
        << "0" << nl;

    forAll(values, elemI)
    {
        const tensor& v = values[elemI];
        os  << elemI + 1 << ' '
            << float(v[0]) << ' ' << float(v[1]) << ' ' << float(v[2])
            << ' '
            << float(v[3]) << ' ' << float(v[4]) << ' ' << float(v[5])
            << ' '
            << float(v[6]) << ' ' << float(v[7]) << ' ' << float(v[8])
            << nl;
    }
}


// * * * * * * * * * * * * * * * * Destructor  * * * * * * * * * * * * * * * //

Foam::surfaceWriters::gmshSurfaceWriter::~gmshSurfaceWriter()
{}


// * * * * * * * * * * * * * * * Member Functions  * * * * * * * * * * * * * //

void Foam::surfaceWriters::gmshSurfaceWriter::write
(
    const fileName& outputDir,
    const fileName& surfaceName,
    const pointField& points,
    const faceList& faces,
    const wordList& fieldNames,
    const bool writePointValues
    #define FieldTypeValuesConstArg(Type, nullArg) \
        , const UPtrList<const Field<Type>>& field##Type##Values
    FOR_ALL_FIELD_TYPES(FieldTypeValuesConstArg)
    #undef FieldTypeValuesConstArg
) const
{
    if (!isDir(outputDir))
    {
        mkDir(outputDir);
    }

    // Geometry-only file, kept at the location used before the port
    // (<outputDir>/<surfaceName>.msh)
    {
        OFstream os(outputDir/surfaceName + ".msh");
        writeGeometry(os, points, faces);
    }

    // One file per field: <outputDir>/<fieldName>_<surfaceName>.msh
    forAll(fieldNames, fieldi)
    {
        #define WriteTypeValues(Type, nullArg)                                 \
            if (field##Type##Values.set(fieldi))                               \
            {                                                                  \
                OFstream os                                                    \
                (                                                              \
                    outputDir/fieldNames[fieldi] + "_" + surfaceName + ".msh"  \
                );                                                             \
                                                                               \
                writeGeometry(os, points, faces);                              \
                                                                               \
                os  << (writePointValues ? "$NodeData" : "$ElementData")       \
                    << nl;                                                     \
                                                                               \
                os  << "1" << nl                                               \
                    << "node_data" << nl;                                      \
                                                                               \
                os  << "1" << nl                                               \
                    << "0" << nl;                                              \
                                                                               \
                os  << "4" << nl                                               \
                    << "0" << nl;                                              \
                                                                               \
                writeData(os, field##Type##Values[fieldi]);                    \
                                                                               \
                os  << (writePointValues ? "$EndNodeData" : "$EndElementData")\
                    << nl;                                                     \
            }
        FOR_ALL_FIELD_TYPES(WriteTypeValues);
        #undef WriteTypeValues
    }
}


// ************************************************************************* //
