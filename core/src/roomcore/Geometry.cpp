#include "roomcore/Geometry.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

namespace rc
{
const char* toString (SolidRole r)
{
    switch (r)
    {
        case SolidRole::Shell:    return "shell";
        case SolidRole::Obstacle: return "obstacle";
        case SolidRole::Panel:    return "panel";
    }
    return "?";
}

// ---- polygon helpers ------------------------------------------------------------------------
Vec3 polygonNormal (const std::vector<Vec3>& poly)
{
    Vec3 n;
    const size_t m = poly.size();
    for (size_t i = 0; i < m; ++i)
    {
        const Vec3& a = poly[i];
        const Vec3& b = poly[(i + 1) % m];
        n.x += (a.y - b.y) * (a.z + b.z);
        n.y += (a.z - b.z) * (a.x + b.x);
        n.z += (a.x - b.x) * (a.y + b.y);
    }
    return n;
}

std::vector<Vec3> facePolygon (const Solid& s, const Face& f)
{
    std::vector<Vec3> p;
    p.reserve (f.indices.size());
    for (int i : f.indices)
        if (i >= 0 && i < (int) s.vertices.size())
            p.push_back (s.vertices[(size_t) i]);
    return p;
}

Vec3 faceNormal (const Solid& s, const Face& f) { return polygonNormal (facePolygon (s, f)); }

Vec3 polygonCentroid (const std::vector<Vec3>& poly)
{
    // area-weighted centroid via fan triangulation (robust for non-convex planar polygons)
    if (poly.size() < 3)
    {
        Vec3 c;
        for (auto& p : poly) c += p;
        return poly.empty() ? c : c / (double) poly.size();
    }
    const Vec3 n = normalize (polygonNormal (poly));
    Vec3 acc;
    double area = 0;
    for (size_t i = 1; i + 1 < poly.size(); ++i)
    {
        const double a = 0.5 * dot (cross (poly[i] - poly[0], poly[i + 1] - poly[0]), n);
        acc += (poly[0] + poly[i] + poly[i + 1]) * (a / 3.0);
        area += a;
    }
    if (std::abs (area) < 1e-12)
    {
        Vec3 c;
        for (auto& p : poly) c += p;
        return c / (double) poly.size();
    }
    return acc / area;
}

std::vector<std::array<int, 3>> triangulatePolygon (const std::vector<Vec3>& poly)
{
    std::vector<std::array<int, 3>> out;
    const int n = (int) poly.size();
    if (n < 3) return out;
    if (n == 3) { out.push_back ({ 0, 1, 2 }); return out; }

    // project to 2D on the plane's dominant axis
    const Vec3 nrm = polygonNormal (poly);
    const double ax = std::abs (nrm.x), ay = std::abs (nrm.y), az = std::abs (nrm.z);
    int u = 0, v = 1;
    bool flip = false;
    if (ax >= ay && ax >= az) { u = 1; v = 2; flip = nrm.x < 0; }
    else if (ay >= az)        { u = 2; v = 0; flip = nrm.y < 0; }
    else                      { u = 0; v = 1; flip = nrm.z < 0; }

    struct P2 { double x, y; };
    std::vector<P2> pts ((size_t) n);
    for (int i = 0; i < n; ++i)
        pts[(size_t) i] = { poly[(size_t) i][u], flip ? -poly[(size_t) i][v] : poly[(size_t) i][v] };

    auto crossZ = [] (const P2& a, const P2& b, const P2& c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); };
    auto inTri = [&] (const P2& p, const P2& a, const P2& b, const P2& c)
    {
        const double d1 = crossZ (a, b, p), d2 = crossZ (b, c, p), d3 = crossZ (c, a, p);
        return d1 >= -1e-12 && d2 >= -1e-12 && d3 >= -1e-12;
    };

    std::vector<int> idx ((size_t) n);
    for (int i = 0; i < n; ++i) idx[(size_t) i] = i;

    int guard = 0;
    while (idx.size() > 3 && guard++ < 10000)
    {
        bool clipped = false;
        const int m = (int) idx.size();
        for (int i = 0; i < m; ++i)
        {
            const int ia = idx[(size_t) ((i + m - 1) % m)], ib = idx[(size_t) i], ic = idx[(size_t) ((i + 1) % m)];
            const P2 &a = pts[(size_t) ia], &b = pts[(size_t) ib], &c = pts[(size_t) ic];
            if (crossZ (a, b, c) <= 1e-14) continue;   // reflex or degenerate
            bool ear = true;
            for (int k = 0; k < m && ear; ++k)
            {
                const int ik = idx[(size_t) k];
                if (ik == ia || ik == ib || ik == ic) continue;
                if (inTri (pts[(size_t) ik], a, b, c)) ear = false;
            }
            if (! ear) continue;
            out.push_back ({ ia, ib, ic });
            idx.erase (idx.begin() + i);
            clipped = true;
            break;
        }
        if (! clipped)
        {
            // degenerate input: fall back to a fan over what is left
            for (size_t k = 1; k + 1 < idx.size(); ++k)
                out.push_back ({ idx[0], idx[k], idx[k + 1] });
            return out;
        }
    }
    if (idx.size() == 3) out.push_back ({ idx[0], idx[1], idx[2] });
    return out;
}

// ---- builders ----------------------------------------------------------------------------------
Solid makeBox (const std::string& name, SolidRole role, Vec3 a, Vec3 b, const std::array<std::string, 6>& materials)
{
    Solid s;
    s.name = name;
    s.role = role;
    const Vec3 lo = vmin (a, b), hi = vmax (a, b);
    for (int i = 0; i < 8; ++i)
        s.vertices.push_back ({ (i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z });

    // outward-wound quads (verified with cross products)
    const int quads[6][4] = { { 0, 2, 3, 1 },   // floor   -Z
                              { 4, 5, 7, 6 },   // ceiling +Z
                              { 0, 4, 6, 2 },   // left    -X
                              { 1, 3, 7, 5 },   // right   +X
                              { 0, 1, 5, 4 },   // back    -Y
                              { 2, 6, 7, 3 } }; // front   +Y
    const bool shell = role == SolidRole::Shell;
    const char* shellNames[6] = { "Floor", "Ceiling", "Left wall", "Right wall", "Back wall", "Front wall" };
    const char* objNames[6]   = { "Bottom", "Top", "Left", "Right", "Back", "Front" };

    for (int f = 0; f < 6; ++f)
    {
        Face face;
        face.name = shell ? shellNames[f] : objNames[f];
        face.materialId = materials[(size_t) f];
        for (int k = 0; k < 4; ++k)
            face.indices.push_back (quads[f][shell ? 3 - k : k]);
        s.faces.push_back (face);
    }
    return s;
}

Solid makeExtrusionX (const std::string& name, SolidRole role,
                      const std::vector<std::pair<double, double>>& profile, double x0, double x1,
                      const std::vector<ExtrusionEdge>& edges,
                      const std::vector<CapPart>& capAtX0, const std::vector<CapPart>& capAtX1)
{
    Solid s;
    s.name = name;
    s.role = role;
    const int n = (int) profile.size();
    for (auto& p : profile) s.vertices.push_back ({ x0, p.first, p.second });
    for (auto& p : profile) s.vertices.push_back ({ x1, p.first, p.second });

    for (int i = 0; i < n; ++i)
    {
        const int j = (i + 1) % n;
        Face f;
        f.indices = { i, j, n + j, n + i };
        if (i < (int) edges.size()) { f.name = edges[(size_t) i].name; f.materialId = edges[(size_t) i].materialId; }
        else f.name = "Side " + std::to_string (i);
        s.faces.push_back (f);
    }

    auto addCap = [&] (const std::vector<CapPart>& parts, int offset, const char* defName)
    {
        if (parts.empty())
        {
            Face f;
            f.name = defName;
            for (int i = 0; i < n; ++i) f.indices.push_back (offset + i);
            s.faces.push_back (f);
            return;
        }
        for (auto& part : parts)
        {
            Face f;
            f.name = part.name;
            f.materialId = part.materialId;
            for (int i : part.profileIndices) f.indices.push_back (offset + i);
            s.faces.push_back (f);
        }
    };
    addCap (capAtX0, 0, "Left cap");
    addCap (capAtX1, n, "Right cap");

    // default cap material = first edge material
    for (auto& f : s.faces)
        if (f.materialId.empty() && ! edges.empty())
            f.materialId = edges.front().materialId;

    orientSolid (s);
    return s;
}

void translateSolid (Solid& s, Vec3 offset)
{
    for (auto& v : s.vertices) v += offset;
}

void rotateSolidZ (Solid& s, Vec3 pivot, double angleDeg)
{
    for (auto& v : s.vertices)
    {
        const Vec3 r = rotateZ ({ v.x - pivot.x, v.y - pivot.y, 0.0 }, angleDeg);
        v = { pivot.x + r.x, pivot.y + r.y, v.z };
    }
}

Solid makeExtrusionZ (const std::string& name, SolidRole role,
                      const std::vector<std::pair<double, double>>& plan, double z0, double z1,
                      const std::vector<ExtrusionEdge>& walls, const ExtrusionEdge& floor, const ExtrusionEdge& ceiling)
{
    Solid s;
    s.name = name;
    s.role = role;
    const int n = (int) plan.size();
    for (auto& p : plan) s.vertices.push_back ({ p.first, p.second, z0 });
    for (auto& p : plan) s.vertices.push_back ({ p.first, p.second, z1 });

    for (int i = 0; i < n; ++i)
    {
        const int j = (i + 1) % n;
        Face f;
        f.indices = { i, j, n + j, n + i };
        if (i < (int) walls.size()) { f.name = walls[(size_t) i].name; f.materialId = walls[(size_t) i].materialId; }
        else f.name = "Wall " + std::to_string (i + 1);
        s.faces.push_back (f);
    }
    Face fl, ce;
    fl.name = floor.name;   fl.materialId = floor.materialId;
    ce.name = ceiling.name; ce.materialId = ceiling.materialId;
    for (int i = 0; i < n; ++i) { fl.indices.push_back (i); ce.indices.push_back (n + i); }
    s.faces.push_back (fl);
    s.faces.push_back (ce);
    for (auto& f : s.faces)
        if (f.materialId.empty() && ! walls.empty())
            f.materialId = walls.front().materialId;

    orientSolid (s);
    return s;
}

Solid makeExtrusionZ (const std::string& name, SolidRole role,
                      const std::vector<std::pair<double, double>>& plan, double z0, double z1,
                      const std::vector<ExtrusionEdge>& walls, const ExtrusionEdge& floor, const ExtrusionEdge& ceiling,
                      const std::vector<WallNiche>& nichesIn)
{
    if (nichesIn.empty()) return makeExtrusionZ (name, role, plan, z0, z1, walls, floor, ceiling);

    Solid s;
    s.name = name;
    s.role = role;
    const int n = (int) plan.size();

    // shared vertices (faces must reference identical indices to be watertight)
    auto vid = [&s] (Vec3 p)
    {
        for (size_t i = 0; i < s.vertices.size(); ++i)
            if (length2 (s.vertices[i] - p) < 1e-14) return (int) i;
        s.vertices.push_back (p);
        return (int) s.vertices.size() - 1;
    };
    auto face = [&s] (std::vector<int> idx, const std::string& nm, const std::string& mat)
    {
        Face f;
        f.indices = std::move (idx);
        f.name = nm;
        f.materialId = mat;
        s.faces.push_back (f);
    };

    double area2 = 0;
    for (int i = 0; i < n; ++i)
    {
        const auto& a = plan[(size_t) i];
        const auto& b = plan[(size_t) ((i + 1) % n)];
        area2 += a.first * b.second - b.first * a.second;
    }
    const double outSign = area2 > 0 ? 1.0 : -1.0;   // CCW plan: outward normal is to the right of each edge

    struct NicheGeo { WallNiche w; Vec3 q0, q1, b0, b1; };   // wall corners q, back corners b (at z = 0)
    std::vector<std::vector<NicheGeo>> perEdge ((size_t) n);
    for (auto& w : nichesIn)
    {
        if (w.edge < 0 || w.edge >= n) continue;
        const auto& a = plan[(size_t) w.edge];
        const auto& b = plan[(size_t) ((w.edge + 1) % n)];
        const Vec3 pa { a.first, a.second, 0 }, pb { b.first, b.second, 0 };
        const Vec3 t = normalize (pb - pa);
        const Vec3 o = Vec3 { t.y, -t.x, 0 } * outSign;
        NicheGeo g { w, pa + t * w.offset, pa + t * (w.offset + w.width), {}, {} };
        g.b0 = g.q0 + o * w.depth;
        g.b1 = g.q1 + o * w.depth;
        perEdge[(size_t) w.edge].push_back (g);
    }
    for (auto& v : perEdge)
        std::sort (v.begin(), v.end(), [] (const NicheGeo& x, const NicheGeo& y) { return x.w.offset < y.w.offset; });

    auto at = [] (Vec3 p, double z) { return Vec3 { p.x, p.y, z }; };
    auto push = [] (std::vector<int>& v, int id) { if (v.empty() || (v.back() != id && v.front() != id)) v.push_back (id); };
    std::vector<int> ceilingIdx, floorIdx;
    for (int i = 0; i < n; ++i)
    {
        const int j = (i + 1) % n;
        const Vec3 pa { plan[(size_t) i].first, plan[(size_t) i].second, 0 };
        const Vec3 pb { plan[(size_t) j].first, plan[(size_t) j].second, 0 };
        const std::string wallName = i < (int) walls.size() ? walls[(size_t) i].name : "Wall " + std::to_string (i + 1);
        const std::string wallMat = i < (int) walls.size() ? walls[(size_t) i].materialId : (walls.empty() ? "" : walls.front().materialId);

        // wall: along the bottom with a notch per floor niche, up the far end, back along the top with a
        // notch per ceiling niche, down the near end (one simple polygon)
        auto& ns = perEdge[(size_t) i];
        auto fromFloor = [] (const NicheGeo& g) { return g.w.topZ > 0; };
        std::vector<int> w;
        push (w, vid (at (pa, z0)));
        for (auto& g : ns)
            if (fromFloor (g))
                for (Vec3 p : { at (g.q0, z0), at (g.q0, g.w.topZ), at (g.q1, g.w.topZ), at (g.q1, z0) }) push (w, vid (p));
        push (w, vid (at (pb, z0)));
        push (w, vid (at (pb, z1)));
        for (auto it = ns.rbegin(); it != ns.rend(); ++it)
            if (! fromFloor (*it))
                for (Vec3 p : { at (it->q1, z1), at (it->q1, it->w.bottomZ), at (it->q0, it->w.bottomZ), at (it->q0, z1) }) push (w, vid (p));
        push (w, vid (at (pa, z1)));
        face (w, wallName, wallMat);

        push (floorIdx, vid (at (pa, z0)));
        push (ceilingIdx, vid (at (pa, z1)));
        for (auto& g : ns)
        {
            const bool fl = fromFloor (g);
            const double zLo = fl ? z0 : g.w.bottomZ, zHi = fl ? g.w.topZ : z1;
            const std::string nm = g.w.name.empty() ? "Niche" : g.w.name;
            const std::string side = g.w.sideMaterial.empty() ? wallMat : g.w.sideMaterial;
            const std::string back = g.w.backMaterial.empty() ? wallMat : g.w.backMaterial;
            auto& cap = fl ? floorIdx : ceilingIdx;   // the floor / ceiling polygon gets the niche's footprint
            const double zCap = fl ? z0 : z1;
            if (g.w.depth <= 0)
            {
                // flush patch in the wall plane (its corners are added to the floor / ceiling outline)
                face ({ vid (at (g.q0, zLo)), vid (at (g.q1, zLo)), vid (at (g.q1, zHi)), vid (at (g.q0, zHi)) }, nm, back);
                for (Vec3 p : { g.q0, g.q1 }) push (cap, vid (at (p, zCap)));
                continue;
            }
            const double zs = fl ? zHi : zLo;   // sill (window) or head / soffit (door)
            face ({ vid (at (g.q0, zs)), vid (at (g.q1, zs)), vid (at (g.b1, zs)), vid (at (g.b0, zs)) }, nm + (fl ? " head" : " sill"),
                  g.w.sillMaterial.empty() ? side : g.w.sillMaterial);
            face ({ vid (at (g.b0, zLo)), vid (at (g.b1, zLo)), vid (at (g.b1, zHi)), vid (at (g.b0, zHi)) }, nm, back);
            face ({ vid (at (g.q0, zLo)), vid (at (g.b0, zLo)), vid (at (g.b0, zHi)), vid (at (g.q0, zHi)) }, nm + " side", side);
            face ({ vid (at (g.q1, zLo)), vid (at (g.b1, zLo)), vid (at (g.b1, zHi)), vid (at (g.q1, zHi)) }, nm + " side", side);
            for (Vec3 p : { g.q0, g.b0, g.b1, g.q1 }) push (cap, vid (at (p, zCap)));
        }
    }
    face (floorIdx, floor.name, floor.materialId);
    face (ceilingIdx, ceiling.name, ceiling.materialId);

    orientSolid (s);
    return s;
}

// ---- orientation & topology ----------------------------------------------------------------------
namespace
{
struct TriRef { Vec3 a, b, c; int face; };

std::vector<TriRef> triangulateSolid (const Solid& s)
{
    std::vector<TriRef> out;
    for (int fi = 0; fi < (int) s.faces.size(); ++fi)
    {
        const auto poly = facePolygon (s, s.faces[(size_t) fi]);
        for (auto& t : triangulatePolygon (poly))
            out.push_back ({ poly[(size_t) t[0]], poly[(size_t) t[1]], poly[(size_t) t[2]], fi });
    }
    return out;
}

bool rayHitsTri (const Vec3& o, const Vec3& d, const Vec3& v0, const Vec3& v1, const Vec3& v2)
{
    const Vec3 e1 = v1 - v0, e2 = v2 - v0, p = cross (d, e2);
    const double det = dot (e1, p);
    if (std::abs (det) < 1e-14) return false;
    const double inv = 1.0 / det;
    const Vec3 s = o - v0;
    const double u = dot (s, p) * inv;
    if (u < 0 || u > 1) return false;
    const Vec3 q = cross (s, e1);
    const double v = dot (d, q) * inv;
    if (v < 0 || u + v > 1) return false;
    return dot (e2, q) * inv > 1e-9;
}
} // namespace

void orientSolid (Solid& s)
{
    if (s.role == SolidRole::Panel) return;
    const auto tris = triangulateSolid (s);
    const Vec3 jitters[3] = { { 0.0131, 0.0217, 0.0073 }, { -0.0191, 0.0057, 0.0161 }, { 0.0089, -0.0143, -0.0201 } };

    for (int fi = 0; fi < (int) s.faces.size(); ++fi)
    {
        auto& face = s.faces[(size_t) fi];
        const auto poly = facePolygon (s, face);
        if (poly.size() < 3) continue;
        const Vec3 n = normalize (polygonNormal (poly));
        // probe from a point inside the face (centroid of its first triangle, robust for concave faces)
        const auto ft = triangulatePolygon (poly);
        if (ft.empty()) continue;
        const Vec3 c = (poly[(size_t) ft[0][0]] + poly[(size_t) ft[0][1]] + poly[(size_t) ft[0][2]]) / 3.0;

        int votesInward = 0;
        for (auto& j : jitters)
        {
            const Vec3 d = normalize (n + j);
            const Vec3 o = c + n * 1e-7;
            int crossings = 0;
            for (auto& t : tris)
                if (t.face != fi && rayHitsTri (o, d, t.a, t.b, t.c))
                    ++crossings;
            if (crossings % 2 == 1) ++votesInward;
        }
        if (votesInward >= 2)
            std::reverse (face.indices.begin(), face.indices.end());
    }

    if (s.role == SolidRole::Shell)
        for (auto& face : s.faces)
            std::reverse (face.indices.begin(), face.indices.end());
}

bool isWatertight (const Solid& s, std::string* report)
{
    // weld vertices by position so duplicated corners still count as shared
    std::map<std::tuple<long long, long long, long long>, int> weld;
    std::vector<int> canon (s.vertices.size());
    for (size_t i = 0; i < s.vertices.size(); ++i)
    {
        const auto& v = s.vertices[i];
        auto key = std::make_tuple (std::llround (v.x * 1e5), std::llround (v.y * 1e5), std::llround (v.z * 1e5));
        auto it = weld.find (key);
        if (it == weld.end()) it = weld.emplace (key, (int) i).first;
        canon[i] = it->second;
    }

    std::map<std::pair<int, int>, int> balance;   // +1 for a->b (a<b), -1 for b->a
    std::map<std::pair<int, int>, int> uses;
    for (auto& f : s.faces)
    {
        const size_t m = f.indices.size();
        for (size_t k = 0; k < m; ++k)
        {
            int a = canon[(size_t) f.indices[k]], b = canon[(size_t) f.indices[(k + 1) % m]];
            if (a == b) continue;
            const auto key = std::minmax (a, b);
            balance[key] += a < b ? 1 : -1;
            uses[key] += 1;
        }
    }
    int bad = 0;
    for (auto& [key, count] : uses)
        if (count != 2 || balance[key] != 0)
            ++bad;
    if (report)
        *report = bad == 0 ? std::string ("closed") : std::to_string (bad) + " open or inconsistent edge(s)";
    return bad == 0;
}

double signedVolume (const Solid& s)
{
    double v = 0;
    for (auto& f : s.faces)
    {
        const auto poly = facePolygon (s, f);
        for (size_t i = 1; i + 1 < poly.size(); ++i)
            v += dot (poly[0], cross (poly[i], poly[i + 1]));
    }
    return v / 6.0;
}

// ---- acoustic mesh -----------------------------------------------------------------------------
namespace
{
Material fallbackMaterial()
{
    Material m;
    m.id = "__fallback";
    m.name = "Fallback (rigid)";
    m.absorption = bandsFill (0.05);
    m.scattering = scatteringHardSmooth();
    return m;
}
} // namespace

AcousticMesh buildAcousticMesh (const Scene& scene, const std::vector<Material>& materials)
{
    AcousticMesh mesh;
    mesh.boundsMin = { 1e300, 1e300, 1e300 };
    mesh.boundsMax = { -1e300, -1e300, -1e300 };
    const Material fallback = fallbackMaterial();

    auto findMaterial = [&] (const std::string& id, int& indexOut) -> const Material&
    {
        for (size_t i = 0; i < materials.size(); ++i)
            if (materials[i].id == id) { indexOut = (int) i; return materials[i]; }
        indexOut = -1;
        return fallback;
    };

    double shellVolume = 0, obstacleVolume = 0;
    int shellCount = 0;

    for (int si = 0; si < (int) scene.solids.size(); ++si)
    {
        const Solid& solid = scene.solids[(size_t) si];
        if (solid.role == SolidRole::Shell) { shellVolume += -signedVolume (solid); ++shellCount; }
        else if (solid.role == SolidRole::Obstacle) obstacleVolume += signedVolume (solid);

        if (solid.role != SolidRole::Panel)
        {
            std::string rep;
            if (! isWatertight (solid, &rep))
                mesh.warnings.push_back ("Solid '" + solid.name + "' is not watertight: " + rep);
        }

        for (int fi = 0; fi < (int) solid.faces.size(); ++fi)
        {
            const Face& face = solid.faces[(size_t) fi];
            const auto poly = facePolygon (solid, face);
            if (poly.size() < 3) continue;
            const Vec3 nRaw = polygonNormal (poly);
            const double area = 0.5 * length (nRaw);
            if (area < 1e-9) continue;
            const Vec3 n = nRaw / (2.0 * area);
            const Vec3 c = polygonCentroid (poly);

            double maxDev = 0;
            for (auto& p : poly) maxDev = std::max (maxDev, std::abs (dot (n, p - c)));

            int matIndex = -1;
            const Material& mat = findMaterial (face.materialId, matIndex);
            if (matIndex < 0 && ! face.materialId.empty())
                mesh.warnings.push_back ("Unknown material '" + face.materialId + "' on " + solid.name + "/" + face.name);

            auto makeSurface = [&] (const std::vector<Vec3>& p, const std::string& nm)
            {
                Surface s;
                s.solid = si;
                s.face = fi;
                s.name = solid.name + " / " + nm;
                const Vec3 nr = polygonNormal (p);
                s.area = 0.5 * length (nr);
                s.normal = normalize (nr);
                s.planeD = dot (s.normal, polygonCentroid (p));
                s.polygon = p;
                s.twoSided = solid.role == SolidRole::Panel;
                s.freeStanding = solid.role != SolidRole::Shell;
                {
                    // bounding rectangle in the plane, aligned with the longest edge
                    Vec3 e { 0, 0, 0 };
                    for (size_t k = 0; k < p.size(); ++k)
                    {
                        const Vec3 d = p[(k + 1) % p.size()] - p[k];
                        if (length2 (d) > length2 (e)) e = d;
                    }
                    s.axisU = normalize (e);
                    s.axisV = normalize (cross (s.normal, s.axisU));
                    double u0 = 1e300, u1 = -1e300, v0 = 1e300, v1 = -1e300;
                    for (auto& q : p)
                    {
                        u0 = std::min (u0, dot (q, s.axisU)); u1 = std::max (u1, dot (q, s.axisU));
                        v0 = std::min (v0, dot (q, s.axisV)); v1 = std::max (v1, dot (q, s.axisV));
                    }
                    s.extentU = u1 - u0;
                    s.extentV = v1 - v0;
                }
                s.materialIndex = matIndex;
                s.absorption = mat.absorption;
                s.scattering = face.scatteringOverride >= 0 ? scatteringFlat (face.scatteringOverride) : mat.scattering;
                for (int b = 0; b < kNumBands; ++b)
                {
                    const double a = std::clamp (s.absorption[(size_t) b], 0.0, 1.0);
                    const double sc = std::clamp (s.scattering[(size_t) b], 0.0, 1.0);
                    s.specularAmplitude[(size_t) b] = std::sqrt ((1.0 - a) * (1.0 - sc));
                }
                const int sIndex = (int) mesh.surfaces.size();
                for (auto& t : triangulatePolygon (p))
                {
                    Triangle tri { p[(size_t) t[0]], p[(size_t) t[1]], p[(size_t) t[2]], s.normal, sIndex, si };
                    s.triangles.push_back ((int) mesh.triangles.size());
                    mesh.triangles.push_back (tri);
                }
                for (auto& q : p) { mesh.boundsMin = vmin (mesh.boundsMin, q); mesh.boundsMax = vmax (mesh.boundsMax, q); }
                mesh.totalArea += s.area;
                mesh.surfaces.push_back (std::move (s));
            };

            if (maxDev <= 1e-3)
            {
                makeSurface (poly, face.name);
            }
            else
            {
                // non-planar face: each triangle becomes its own planar surface
                mesh.warnings.push_back ("Face " + solid.name + "/" + face.name + " is not planar; split into triangles");
                int k = 0;
                for (auto& t : triangulatePolygon (poly))
                    makeSurface ({ poly[(size_t) t[0]], poly[(size_t) t[1]], poly[(size_t) t[2]] },
                                 face.name + " (tri " + std::to_string (k++) + ")");
            }
        }
    }

    mesh.volume = std::max (0.0, shellVolume - obstacleVolume);
    if (shellCount == 0) mesh.warnings.push_back ("No shell solid: the room is open (volume unknown).");
    mesh.bvh.build (mesh.triangles);

    // ---- shoebox detection: one shell, 6 axis-aligned faces matching the bounding box -------------
    if (scene.solids.size() == 1 && scene.solids[0].role == SolidRole::Shell && mesh.surfaces.size() == 6)
    {
        bool ok = true;
        std::array<int, 6> wall { -1, -1, -1, -1, -1, -1 };
        const Vec3 ext = mesh.boundsMax - mesh.boundsMin;
        for (int i = 0; i < 6 && ok; ++i)
        {
            const auto& s = mesh.surfaces[(size_t) i];
            int axis = -1;
            for (int a = 0; a < 3; ++a)
                if (std::abs (s.normal[a]) > 0.99999) axis = a;
            if (axis < 0) { ok = false; break; }
            const bool positive = s.normal[axis] > 0;   // inward normal: +axis means the wall at min
            const int slot = axis * 2 + (positive ? 0 : 1);
            const double planePos = s.polygon[0][axis];
            const double expected = positive ? mesh.boundsMin[axis] : mesh.boundsMax[axis];
            const double faceArea = ext[(axis + 1) % 3] * ext[(axis + 2) % 3];
            if (wall[(size_t) slot] != -1 || std::abs (planePos - expected) > 1e-6 || std::abs (s.area - faceArea) > 1e-6 * std::max (1.0, faceArea))
                ok = false;
            else
                wall[(size_t) slot] = i;
        }
        if (ok)
        {
            mesh.isShoebox = true;
            mesh.shoeboxWall = wall;
        }
    }
    return mesh;
}

bool AcousticMesh::isInsideAir (const Vec3& p) const
{
    // Ray parity along a fixed, non-axis-aligned direction, per closed solid. The role of each
    // solid is recovered from the sign of its volume (shell normals point inward => negative).
    const Vec3 d = normalize (Vec3 { 0.3127, 0.5413, 0.7807 });
    std::map<int, int> crossings;
    std::map<int, double> vol;
    for (const auto& tri : triangles)
    {
        if (surfaces[(size_t) tri.surface].twoSided) continue;
        vol[tri.solid] += dot (tri.v0, cross (tri.v1, tri.v2)) / 6.0;
        if (rayHitsTri (p, d, tri.v0, tri.v1, tri.v2))
            crossings[tri.solid] += 1;
    }
    bool insideShell = false, anyShell = false;
    for (auto& [solid, v] : vol)
    {
        const bool inside = (crossings[solid] % 2) == 1;
        if (v < 0) { anyShell = true; insideShell = insideShell || inside; }
        else if (inside) return false;   // inside an obstacle
    }
    return anyShell ? insideShell : true;
}
} // namespace rc
