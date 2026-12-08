#include "Inspector.h"

using namespace acoustics::ui;

namespace
{
juce::String s (const std::string& x) { return juce::String::fromUTF8 (x.c_str()); }
juce::String vec (const rc::Vec3& v) { return "(" + juce::String (v.x, 3) + ", " + juce::String (v.y, 3) + ", " + juce::String (v.z, 3) + ")"; }

juce::StringArray speakerTypes() { return { "Tweeter", "Midrange", "Full-range", "Woofer", "Subwoofer" }; }
juce::StringArray routings()     { return { "L", "R", "Mono", "Sub" }; }
juce::StringArray roles()        { return { "Shell (enclosure)", "Obstacle (closed object)", "Panel (two-sided)" }; }
} // namespace

Inspector::Inspector (RoomDocument& d) : doc (d)
{
    addAndMakeVisible (panel);
    addChildComponent (preview);
    preview.setLogX (true);
    preview.setXRange (50, 10000);
    preview.setYRange (0, 1);
    preview.setAxisLabels ("Hz", "alpha");
    unitsListener = acoustics::Units::addListener ([this] { rebuild(); });
    rebuild();
}

Inspector::~Inspector() { acoustics::Units::removeListener (unitsListener); }

void Inspector::setSelection (const Pick& p)
{
    sel = p;
    rebuild();
}

void Inspector::edited()
{
    if (onEdited) onEdited();
    updatePreview();
}

void Inspector::structureChanged (const Pick& p)
{
    // defer: the property component that triggered this is about to be deleted
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Inspector> (this), p]
    {
        if (safe != nullptr && safe->onStructureChanged) safe->onStructureChanged (p);
    });
}

void Inspector::rebuild()
{
    const auto openness = panel.getViewport().getViewPositionY();
    panel.clear();
    juce::Array<juce::PropertyComponent*> comps;
    showPreview = false;

    auto& room = doc.room;
    const bool validSolid = sel.solid >= 0 && sel.solid < (int) room.scene.solids.size();
    if (sel.kind == Pick::Face && validSolid && sel.face >= 0 && sel.face < (int) room.scene.solids[(size_t) sel.solid].faces.size())
        addFaceProperties (comps);
    else if (sel.kind == Pick::Face && validSolid)
        addSolidProperties (comps);
    else if (sel.kind == Pick::Speaker && sel.index >= 0 && sel.index < (int) room.speakers.size())
        addSpeakerProperties (comps);
    else if (sel.kind == Pick::Listener && sel.index >= 0 && sel.index < (int) room.listeners.size())
        addListenerProperties (comps);
    else
    {
        sel = {};
        addRoomProperties (comps);
    }

    panel.addProperties (comps);
    panel.getViewport().setViewPosition (0, openness);
    preview.setVisible (showPreview);
    updatePreview();
    resized();
    repaint();
}

// ---- room -----------------------------------------------------------------------------------
void Inspector::addRoomProperties (juce::Array<juce::PropertyComponent*>& c)
{
    heading = "Room";
    auto& r = doc.room;
    c.add (new props::Text ("Name", [&r] { return s (r.name); }, [this, &r] (const juce::String& t) { r.name = t.toStdString(); edited(); }));
    c.add (new props::Text ("Description", [&r] { return s (r.description); }, [this, &r] (const juce::String& t) { r.description = t.toStdString(); edited(); }, true));
    c.add (props::number ("ISM order", [&r] { return (double) r.settings.ismOrder; }, [this, &r] (double v) { r.settings.ismOrder = juce::jlimit (0, 6, (int) v); edited(); }, 0).release());
    c.add (new props::Bool ("Small reflectors", "Diffraction loss (Rindel)", [&r] { return r.settings.finiteReflectors; },
                            [this, &r] (bool b) { r.settings.finiteReflectors = b; edited(); }));
    c.add (props::number ("Shoebox ISM time (s)", [&r] { return r.settings.shoeboxIsmTimeS; }, [this, &r] (double v) { r.settings.shoeboxIsmTimeS = juce::jlimit (0.02, 1.0, v); edited(); }, 3).release());
    c.add (props::number ("Rays per speaker", [&r] { return (double) r.settings.rayCount; }, [this, &r] (double v) { r.settings.rayCount = juce::jlimit (0, 2000000, (int) v); edited(); }, 0).release());
    c.add (props::length (props::withUnit ("Receiver radius", "0=auto", true), [&r] { return r.settings.receiverRadiusM; }, [this, &r] (double v) { r.settings.receiverRadiusM = juce::jlimit (0.0, 1.0, v); edited(); }, true).release());
    c.add (props::number ("Temperature (" + acoustics::Units::temperatureUnit() + ")", [&r] { return acoustics::Units::temperatureToDisplay (r.settings.temperatureC); },
                          [this, &r] (double v) { r.settings.temperatureC = juce::jlimit (-20.0, 50.0, acoustics::Units::temperatureFromDisplay (v)); edited(); }, 1).release());
    c.add (props::number ("Humidity (%)", [&r] { return r.settings.humidityPct; }, [this, &r] (double v) { r.settings.humidityPct = juce::jlimit (1.0, 100.0, v); edited(); }, 0).release());

    const auto mesh = rc::buildAcousticMesh (r.scene, r.materials);
    c.add (props::info ("Volume", acoustics::Units::volume (mesh.volume)).release());
    c.add (props::info ("Size (W x D x H)", acoustics::Units::dimensions (mesh.boundsMax.x - mesh.boundsMin.x, mesh.boundsMax.y - mesh.boundsMin.y,
                                                                         mesh.boundsMax.z - mesh.boundsMin.z)).release());
    c.add (props::info ("Surface area", acoustics::Units::area (mesh.totalArea) + ", " + juce::String ((int) mesh.surfaces.size()) + " surfaces").release());
    juce::String ismText ("shoebox lattice (Allen & Berkley)");
    if (! mesh.isShoebox)
    {
        const auto plan = rc::planGeneralIsm (mesh, r.settings);
        int minor = 0;
        for (auto f : plan.minor) minor += f ? 1 : 0;
        ismText = "general mesh, order " + juce::String (plan.order);
        if (minor > 0) ismText << " (" << minor << " small faces: order " << plan.minorOrder << ")";
    }
    c.add (props::info ("Image sources", ismText).release());
    for (auto& w : mesh.warnings) c.add (props::info ("Warning", s (w)).release());

    c.add (new props::Button ("Add", "Add speaker", [this]
    {
        auto& rr = doc.room;
        rc::Speaker sp;
        sp.id = "spk" + std::to_string (juce::Time::currentTimeMillis() % 100000);
        sp.name = "Speaker " + std::to_string (rr.speakers.size() + 1);
        const auto mesh2 = rc::buildAcousticMesh (rr.scene, rr.materials);
        sp.position = (mesh2.boundsMin + mesh2.boundsMax) * 0.5;
        rc::applySpeakerTypeDefaults (sp);
        if (! rr.listeners.empty()) rc::aimSpeakerAt (sp, rr.listeners.front().position);
        rr.speakers.push_back (sp);
        edited();
        structureChanged ({ Pick::Speaker, -1, -1, (int) rr.speakers.size() - 1, sp.position });
    }));
    c.add (new props::Button ("", "Add listener seat", [this]
    {
        auto& rr = doc.room;
        rc::Listener l;
        l.id = "seat" + std::to_string (juce::Time::currentTimeMillis() % 100000);
        l.name = "Seat " + std::to_string (rr.listeners.size() + 1);
        const auto mesh2 = rc::buildAcousticMesh (rr.scene, rr.materials);
        l.position = (mesh2.boundsMin + mesh2.boundsMax) * 0.5;
        rr.listeners.push_back (l);
        edited();
        structureChanged ({ Pick::Listener, -1, -1, (int) rr.listeners.size() - 1, l.position });
    }));
    c.add (new props::Button ("", "Add box obstacle", [this]
    {
        auto& rr = doc.room;
        const auto mesh2 = rc::buildAcousticMesh (rr.scene, rr.materials);
        const rc::Vec3 centre = (mesh2.boundsMin + mesh2.boundsMax) * 0.5;
        const rc::Vec3 lo { centre.x - 0.25, centre.y - 0.25, mesh2.boundsMin.z + 0.01 };
        const std::string mat = rr.materials.empty() ? std::string ("plywood_panel") : rr.materials.front().id;
        doc.useMaterial (mat);
        rr.scene.solids.push_back (rc::makeBox ("Box " + std::to_string (rr.scene.solids.size()), rc::SolidRole::Obstacle,
                                                lo, lo + rc::Vec3 { 0.5, 0.5, 0.5 }, { mat, mat, mat, mat, mat, mat }));
        edited();
        structureChanged ({ Pick::Face, (int) rr.scene.solids.size() - 1, -1, -1, {} });
    }));
}

// ---- solid ----------------------------------------------------------------------------------
void Inspector::addSolidProperties (juce::Array<juce::PropertyComponent*>& c)
{
    auto& room = doc.room;
    const int si = sel.solid;
    heading = "Solid: " + s (room.scene.solids[(size_t) si].name);
    auto solid = [&room, si]() -> rc::Solid& { return room.scene.solids[(size_t) si]; };

    c.add (new props::Text ("Name", [solid] { return s (solid().name); }, [this, solid] (const juce::String& t) { solid().name = t.toStdString(); edited(); }));
    c.add (new props::Choice ("Role", roles(), [solid] { return (int) solid().role; }, [this, solid] (int i)
    {
        solid().role = (rc::SolidRole) i;
        if (solid().role != rc::SolidRole::Panel) rc::orientSolid (solid());
        edited();
    }));

    juce::StringArray matNames;
    for (auto& m : doc.library) matNames.add (s (m.name));
    c.add (new props::Choice ("All faces material", matNames, [] { return -1; }, [this, solid] (int i)
    {
        if (i < 0 || i >= (int) doc.library.size()) return;
        const auto id = doc.library[(size_t) i].id;
        doc.useMaterial (id);
        for (auto& f : solid().faces) f.materialId = id;
        doc.pruneMaterials();
        edited();
    }));

    for (int axis = 0; axis < 3; ++axis)
    {
        const char* names[] = { "Move X by", "Move Y by", "Move Z by" };
        c.add (props::length (props::withUnit (names[axis]), [] { return 0.0; }, [this, solid, axis] (double v)
        {
            rc::Vec3 off;
            off[axis] = v;
            rc::translateSolid (solid(), off);
            edited();
        }).release());
    }

    std::string rep;
    const bool closed = rc::isWatertight (solid(), &rep);
    c.add (props::info ("Topology", closed ? juce::String ("closed (watertight)") : s (rep)).release());
    c.add (props::info ("Volume", acoustics::Units::volume (std::abs (rc::signedVolume (solid())))).release());
    c.add (props::info ("Faces / vertices", juce::String ((int) solid().faces.size()) + " / " + juce::String ((int) solid().vertices.size())).release());

    c.add (new props::Button ("", "Duplicate solid", [this, si]
    {
        auto copy = doc.room.scene.solids[(size_t) si];
        copy.name += " copy";
        rc::translateSolid (copy, { 0.2, 0.2, 0 });
        doc.room.scene.solids.push_back (copy);
        edited();
        structureChanged ({ Pick::Face, (int) doc.room.scene.solids.size() - 1, -1, -1, {} });
    }));
    c.add (new props::Button ("", "Delete solid", [this, si]
    {
        doc.room.scene.solids.erase (doc.room.scene.solids.begin() + si);
        doc.pruneMaterials();
        edited();
        structureChanged ({});
    }));
}

// ---- face -----------------------------------------------------------------------------------
void Inspector::addFaceProperties (juce::Array<juce::PropertyComponent*>& c)
{
    auto& room = doc.room;
    const int si = sel.solid, fi = sel.face;
    auto face = [&room, si, fi]() -> rc::Face& { return room.scene.solids[(size_t) si].faces[(size_t) fi]; };
    heading = "Face: " + s (room.scene.solids[(size_t) si].name) + " / " + s (face().name);
    showPreview = true;

    c.add (new props::Text ("Name", [face] { return s (face().name); }, [this, face] (const juce::String& t) { face().name = t.toStdString(); edited(); }));

    juce::StringArray matNames;
    for (auto& m : doc.library) matNames.add (s (m.name) + "  [" + rc::toString (m.method) + "]");
    c.add (new props::Choice ("Material", matNames, [this, face]
    {
        for (int i = 0; i < (int) doc.library.size(); ++i)
            if (doc.library[(size_t) i].id == face().materialId) return i;
        return -1;
    }, [this, face] (int i)
    {
        if (i < 0 || i >= (int) doc.library.size()) return;
        face().materialId = doc.library[(size_t) i].id;
        doc.useMaterial (face().materialId);
        doc.pruneMaterials();
        edited();
    }));
    c.add (props::number ("Scattering override (-1 = material)", [face] { return face().scatteringOverride; },
                          [this, face] (double v) { face().scatteringOverride = v < 0 ? -1.0 : juce::jlimit (0.0, 1.0, v); edited(); }, 2).release());

    const auto poly = rc::facePolygon (room.scene.solids[(size_t) si], face());
    const auto n = rc::polygonNormal (poly);
    c.add (props::info ("Area", acoustics::Units::area (0.5 * rc::length (n), 2)).release());
    c.add (props::info ("Air-side normal", vec (rc::normalize (n))).release());
    if (auto* m = room.findMaterial (face().materialId))
    {
        c.add (props::info ("Data", juce::String (rc::toString (m->method)) + ", " + rc::toString (m->incidence)).release());
        c.add (props::info ("Source", s (m->source)).release());
        if (! m->doi.empty()) c.add (props::info ("DOI", s (m->doi)).release());
    }
}

// ---- speaker --------------------------------------------------------------------------------
void Inspector::addSpeakerProperties (juce::Array<juce::PropertyComponent*>& c)
{
    auto& room = doc.room;
    const int i = sel.index;
    auto spk = [&room, i]() -> rc::Speaker& { return room.speakers[(size_t) i]; };
    heading = "Speaker: " + s (spk().name);

    c.add (new props::Text ("Name", [spk] { return s (spk().name); }, [this, spk] (const juce::String& t) { spk().name = t.toStdString(); edited(); }));
    c.add (new props::Choice ("Type", speakerTypes(), [spk] { return (int) spk().type; }, [this, spk] (int v)
    {
        const auto routing = spk().routing;
        spk().type = (rc::SpeakerType) v;
        rc::applySpeakerTypeDefaults (spk());
        if (spk().type != rc::SpeakerType::Subwoofer) spk().routing = routing;
        spk().radiusM = 0;
        edited();
        structureChanged ({ Pick::Speaker, -1, -1, sel.index, {} });   // refresh crossover fields
    }));
    c.add (new props::Choice ("Input routing", routings(), [spk] { return (int) spk().routing; }, [this, spk] (int v) { spk().routing = (rc::SpeakerRouting) v; edited(); }));
    const char* axes[] = { "X", "Y", "Z" };
    const char* hints[] = { "+right", "+forward", "+up" };
    for (int a = 0; a < 3; ++a)
        c.add (props::length (props::withUnit (axes[a], hints[a]), [spk, a] { return spk().position[a]; }, [this, spk, a] (double v) { spk().position[a] = v; edited(); }).release());
    c.add (props::number ("Aim yaw (deg, +left)", [spk] { return spk().yawDeg; }, [this, spk] (double v) { spk().yawDeg = v; edited(); }, 1).release());
    c.add (props::number ("Aim pitch (deg, +up)", [spk] { return spk().pitchDeg; }, [this, spk] (double v) { spk().pitchDeg = juce::jlimit (-90.0, 90.0, v); edited(); }, 1).release());
    c.add (props::number ("Gain (dB)", [spk] { return spk().gainDb; }, [this, spk] (double v) { spk().gainDb = juce::jlimit (-40.0, 20.0, v); edited(); }, 1).release());
    c.add (props::number ("Delay (ms)", [spk] { return spk().delayMs; }, [this, spk] (double v) { spk().delayMs = juce::jlimit (0.0, 100.0, v); edited(); }, 2).release());
    c.add (new props::Bool ("Polarity", "Inverted", [spk] { return spk().invertPolarity; }, [this, spk] (bool b) { spk().invertPolarity = b; edited(); }));
    c.add (props::number ("High-pass (Hz, 0=off)", [spk] { return spk().highPassHz; }, [this, spk] (double v) { spk().highPassHz = juce::jlimit (0.0, 20000.0, v); edited(); }, 0).release());
    c.add (new props::Choice ("High-pass shape", { "LR4 crossover (-6 dB at f)", "Vented box, 24 dB/oct (-3 dB at f)", "Sealed box, 12 dB/oct (-3 dB at f)" },
                              [spk] { return (int) spk().highPassShape; }, [this, spk] (int v) { spk().highPassShape = (rc::HighPassShape) v; edited(); }));
    c.add (props::number ("Low-pass LR4 (Hz, 0=off)", [spk] { return spk().lowPassHz; }, [this, spk] (double v) { spk().lowPassHz = juce::jlimit (0.0, 20000.0, v); edited(); }, 0).release());
    c.add (props::length (props::withUnit ("Piston radius", "0=type", true), [spk] { return spk().radiusM; }, [this, spk] (double v) { spk().radiusM = juce::jlimit (0.0, 0.5, v); edited(); }, true).release());
    c.add (props::info ("Effective radius", acoustics::Units::small (spk().effectiveRadius(), 2) + " (beams above ~"
                         + juce::String ((int) (rc::kSpeedOfSound / (2.0 * rc::kPi * spk().effectiveRadius()))) + " Hz, ka = 1)").release());
    c.add (props::length (props::withUnit ("Coax tweeter radius", "0=none", true), [spk] { return spk().coaxTweeterRadiusM; }, [this, spk] (double v) { spk().coaxTweeterRadiusM = juce::jlimit (0.0, 0.1, v); edited(); }, true).release());
    c.add (props::number ("Coax crossover (Hz)", [spk] { return spk().coaxCrossoverHz; }, [this, spk] (double v) { spk().coaxCrossoverHz = juce::jlimit (500.0, 20000.0, v); edited(); }, 0).release());

    c.add (new props::Button ("", "Aim at active listener", [this, spk]
    {
        if (doc.room.listeners.empty()) return;
        const int l = juce::jlimit (0, (int) doc.room.listeners.size() - 1, activeListener);
        rc::aimSpeakerAt (spk(), doc.room.listeners[(size_t) l].position);
        edited();
        structureChanged ({ Pick::Speaker, -1, -1, sel.index, {} });
    }));
    c.add (new props::Button ("", "Duplicate speaker", [this, i]
    {
        auto copy = doc.room.speakers[(size_t) i];
        copy.id += "_copy";
        copy.name += " copy";
        copy.position.x = -copy.position.x;   // mirror across x = 0 (handy for L/R pairs)
        if (copy.routing == rc::SpeakerRouting::Left) copy.routing = rc::SpeakerRouting::Right;
        else if (copy.routing == rc::SpeakerRouting::Right) copy.routing = rc::SpeakerRouting::Left;
        copy.yawDeg = -copy.yawDeg;
        doc.room.speakers.push_back (copy);
        edited();
        structureChanged ({ Pick::Speaker, -1, -1, (int) doc.room.speakers.size() - 1, {} });
    }));
    c.add (new props::Button ("", "Delete speaker", [this, i]
    {
        doc.room.speakers.erase (doc.room.speakers.begin() + i);
        edited();
        structureChanged ({});
    }));
}

// ---- listener -------------------------------------------------------------------------------
void Inspector::addListenerProperties (juce::Array<juce::PropertyComponent*>& c)
{
    auto& room = doc.room;
    const int i = sel.index;
    auto lis = [&room, i]() -> rc::Listener& { return room.listeners[(size_t) i]; };
    heading = "Listener: " + s (lis().name);

    c.add (new props::Text ("Name", [lis] { return s (lis().name); }, [this, lis] (const juce::String& t) { lis().name = t.toStdString(); edited(); }));
    const char* axes[] = { "X", "Y", "Z" };
    const char* hints[] = { "+right", "+forward", "+up, ear height" };
    for (int a = 0; a < 3; ++a)
        c.add (props::length (props::withUnit (axes[a], hints[a]), [lis, a] { return lis().position[a]; }, [this, lis, a] (double v) { lis().position[a] = v; edited(); }).release());
    c.add (props::number ("Facing yaw (deg, +left)", [lis] { return lis().yawDeg; }, [this, lis] (double v) { lis().yawDeg = v; edited(); }, 1).release());
    c.add (new props::Button ("", "Duplicate seat", [this, i]
    {
        auto copy = doc.room.listeners[(size_t) i];
        copy.id += "_copy";
        copy.name += " copy";
        copy.position.x = -copy.position.x;
        doc.room.listeners.push_back (copy);
        edited();
        structureChanged ({ Pick::Listener, -1, -1, (int) doc.room.listeners.size() - 1, {} });
    }));
    c.add (new props::Button ("", "Delete seat", [this, i]
    {
        doc.room.listeners.erase (doc.room.listeners.begin() + i);
        edited();
        structureChanged ({});
    }));
}

// ---- preview + layout -----------------------------------------------------------------------
void Inspector::updatePreview()
{
    if (! showPreview || sel.kind != Pick::Face || sel.solid < 0 || sel.solid >= (int) doc.room.scene.solids.size()) return;
    const auto& solid = doc.room.scene.solids[(size_t) sel.solid];
    if (sel.face < 0 || sel.face >= (int) solid.faces.size()) return;
    preview.clearSeries();
    if (auto* m = doc.room.findMaterial (solid.faces[(size_t) sel.face].materialId))
    {
        PlotComponent::Series a;
        a.name = "absorption";
        a.x.assign (rc::kBandCentres.begin(), rc::kBandCentres.end());
        a.y.assign (m->absorption.begin(), m->absorption.end());
        a.markers = true;
        preview.addSeries (a);
        PlotComponent::Series sc;
        sc.name = "scattering";
        sc.x = a.x;
        sc.y.assign (m->scattering.begin(), m->scattering.end());
        sc.colour = colours::series (1);
        sc.dashed = true;
        preview.addSeries (sc);
        preview.setTitle (s (m->name));
    }
}

void Inspector::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    g.setColour (colours::accent);
    g.setFont (uiFont (15.0f, true));
    g.drawFittedText (heading, getLocalBounds().removeFromTop (30).reduced (10, 0), juce::Justification::centredLeft, 1);
}

void Inspector::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (30);
    if (showPreview) preview.setBounds (r.removeFromBottom (200).reduced (4));
    panel.setBounds (r);
}
