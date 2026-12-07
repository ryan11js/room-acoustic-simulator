#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <acoustic_ui/acoustic_ui.h>

using Pick = acoustics::ui::RoomViewport::Pick;

/** The room being edited + the latest simulation of it. Broadcasts a change message on edits. */
class RoomDocument : public juce::ChangeBroadcaster
{
public:
    rc::RoomModel room;
    juce::File file;
    bool dirty = false;
    int version = 0;

    std::shared_ptr<const rc::SimulationResult> sim;
    int simVersion = -1;

    std::vector<rc::Material> library;   // built-in + user materials (+ any extra room materials)

    RoomDocument() { replaceRoom (rc::makeFactoryPreset ("Recording Studio"), {}); }

    void edited()
    {
        ++version;
        dirty = true;
        sendChangeMessage();
    }

    void replaceRoom (rc::RoomModel r, const juce::File& f)
    {
        room = std::move (r);
        file = f;
        dirty = false;
        ++version;
        sim.reset();
        simVersion = -1;
        rebuildLibrary();
        sendChangeMessage();
    }

    void rebuildLibrary()
    {
        library = acoustics::PresetLibrary::allMaterials();
        for (auto& m : room.materials)
        {
            bool found = false;
            for (auto& l : library) found = found || l.id == m.id;
            if (! found) library.push_back (m);
        }
    }

    const rc::Material* libraryMaterial (const std::string& id) const
    {
        for (auto& m : library) if (m.id == id) return &m;
        return nullptr;
    }

    /** Make sure the room embeds a copy of material id (rooms are self-contained). */
    void useMaterial (const std::string& id)
    {
        if (room.findMaterial (id) != nullptr) return;
        if (auto* m = libraryMaterial (id)) room.materials.push_back (*m);
    }

    /** Drop embedded materials no face uses any more. */
    void pruneMaterials()
    {
        std::set<std::string> used;
        for (auto& s : room.scene.solids) for (auto& f : s.faces) used.insert (f.materialId);
        room.materials.erase (std::remove_if (room.materials.begin(), room.materials.end(),
                                              [&] (const rc::Material& m) { return ! used.count (m.id); }),
                              room.materials.end());
    }

    bool simIsCurrent() const { return sim != nullptr && simVersion == version; }

    juce::String title() const
    {
        return juce::String (room.name) + (dirty ? " *" : "") + (file.existsAsFile() ? "  -  " + file.getFileName() : juce::String());
    }
};
