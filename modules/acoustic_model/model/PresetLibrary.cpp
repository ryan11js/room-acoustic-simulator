namespace acoustics
{
juce::File PresetLibrary::appDataFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Prototype Audio").getChildFile ("Acoustic Space");
}

juce::File PresetLibrary::userRoomsFolder() { return appDataFolder().getChildFile ("Rooms"); }
juce::File PresetLibrary::userMaterialsFile() { return appDataFolder().getChildFile ("user_materials.json"); }

juce::String PresetLibrary::safeFileName (const juce::String& roomName)
{
    auto s = juce::File::createLegalFileName (roomName.trim());
    return s.isEmpty() ? juce::String ("Untitled") : s;
}

std::vector<PresetLibrary::Entry> PresetLibrary::scan()
{
    std::vector<Entry> out;
    for (auto& n : rc::factoryPresetNames())
        out.push_back ({ juce::String (n), true, {} });

    auto folder = userRoomsFolder();
    if (folder.isDirectory())
    {
        auto files = folder.findChildFiles (juce::File::findFiles, false, "*.room");
        files.sort();
        for (auto& f : files)
            out.push_back ({ f.getFileNameWithoutExtension(), false, f });
    }
    return out;
}

bool PresetLibrary::load (const Entry& e, rc::RoomModel& room, juce::String& error)
{
    if (e.isFactory)
    {
        room = rc::makeFactoryPreset (e.name.toStdString());
        if (room.scene.solids.empty()) { error = "Unknown factory preset " + e.name; return false; }
        return true;
    }
    return RoomJson::load (e.file, room, error);
}

std::vector<rc::Material> PresetLibrary::loadUserMaterials()
{
    std::vector<rc::Material> out;
    auto f = userMaterialsFile();
    if (! f.existsAsFile()) return out;
    juce::var v;
    if (juce::JSON::parse (f.loadFileAsString(), v).failed()) return out;
    if (auto* a = v.getArray())
        for (auto& mv : *a)
        {
            rc::Material m;
            if (RoomJson::materialFromVar (mv, m)) out.push_back (m);
        }
    return out;
}

bool PresetLibrary::saveUserMaterials (const std::vector<rc::Material>& materials)
{
    juce::Array<juce::var> a;
    for (auto& m : materials) a.add (RoomJson::materialToVar (m));
    auto f = userMaterialsFile();
    f.getParentDirectory().createDirectory();
    return f.replaceWithText (juce::JSON::toString (juce::var (a), false));
}

std::vector<rc::Material> PresetLibrary::allMaterials()
{
    auto all = rc::builtInMaterials();
    for (auto& m : loadUserMaterials())
    {
        bool replaced = false;
        for (auto& existing : all)
            if (existing.id == m.id) { existing = m; replaced = true; }
        if (! replaced) all.push_back (m);
    }
    return all;
}
} // namespace acoustics
