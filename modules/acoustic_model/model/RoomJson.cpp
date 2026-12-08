namespace acoustics
{
namespace
{
juce::var vecToVar (const rc::Vec3& v)
{
    juce::Array<juce::var> a;
    a.add (v.x); a.add (v.y); a.add (v.z);
    return a;
}

rc::Vec3 varToVec (const juce::var& v)
{
    if (auto* a = v.getArray(); a != nullptr && a->size() >= 3)
        return { (double) (*a)[0], (double) (*a)[1], (double) (*a)[2] };
    return {};
}

juce::var bandsToVar (const rc::BandArray& b)
{
    juce::Array<juce::var> a;
    for (double x : b) a.add (x);
    return a;
}

rc::BandArray varToBands (const juce::var& v, double def = 0.0)
{
    rc::BandArray b = rc::bandsFill (def);
    if (auto* a = v.getArray())
        for (int i = 0; i < juce::jmin (a->size(), rc::kNumBands); ++i)
            b[(size_t) i] = (double) (*a)[i];
    return b;
}

juce::var doublesToVar (const std::vector<double>& d)
{
    juce::Array<juce::var> a;
    for (double x : d) a.add (x);
    return a;
}

std::vector<double> varToDoubles (const juce::var& v)
{
    std::vector<double> out;
    if (auto* a = v.getArray())
        for (auto& x : *a) out.push_back ((double) x);
    return out;
}

juce::String str (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
std::string sstr (const juce::var& v) { return v.toString().toStdString(); }

double num (const juce::DynamicObject* o, const char* key, double def)
{
    return o != nullptr && o->hasProperty (key) ? (double) o->getProperty (key) : def;
}
} // namespace

// ---- enums ---------------------------------------------------------------------------------
juce::String RoomJson::toString (rc::SpeakerType t) { return rc::toString (t); }
rc::SpeakerType RoomJson::speakerTypeFromString (const juce::String& s)
{
    for (auto t : { rc::SpeakerType::Tweeter, rc::SpeakerType::Midrange, rc::SpeakerType::FullRange,
                    rc::SpeakerType::Woofer, rc::SpeakerType::Subwoofer })
        if (s.equalsIgnoreCase (rc::toString (t))) return t;
    return rc::SpeakerType::FullRange;
}
juce::String RoomJson::toString (rc::SpeakerRouting r) { return rc::toString (r); }
rc::SpeakerRouting RoomJson::routingFromString (const juce::String& s)
{
    for (auto r : { rc::SpeakerRouting::Left, rc::SpeakerRouting::Right, rc::SpeakerRouting::Mono, rc::SpeakerRouting::Sub })
        if (s.equalsIgnoreCase (rc::toString (r))) return r;
    return rc::SpeakerRouting::Mono;
}
juce::String RoomJson::toString (rc::SolidRole r) { return rc::toString (r); }
rc::SolidRole RoomJson::roleFromString (const juce::String& s)
{
    for (auto r : { rc::SolidRole::Shell, rc::SolidRole::Obstacle, rc::SolidRole::Panel })
        if (s.equalsIgnoreCase (rc::toString (r))) return r;
    return rc::SolidRole::Obstacle;
}

// ---- materials -------------------------------------------------------------------------------
juce::var RoomJson::materialToVar (const rc::Material& m)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("id", str (m.id));
    o->setProperty ("name", str (m.name));
    o->setProperty ("category", str (m.category));
    o->setProperty ("absorption", bandsToVar (m.absorption));
    o->setProperty ("scattering", bandsToVar (m.scattering));
    juce::Array<juce::var> measured;
    for (bool b : m.measured) measured.add (b);
    o->setProperty ("measured", measured);
    o->setProperty ("incidence", m.incidence == rc::Incidence::Normal ? "normal" : "random");
    o->setProperty ("method", (int) m.method);
    o->setProperty ("methodName", rc::toString (m.method));
    o->setProperty ("thicknessMm", m.thicknessMm);
    o->setProperty ("densityKgM3", m.densityKgM3);
    o->setProperty ("source", str (m.source));
    o->setProperty ("doi", str (m.doi));
    o->setProperty ("notes", str (m.notes));
    o->setProperty ("colour", juce::String::toHexString ((juce::int64) m.colour).paddedLeft ('0', 8));
    return juce::var (o);
}

bool RoomJson::materialFromVar (const juce::var& v, rc::Material& m)
{
    auto* o = v.getDynamicObject();
    if (o == nullptr) return false;
    m.id = sstr (o->getProperty ("id"));
    if (m.id.empty()) return false;
    m.name = sstr (o->getProperty ("name"));
    m.category = sstr (o->getProperty ("category"));
    m.absorption = varToBands (o->getProperty ("absorption"), 0.05);
    m.scattering = varToBands (o->getProperty ("scattering"), 0.1);
    m.measured.fill (false);
    if (auto* a = o->getProperty ("measured").getArray())
        for (int i = 0; i < juce::jmin (a->size(), rc::kNumBands); ++i) m.measured[(size_t) i] = (bool) (*a)[i];
    m.incidence = o->getProperty ("incidence").toString() == "normal" ? rc::Incidence::Normal : rc::Incidence::Random;
    m.method = (rc::MeasurementMethod) juce::jlimit (0, 5, (int) num (o, "method", 0));
    m.thicknessMm = num (o, "thicknessMm", 0);
    m.densityKgM3 = num (o, "densityKgM3", 0);
    m.source = sstr (o->getProperty ("source"));
    m.doi = sstr (o->getProperty ("doi"));
    m.notes = sstr (o->getProperty ("notes"));
    m.colour = (std::uint32_t) o->getProperty ("colour").toString().getHexValue64();
    if (m.colour == 0) m.colour = 0xff8a9099;
    return true;
}

// ---- room -----------------------------------------------------------------------------------
juce::var RoomJson::toVar (const rc::RoomModel& room)
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("format", "acoustic-space-room");
    root->setProperty ("version", 1);
    root->setProperty ("name", str (room.name));
    root->setProperty ("description", str (room.description));

    auto* st = new juce::DynamicObject();
    st->setProperty ("ismOrder", room.settings.ismOrder);
    st->setProperty ("finiteReflectors", room.settings.finiteReflectors);
    st->setProperty ("shoeboxIsmTimeS", room.settings.shoeboxIsmTimeS);
    st->setProperty ("rayCount", room.settings.rayCount);
    st->setProperty ("maxTimeS", room.settings.maxTimeS);
    st->setProperty ("receiverRadiusM", room.settings.receiverRadiusM);
    st->setProperty ("temperatureC", room.settings.temperatureC);
    st->setProperty ("humidityPct", room.settings.humidityPct);
    st->setProperty ("seed", (juce::int64) room.settings.seed);
    root->setProperty ("settings", juce::var (st));

    juce::Array<juce::var> mats;
    for (auto& m : room.materials) mats.add (materialToVar (m));
    root->setProperty ("materials", mats);

    juce::Array<juce::var> solids;
    for (auto& s : room.scene.solids)
    {
        auto* so = new juce::DynamicObject();
        so->setProperty ("name", str (s.name));
        so->setProperty ("role", toString (s.role));
        juce::Array<juce::var> verts;
        for (auto& v : s.vertices) verts.add (vecToVar (v));
        so->setProperty ("vertices", verts);
        juce::Array<juce::var> faces;
        for (auto& f : s.faces)
        {
            auto* fo = new juce::DynamicObject();
            fo->setProperty ("name", str (f.name));
            fo->setProperty ("material", str (f.materialId));
            juce::Array<juce::var> idx;
            for (int i : f.indices) idx.add (i);
            fo->setProperty ("indices", idx);
            if (f.scatteringOverride >= 0) fo->setProperty ("scattering", f.scatteringOverride);
            faces.add (juce::var (fo));
        }
        so->setProperty ("faces", faces);
        solids.add (juce::var (so));
    }
    root->setProperty ("solids", solids);

    juce::Array<juce::var> spk;
    for (auto& s : room.speakers)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", str (s.id));
        o->setProperty ("name", str (s.name));
        o->setProperty ("type", toString (s.type));
        o->setProperty ("position", vecToVar (s.position));
        o->setProperty ("yaw", s.yawDeg);
        o->setProperty ("pitch", s.pitchDeg);
        o->setProperty ("gainDb", s.gainDb);
        o->setProperty ("delayMs", s.delayMs);
        o->setProperty ("invert", s.invertPolarity);
        o->setProperty ("routing", toString (s.routing));
        o->setProperty ("highPassHz", s.highPassHz);
        if (s.highPassShape != rc::HighPassShape::Crossover)
            o->setProperty ("highPassShape", s.highPassShape == rc::HighPassShape::Vented ? "vented" : "sealed");
        o->setProperty ("lowPassHz", s.lowPassHz);
        o->setProperty ("radiusM", s.radiusM);
        if (s.coaxTweeterRadiusM > 0)
        {
            o->setProperty ("coaxTweeterRadiusM", s.coaxTweeterRadiusM);
            o->setProperty ("coaxCrossoverHz", s.coaxCrossoverHz);
        }
        spk.add (juce::var (o));
    }
    root->setProperty ("speakers", spk);

    juce::Array<juce::var> lis;
    for (auto& l : room.listeners)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", str (l.id));
        o->setProperty ("name", str (l.name));
        o->setProperty ("position", vecToVar (l.position));
        o->setProperty ("yaw", l.yawDeg);
        lis.add (juce::var (o));
    }
    root->setProperty ("listeners", lis);

    juce::Array<juce::var> refs;
    for (auto& r : room.references)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("metric", str (r.metric));
        o->setProperty ("label", str (r.label));
        o->setProperty ("citation", str (r.citation));
        o->setProperty ("frequencies", doublesToVar (r.frequencies));
        o->setProperty ("values", doublesToVar (r.values));
        refs.add (juce::var (o));
    }
    root->setProperty ("references", refs);
    return juce::var (root);
}

bool RoomJson::fromVar (const juce::var& v, rc::RoomModel& room, juce::String& error)
{
    auto* root = v.getDynamicObject();
    if (root == nullptr) { error = "Not a JSON object"; return false; }
    if (root->getProperty ("format").toString() != "acoustic-space-room") { error = "Not an Acoustic Space room file"; return false; }

    rc::RoomModel r;
    r.name = sstr (root->getProperty ("name"));
    r.description = sstr (root->getProperty ("description"));

    if (auto* st = root->getProperty ("settings").getDynamicObject())
    {
        r.settings.ismOrder = (int) num (st, "ismOrder", r.settings.ismOrder);
        if (st->hasProperty ("finiteReflectors")) r.settings.finiteReflectors = (bool) st->getProperty ("finiteReflectors");
        r.settings.shoeboxIsmTimeS = num (st, "shoeboxIsmTimeS", r.settings.shoeboxIsmTimeS);
        r.settings.rayCount = (int) num (st, "rayCount", r.settings.rayCount);
        r.settings.maxTimeS = num (st, "maxTimeS", 0);
        r.settings.receiverRadiusM = num (st, "receiverRadiusM", 0);
        r.settings.temperatureC = num (st, "temperatureC", 20);
        r.settings.humidityPct = num (st, "humidityPct", 50);
        r.settings.seed = (std::uint64_t) (juce::int64) st->getProperty ("seed");
        if (r.settings.seed == 0) r.settings.seed = 12345;
    }

    if (auto* a = root->getProperty ("materials").getArray())
        for (auto& mv : *a)
        {
            rc::Material m;
            if (materialFromVar (mv, m)) r.materials.push_back (m);
        }

    if (auto* a = root->getProperty ("solids").getArray())
        for (auto& sv : *a)
        {
            auto* so = sv.getDynamicObject();
            if (so == nullptr) continue;
            rc::Solid s;
            s.name = sstr (so->getProperty ("name"));
            s.role = roleFromString (so->getProperty ("role").toString());
            if (auto* va = so->getProperty ("vertices").getArray())
                for (auto& vv : *va) s.vertices.push_back (varToVec (vv));
            if (auto* fa = so->getProperty ("faces").getArray())
                for (auto& fv : *fa)
                {
                    auto* fo = fv.getDynamicObject();
                    if (fo == nullptr) continue;
                    rc::Face f;
                    f.name = sstr (fo->getProperty ("name"));
                    f.materialId = sstr (fo->getProperty ("material"));
                    f.scatteringOverride = num (fo, "scattering", -1.0);
                    if (auto* ia = fo->getProperty ("indices").getArray())
                        for (auto& iv : *ia)
                        {
                            const int idx = (int) iv;
                            if (idx < 0 || idx >= (int) s.vertices.size()) { error = "Face index out of range in " + str (s.name); return false; }
                            f.indices.push_back (idx);
                        }
                    if (f.indices.size() >= 3) s.faces.push_back (f);
                }
            r.scene.solids.push_back (s);
        }

    if (auto* a = root->getProperty ("speakers").getArray())
        for (auto& sv : *a)
        {
            auto* o = sv.getDynamicObject();
            if (o == nullptr) continue;
            rc::Speaker s;
            s.id = sstr (o->getProperty ("id"));
            s.name = sstr (o->getProperty ("name"));
            s.type = speakerTypeFromString (o->getProperty ("type").toString());
            s.position = varToVec (o->getProperty ("position"));
            s.yawDeg = num (o, "yaw", 0);
            s.pitchDeg = num (o, "pitch", 0);
            s.gainDb = num (o, "gainDb", 0);
            s.delayMs = num (o, "delayMs", 0);
            s.invertPolarity = (bool) o->getProperty ("invert");
            s.routing = routingFromString (o->getProperty ("routing").toString());
            s.highPassHz = num (o, "highPassHz", 0);
            {
                const auto shape = o->getProperty ("highPassShape").toString();
                s.highPassShape = shape == "vented" ? rc::HighPassShape::Vented
                                : shape == "sealed" ? rc::HighPassShape::Sealed : rc::HighPassShape::Crossover;
            }
            s.lowPassHz = num (o, "lowPassHz", 0);
            s.radiusM = num (o, "radiusM", 0);
            s.coaxTweeterRadiusM = num (o, "coaxTweeterRadiusM", 0);
            s.coaxCrossoverHz = num (o, "coaxCrossoverHz", 3000);
            r.speakers.push_back (s);
        }

    if (auto* a = root->getProperty ("listeners").getArray())
        for (auto& lv : *a)
        {
            auto* o = lv.getDynamicObject();
            if (o == nullptr) continue;
            rc::Listener l;
            l.id = sstr (o->getProperty ("id"));
            l.name = sstr (o->getProperty ("name"));
            l.position = varToVec (o->getProperty ("position"));
            l.yawDeg = num (o, "yaw", 0);
            r.listeners.push_back (l);
        }

    if (auto* a = root->getProperty ("references").getArray())
        for (auto& rv : *a)
        {
            auto* o = rv.getDynamicObject();
            if (o == nullptr) continue;
            rc::ReferenceCurve c;
            c.metric = sstr (o->getProperty ("metric"));
            c.label = sstr (o->getProperty ("label"));
            c.citation = sstr (o->getProperty ("citation"));
            c.frequencies = varToDoubles (o->getProperty ("frequencies"));
            c.values = varToDoubles (o->getProperty ("values"));
            r.references.push_back (c);
        }

    rc::syncMaterialsFromLibrary (r);
    room = std::move (r);
    return true;
}

juce::String RoomJson::toString (const rc::RoomModel& room)
{
    return juce::JSON::toString (toVar (room), false);
}

bool RoomJson::fromString (const juce::String& json, rc::RoomModel& room, juce::String& error)
{
    juce::var v;
    const auto res = juce::JSON::parse (json, v);
    if (res.failed()) { error = res.getErrorMessage(); return false; }
    return fromVar (v, room, error);
}

bool RoomJson::save (const rc::RoomModel& room, const juce::File& file, juce::String& error)
{
    file.getParentDirectory().createDirectory();
    if (! file.replaceWithText (toString (room))) { error = "Could not write " + file.getFullPathName(); return false; }
    return true;
}

bool RoomJson::load (const juce::File& file, rc::RoomModel& room, juce::String& error)
{
    if (! file.existsAsFile()) { error = "File not found: " + file.getFullPathName(); return false; }
    return fromString (file.loadFileAsString(), room, error);
}
} // namespace acoustics
