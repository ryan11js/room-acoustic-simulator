namespace acoustics::ui
{
using rc::Vec3;

RoomViewport::RoomViewport()
{
    setOpaque (true);
    setRepaintsOnMouseActivity (false);
    unitsListener = Units::addListener ([safe = juce::Component::SafePointer<RoomViewport> (this)]
    {
        if (safe != nullptr) safe->repaint();
    });
}

RoomViewport::~RoomViewport() { Units::removeListener (unitsListener); }

void RoomViewport::setRoom (const rc::RoomModel* r)
{
    room = r;
    roomChanged();
    fitToRoom();
}

void RoomViewport::roomChanged()
{
    faces.clear();
    boundsMin = { 1e9, 1e9, 1e9 };
    boundsMax = { -1e9, -1e9, -1e9 };
    shellMin = { 1e9, 1e9, 1e9 };
    shellMax = { -1e9, -1e9, -1e9 };
    shellVolume = 0;
    if (room == nullptr) { repaint(); return; }

    for (int si = 0; si < (int) room->scene.solids.size(); ++si)
    {
        const auto& s = room->scene.solids[(size_t) si];
        for (int fi = 0; fi < (int) s.faces.size(); ++fi)
        {
            CachedFace cf;
            cf.solid = si;
            cf.face = fi;
            cf.poly = rc::facePolygon (s, s.faces[(size_t) fi]);
            if (cf.poly.size() < 3) continue;
            cf.tris = rc::triangulatePolygon (cf.poly);
            cf.normal = rc::normalize (rc::polygonNormal (cf.poly));
            cf.centroid = rc::polygonCentroid (cf.poly);
            cf.role = s.role;
            const auto* m = room->findMaterial (s.faces[(size_t) fi].materialId);
            cf.colour = juce::Colour (m != nullptr ? m->colour : 0xff8a9099);
            for (auto& p : cf.poly) { boundsMin = rc::vmin (boundsMin, p); boundsMax = rc::vmax (boundsMax, p); }
            if (s.role == rc::SolidRole::Shell)
                for (auto& p : cf.poly) { shellMin = rc::vmin (shellMin, p); shellMax = rc::vmax (shellMax, p); }
            faces.push_back (std::move (cf));
        }
    }
    for (auto& s : room->scene.solids)
        if (s.role == rc::SolidRole::Shell) shellVolume += std::abs (rc::signedVolume (s));
    if (faces.empty()) { boundsMin = { -1, -1, 0 }; boundsMax = { 1, 1, 2 }; }
    if (shellMax.x < shellMin.x) { shellMin = boundsMin; shellMax = boundsMax; }
    repaint();
}

void RoomViewport::fitToRoom()
{
    target = (boundsMin + boundsMax) * 0.5;
    const double radius = 0.5 * rc::length (boundsMax - boundsMin);
    const double aspect = getHeight() > 0 ? (double) getWidth() / getHeight() : 1.0;
    const double halfV = rc::degToRad (fovDeg * 0.5);
    const double halfH = std::atan (std::tan (halfV) * aspect);
    distance = std::max (0.5, radius / std::sin (std::min (halfV, halfH)) * 1.02);
    autoFit = true;
    repaint();
}

RoomViewport::View RoomViewport::computeView() const
{
    View v;
    const double y = rc::degToRad (yaw), p = rc::degToRad (pitch);
    // camera sits "behind" the room (-Y) at yaw 0, orbiting around +Z
    const Vec3 offset { std::cos (p) * std::sin (y), -std::cos (p) * std::cos (y), std::sin (p) };
    v.eye = target + offset * distance;
    v.fwd = rc::normalize (target - v.eye);
    v.right = rc::normalize (rc::cross (v.fwd, Vec3 { 0, 0, 1 }));
    if (rc::length (v.right) < 1e-6) v.right = { 1, 0, 0 };
    v.up = rc::cross (v.right, v.fwd);
    v.focal = 0.5 * getHeight() / std::tan (rc::degToRad (fovDeg * 0.5));
    v.centre = getLocalBounds().toFloat().getCentre();
    return v;
}

void RoomViewport::drawDimensions (juce::Graphics& g, const View& v) const
{
    const Vec3 lo = shellMin, hi = shellMax, c = (lo + hi) * 0.5;
    const Vec3 ext = hi - lo;
    if (ext.x <= 0 || ext.y <= 0 || ext.z <= 0) return;
    const double off = 0.08 * std::max ({ ext.x, ext.y, ext.z });
    const double sy = v.eye.y < c.y ? -1.0 : 1.0, sx = v.eye.x < c.x ? -1.0 : 1.0;
    const double yEdge = sy < 0 ? lo.y : hi.y, xEdge = sx < 0 ? lo.x : hi.x;
    const auto col = colours::accent.withAlpha (0.75f);

    auto dim = [&] (Vec3 a, Vec3 b, Vec3 offset, double value)
    {
        juce::Point<float> pa, pb, ea, eb;
        double d;
        if (! project (v, a + offset, pa, d) || ! project (v, b + offset, pb, d)) return;
        if (project (v, a, ea, d)) { g.setColour (col.withAlpha (0.35f)); g.drawLine ({ ea, pa }, 0.8f); }
        if (project (v, b, eb, d)) { g.setColour (col.withAlpha (0.35f)); g.drawLine ({ eb, pb }, 0.8f); }
        g.setColour (col);
        g.drawArrow ({ (pa + pb) * 0.5f, pa }, 1.2f, 6.0f, 6.0f);
        g.drawArrow ({ (pa + pb) * 0.5f, pb }, 1.2f, 6.0f, 6.0f);
        const juce::String txt = Units::lengthShort (value);
        g.setFont (uiFont (11.0f, true));
        const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), txt) + 10.0f;
        const auto m = (pa + pb) * 0.5f;
        juce::Rectangle<float> box (m.x - w * 0.5f, m.y - 8.0f, w, 16.0f);
        g.setColour (colours::background.withAlpha (0.85f));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (colours::accent);
        g.drawText (txt, box, juce::Justification::centred);
    };
    dim ({ lo.x, yEdge, lo.z }, { hi.x, yEdge, lo.z }, { 0, sy * off, 0 }, ext.x);           // width  (X)
    dim ({ xEdge, lo.y, lo.z }, { xEdge, hi.y, lo.z }, { sx * off, 0, 0 }, ext.y);           // depth  (Y)
    dim ({ xEdge, yEdge, lo.z }, { xEdge, yEdge, hi.z }, { sx * off * 0.7, sy * off * 0.7, 0 }, ext.z);   // height (Z)
}

bool RoomViewport::project (const View& v, const Vec3& p, juce::Point<float>& out, double& depth) const
{
    const Vec3 d = p - v.eye;
    depth = rc::dot (d, v.fwd);
    if (depth < 0.05) return false;
    out = { v.centre.x + (float) (rc::dot (d, v.right) / depth * v.focal),
            v.centre.y - (float) (rc::dot (d, v.up) / depth * v.focal) };
    return true;
}

juce::Path RoomViewport::projectPolygon (const View& v, const std::vector<Vec3>& poly, double& meanDepth, bool& ok) const
{
    // clip against the near plane in camera space, then project
    constexpr double nearZ = 0.05;
    std::vector<Vec3> cam;
    for (auto& p : poly)
    {
        const Vec3 d = p - v.eye;
        cam.push_back ({ rc::dot (d, v.right), rc::dot (d, v.up), rc::dot (d, v.fwd) });
    }
    std::vector<Vec3> clipped;
    for (size_t i = 0; i < cam.size(); ++i)
    {
        const Vec3& a = cam[i];
        const Vec3& b = cam[(i + 1) % cam.size()];
        const bool ina = a.z >= nearZ, inb = b.z >= nearZ;
        if (ina) clipped.push_back (a);
        if (ina != inb)
        {
            const double t = (nearZ - a.z) / (b.z - a.z);
            clipped.push_back (a + (b - a) * t);
        }
    }
    juce::Path path;
    ok = clipped.size() >= 3;
    meanDepth = 0;
    if (! ok) return path;
    for (size_t i = 0; i < clipped.size(); ++i)
    {
        const auto& c = clipped[i];
        const juce::Point<float> s (v.centre.x + (float) (c.x / c.z * v.focal), v.centre.y - (float) (c.y / c.z * v.focal));
        if (i == 0) path.startNewSubPath (s); else path.lineTo (s);
        meanDepth += c.z;
    }
    meanDepth /= (double) clipped.size();
    path.closeSubPath();
    return path;
}

void RoomViewport::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff26282c), 0, 0, juce::Colour (0xff17181b), 0, (float) getHeight(), false));
    g.fillAll();
    if (room == nullptr || getWidth() < 10 || getHeight() < 10) return;

    const View v = computeView();
    const Vec3 light = rc::normalize (Vec3 { 0.35, -0.55, 0.75 });

    // floor grid (0.5 m) slightly below the room
    {
        const double z = boundsMin.z;
        const double step = 0.5;
        const double x0 = std::floor ((boundsMin.x - 1.0) / step) * step, x1 = boundsMax.x + 1.0;
        const double y0 = std::floor ((boundsMin.y - 1.0) / step) * step, y1 = boundsMax.y + 1.0;
        g.setColour (colours::outline.withAlpha (0.35f));
        juce::Point<float> a, b;
        double da, db;
        for (double x = x0; x <= x1 + 1e-9; x += step)
            if (project (v, { x, y0, z }, a, da) && project (v, { x, y1, z }, b, db)) g.drawLine ({ a, b }, 0.6f);
        for (double y = y0; y <= y1 + 1e-9; y += step)
            if (project (v, { x0, y, z }, a, da) && project (v, { x1, y, z }, b, db)) g.drawLine ({ a, b }, 0.6f);
    }

    struct Item { juce::Path path; double depth; const CachedFace* face; bool filled; };
    std::vector<Item> items;
    items.reserve (faces.size());
    for (auto& f : faces)
    {
        double depth;
        bool ok;
        auto path = projectPolygon (v, f.poly, depth, ok);
        if (! ok) continue;
        const bool facing = rc::dot (f.normal, v.eye - f.centroid) > 0;
        bool filled;
        if (f.role == rc::SolidRole::Panel) filled = true;
        else filled = facing;   // shell: interior side visible; obstacle: outside visible
        if (! filled && f.role == rc::SolidRole::Obstacle) continue;   // back faces of objects
        items.push_back ({ std::move (path), depth, &f, filled });
    }
    std::sort (items.begin(), items.end(), [] (const Item& a, const Item& b) { return a.depth > b.depth; });

    for (auto& it : items)
    {
        const bool selected = selection.kind == Pick::Face && selection.solid == it.face->solid
                              && (selection.face == it.face->face || selection.face < 0);
        if (it.filled)
        {
            const float shade = 0.55f + 0.45f * (float) std::abs (rc::dot (it.face->normal, light));
            auto c = it.face->colour.withMultipliedBrightness (shade);
            const float alpha = it.face->role == rc::SolidRole::Shell ? 0.62f : 0.88f;
            g.setColour (c.withAlpha (alpha));
            g.fillPath (it.path);
            if (selected)
            {
                g.setColour (colours::accent.withAlpha (0.35f));
                g.fillPath (it.path);
            }
        }
        g.setColour (selected ? colours::accent : juce::Colours::white.withAlpha (it.filled ? 0.35f : 0.22f));
        g.strokePath (it.path, juce::PathStrokeType (selected ? 2.4f : (it.filled ? 1.0f : 0.8f)));
    }

    if (showDimensions) drawDimensions (g, v);

    // speakers (X-ray: always on top)
    for (int i = 0; i < (int) room->speakers.size(); ++i)
    {
        const auto& s = room->speakers[(size_t) i];
        juce::Point<float> p, q;
        double d, dq;
        if (! project (v, s.position, p, d)) continue;
        const bool on = i >= (int) speakerOn.size() || speakerOn[(size_t) i];
        const bool sel = selection.kind == Pick::Speaker && selection.index == i;
        const float r = juce::jlimit (6.0f, 12.0f, (float) (v.focal * 0.07 / d));
        const auto col = on ? colours::accent : colours::muted;
        if (project (v, s.position + s.aim() * 0.35, q, dq))
        {
            g.setColour (col.withAlpha (0.9f));
            g.drawArrow ({ p, q }, 1.6f, 7.0f, 7.0f);
        }
        g.setColour (col);
        g.fillEllipse (p.x - r, p.y - r, 2 * r, 2 * r);
        g.setColour (sel ? juce::Colours::white : colours::background);
        g.drawEllipse (p.x - r, p.y - r, 2 * r, 2 * r, sel ? 2.5f : 1.2f);
        const char* letter = s.type == rc::SpeakerType::Tweeter ? "T" : s.type == rc::SpeakerType::Subwoofer ? "S"
                           : s.type == rc::SpeakerType::Woofer ? "W" : s.type == rc::SpeakerType::Midrange ? "M" : "F";
        g.setColour (colours::background);
        g.setFont (uiFont (r * 1.3f, true));
        g.drawText (letter, juce::Rectangle<float> (p.x - r, p.y - r, 2 * r, 2 * r), juce::Justification::centred);
        if (showLabels || sel)
        {
            g.setColour (on ? colours::text : colours::muted);
            g.setFont (uiFont (11.0f));
            g.drawText (s.name, juce::Rectangle<float> (p.x + r + 2, p.y - 7, 160, 14), juce::Justification::centredLeft);
        }
    }

    // listeners
    for (int i = 0; i < (int) room->listeners.size(); ++i)
    {
        const auto& l = room->listeners[(size_t) i];
        juce::Point<float> p, n;
        double d, dn;
        if (! project (v, l.position, p, d)) continue;
        const bool active = i == activeListener;
        const bool sel = selection.kind == Pick::Listener && selection.index == i;
        const float r = juce::jlimit (7.0f, 16.0f, (float) (v.focal * 0.09 / d));
        const double yawDeg = l.yawDeg + (active ? headYawOffset : 0.0);
        if (project (v, l.position + rc::dirFromAzEl (yawDeg, 0) * 0.2, n, dn))
        {
            g.setColour (active ? colours::accent : colours::text.withAlpha (0.6f));
            g.drawLine ({ p, n }, active ? 3.0f : 1.5f);
        }
        if (active)
        {
            g.setColour (colours::accent.withAlpha (0.25f));
            g.fillEllipse (p.x - r * 2, p.y - r * 2, r * 4, r * 4);
        }
        g.setColour (active ? juce::Colours::white : colours::text.withAlpha (0.55f));
        g.fillEllipse (p.x - r, p.y - r, 2 * r, 2 * r);
        g.setColour (sel ? colours::accent : colours::background);
        g.drawEllipse (p.x - r, p.y - r, 2 * r, 2 * r, sel ? 2.5f : 1.0f);
        if (showLabels || active || sel)
        {
            g.setColour (active ? colours::accent : colours::muted);
            g.setFont (uiFont (11.0f, active));
            g.drawText (l.name, juce::Rectangle<float> (p.x - 80, p.y + r + 2, 160, 14), juce::Justification::centredTop);
        }
    }

    if (showDimensions)
    {
        const auto e = shellMax - shellMin;
        const juce::String txt = Units::dimensions (e.x, e.y, e.z) + "   " + Units::volume (shellVolume);
        g.setFont (uiFont (11.5f, true));
        const int w = (int) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), txt) + 16;
        juce::Rectangle<float> box (6.0f, 6.0f, (float) w, 20.0f);
        g.setColour (colours::background.withAlpha (0.75f));
        g.fillRoundedRectangle (box, 10.0f);
        g.setColour (colours::accent.withAlpha (0.85f));
        g.drawText (txt, box, juce::Justification::centred);
    }

    g.setColour (colours::muted.withAlpha (0.7f));
    g.setFont (uiFont (10.0f));
    g.drawText ("drag: orbit   right-drag: pan   wheel: zoom   double-click: frame", getLocalBounds().reduced (6, 4),
                juce::Justification::bottomLeft);
}

void RoomViewport::resized()
{
    if (autoFit) fitToRoom();
    repaint();
}

RoomViewport::Pick RoomViewport::pickAt (juce::Point<float> s) const
{
    Pick best;
    if (room == nullptr) return best;
    const View v = computeView();

    // markers first (screen distance)
    float bestD = 12.0f;
    for (int i = 0; i < (int) room->speakers.size(); ++i)
    {
        juce::Point<float> p;
        double d;
        if (project (v, room->speakers[(size_t) i].position, p, d) && p.getDistanceFrom (s) < bestD)
        {
            bestD = p.getDistanceFrom (s);
            best = { Pick::Speaker, -1, -1, i, room->speakers[(size_t) i].position };
        }
    }
    for (int i = 0; i < (int) room->listeners.size(); ++i)
    {
        juce::Point<float> p;
        double d;
        if (project (v, room->listeners[(size_t) i].position, p, d) && p.getDistanceFrom (s) < bestD)
        {
            bestD = p.getDistanceFrom (s);
            best = { Pick::Listener, -1, -1, i, room->listeners[(size_t) i].position };
        }
    }
    if (best.kind != Pick::None) return best;

    // faces: ray cast, skipping faces drawn as wireframe (cut-away shell walls)
    const Vec3 dir = rc::normalize (v.fwd * v.focal + v.right * (double) (s.x - v.centre.x) - v.up * (double) (s.y - v.centre.y));
    double bestT = 1e30;
    for (auto& f : faces)
    {
        const bool facing = rc::dot (f.normal, v.eye - f.centroid) > 0;
        if (f.role != rc::SolidRole::Panel && ! facing) continue;
        for (auto& t : f.tris)
        {
            const Vec3 a = f.poly[(size_t) t[0]], b = f.poly[(size_t) t[1]], c = f.poly[(size_t) t[2]];
            const Vec3 e1 = b - a, e2 = c - a, pv = rc::cross (dir, e2);
            const double det = rc::dot (e1, pv);
            if (std::abs (det) < 1e-12) continue;
            const Vec3 tv = v.eye - a;
            const double u = rc::dot (tv, pv) / det;
            if (u < 0 || u > 1) continue;
            const Vec3 qv = rc::cross (tv, e1);
            const double w = rc::dot (dir, qv) / det;
            if (w < 0 || u + w > 1) continue;
            const double tt = rc::dot (e2, qv) / det;
            if (tt > 0.05 && tt < bestT)
            {
                bestT = tt;
                best = { Pick::Face, f.solid, f.face, -1, v.eye + dir * tt };
            }
        }
    }
    return best;
}

void RoomViewport::mouseDown (const juce::MouseEvent& e)
{
    lastMouse = e.position;
    dragged = false;
}

void RoomViewport::mouseDrag (const juce::MouseEvent& e)
{
    const auto delta = e.position - lastMouse;
    lastMouse = e.position;
    if (e.getDistanceFromDragStart() > 3) { dragged = true; autoFit = false; }
    if (e.mods.isRightButtonDown() || e.mods.isShiftDown() || e.mods.isMiddleButtonDown())
    {
        const View v = computeView();
        const double scale = distance / v.focal;
        target = target - v.right * (delta.x * scale) + v.up * (delta.y * scale);
    }
    else
    {
        yaw += delta.x * 0.45;
        pitch = juce::jlimit (-89.0, 89.0, pitch + delta.y * 0.35);
    }
    repaint();
}

void RoomViewport::mouseUp (const juce::MouseEvent& e)
{
    if (! dragged && e.mods.isLeftButtonDown() && onPick)
        onPick (pickAt (e.position));
}

void RoomViewport::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    distance = juce::jlimit (0.3, 200.0, distance * std::pow (0.88, w.deltaY * 4.0));
    autoFit = false;
    repaint();
}

void RoomViewport::mouseDoubleClick (const juce::MouseEvent&) { fitToRoom(); }
} // namespace acoustics::ui
