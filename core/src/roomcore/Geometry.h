#pragma once

#include "roomcore/Vec3.h"
#include "roomcore/Bands.h"
#include "roomcore/Material.h"
#include "roomcore/Bvh.h"

#include <array>
#include <string>
#include <utility>
#include <vector>

namespace rc
{
/** Role of a closed solid in the room.
    Shell    : the enclosure. Face normals point INTO the air (inward).
    Obstacle : a closed object inside the shell (seat, console). Normals point OUT into the air.
    Panel    : open, two-sided surfaces (baffle, thin partition). Both sides are active. */
enum class SolidRole { Shell, Obstacle, Panel };
const char* toString (SolidRole);

struct Face
{
    std::vector<int> indices;           // polygon, counter-clockwise around the air-side normal
    std::string name;
    std::string materialId;
    double scatteringOverride = -1.0;   // < 0 : use the material's scattering
};

struct Solid
{
    std::string name;
    SolidRole role = SolidRole::Obstacle;
    std::vector<Vec3> vertices;
    std::vector<Face> faces;
};

struct Scene
{
    std::vector<Solid> solids;
};

// ---- Builders ------------------------------------------------------------------------------
enum BoxFace { BoxFloor = 0, BoxCeiling, BoxLeft, BoxRight, BoxBack, BoxFront };

/** Axis-aligned box. materials[] indexed by BoxFace. */
Solid makeBox (const std::string& name, SolidRole role, Vec3 minCorner, Vec3 maxCorner,
               const std::array<std::string, 6>& materials);

/** Prism extruded along X from x0 to x1. `profile` holds (y, z) points of a simple polygon in
    either winding. One side face is created per profile edge (edge i joins point i and i+1).
    The two end caps can be split into several polygons (each a list of profile indices) so that
    e.g. a car side can be door (lower) + window (upper). Empty capParts = one polygon per cap. */
struct ExtrusionEdge { std::string name, materialId; };
struct CapPart { std::vector<int> profileIndices; std::string name, materialId; };
Solid makeExtrusionX (const std::string& name, SolidRole role,
                      const std::vector<std::pair<double, double>>& profileYZ, double x0, double x1,
                      const std::vector<ExtrusionEdge>& edges,
                      const std::vector<CapPart>& capPartsAtX0, const std::vector<CapPart>& capPartsAtX1);

/** Floor-plan prism extruded along Z from z0 to z1: `planXY` holds (x, y) points of a simple
    (possibly concave) polygon in either winding, e.g. an L-shaped bedroom. One wall face per plan
    edge (edge i joins point i and i+1), plus one floor (z0) and one ceiling (z1) polygon. */
Solid makeExtrusionZ (const std::string& name, SolidRole role,
                      const std::vector<std::pair<double, double>>& planXY, double z0, double z1,
                      const std::vector<ExtrusionEdge>& walls,
                      const ExtrusionEdge& floor, const ExtrusionEdge& ceiling);

/** Recess in a wall of a floor-plan room that reaches up to the ceiling (basement window well,
    soffit niche). It sits on plan edge `edge`, starts `offset` metres along the edge from its
    first point, is `width` wide, runs from `bottomZ` up to the ceiling and `depth` deep (outward,
    away from the room). Its ceiling is part of the room ceiling. */
struct WallNiche
{
    int edge = 0;
    double offset = 0, width = 0, bottomZ = 0, depth = 0;
    std::string name;
    std::string backMaterial, sideMaterial, sillMaterial;   // sill = bottom (ceiling niche) or head (floor niche)
    double topZ = 0;   // > 0: the niche rises from the FLOOR to topZ (door recess) and bottomZ is ignored;
                       // 0: it runs from bottomZ up to the ceiling (window well). depth = 0 makes a flush
                       // patch: only the back face, in the wall plane (e.g. a door flush with the wall)
};
Solid makeExtrusionZ (const std::string& name, SolidRole role,
                      const std::vector<std::pair<double, double>>& planXY, double z0, double z1,
                      const std::vector<ExtrusionEdge>& walls,
                      const ExtrusionEdge& floor, const ExtrusionEdge& ceiling,
                      const std::vector<WallNiche>& niches);

/** Newell normal (unnormalised; length = 2 * polygon area). */
Vec3 polygonNormal (const std::vector<Vec3>& poly);
Vec3 faceNormal (const Solid& s, const Face& f);
std::vector<Vec3> facePolygon (const Solid& s, const Face& f);
Vec3 polygonCentroid (const std::vector<Vec3>& poly);

/** Ear-clipping triangulation of a planar polygon; returns index triples into poly. */
std::vector<std::array<int, 3>> triangulatePolygon (const std::vector<Vec3>& poly);

/** Re-orient faces of a closed solid so normals point outward (ray-parity test), then flip them
    inward if role == Shell. Panels are left unchanged. */
void orientSolid (Solid& s);

/** Each undirected edge must be shared by exactly two faces with opposite direction. */
bool isWatertight (const Solid& s, std::string* report = nullptr);

/** Signed volume of a closed solid (positive if normals point outward). */
double signedVolume (const Solid& s);

void translateSolid (Solid& s, Vec3 offset);
/** Rotate every vertex about a vertical axis through `pivot` (counter-clockwise seen from above). */
void rotateSolidZ (Solid& s, Vec3 pivot, double angleDeg);

// ---- Acoustic mesh (what the simulators consume) ----------------------------------------------
struct Surface
{
    int solid = -1, face = -1;
    std::string name;
    Vec3 normal;                 // unit, air side
    double planeD = 0;           // plane: dot(normal, x) = planeD
    std::vector<Vec3> polygon;
    std::vector<int> triangles;  // indices into AcousticMesh::triangles
    double area = 0;
    bool twoSided = false;
    int materialIndex = -1;
    BandArray absorption {}, scattering {};
    BandArray specularAmplitude {};   // sqrt((1 - alpha)(1 - s)) per band
    // in-plane extents (bounding rectangle aligned with the longest polygon edge), used for the
    // finite-reflector diffraction correction of free-standing objects
    Vec3 axisU, axisV;
    double extentU = 0, extentV = 0;
    bool freeStanding = false;        // obstacle / panel face (edges free to diffract), not the shell
};

struct AcousticMesh
{
    std::vector<Surface> surfaces;
    std::vector<Triangle> triangles;
    Bvh bvh;
    double volume = 0;           // air volume (m^3)
    double totalArea = 0;        // m^2
    Vec3 boundsMin, boundsMax;

    bool isShoebox = false;      // single axis-aligned 6-face shell, no other solids
    std::array<int, 6> shoeboxWall {};   // surface index for walls x0, x1, y0, y1, z0, z1

    std::vector<std::string> warnings;

    /** True if p is inside the shell and outside every obstacle (ray parity on all closed solids). */
    bool isInsideAir (const Vec3& p) const;
};

AcousticMesh buildAcousticMesh (const Scene& scene, const std::vector<Material>& materials);
} // namespace rc
