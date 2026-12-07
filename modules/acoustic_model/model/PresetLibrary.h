#pragma once

namespace acoustics
{
/** Factory presets (built in code) + user .room files in the shared preset folder
    %APPDATA%\Prototype Audio\Acoustic Space\Rooms (Designer saves there, plugin scans there). */
class PresetLibrary
{
public:
    struct Entry
    {
        juce::String name;
        bool isFactory = false;
        juce::File file;
    };

    static juce::File appDataFolder();
    static juce::File userRoomsFolder();
    static juce::File userMaterialsFile();

    static std::vector<Entry> scan();
    static bool load (const Entry& e, rc::RoomModel& room, juce::String& error);

    /** Built-in materials followed by the user's custom materials. */
    static std::vector<rc::Material> allMaterials();
    static std::vector<rc::Material> loadUserMaterials();
    static bool saveUserMaterials (const std::vector<rc::Material>& materials);

    static juce::String safeFileName (const juce::String& roomName);
};
} // namespace acoustics
