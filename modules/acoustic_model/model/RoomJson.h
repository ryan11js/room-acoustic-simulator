#pragma once

namespace acoustics
{
/** JSON (.room) serialisation of rc::RoomModel and rc::Material. */
struct RoomJson
{
    static juce::var toVar (const rc::RoomModel& room);
    static bool fromVar (const juce::var& v, rc::RoomModel& room, juce::String& error);

    static juce::String toString (const rc::RoomModel& room);
    static bool fromString (const juce::String& json, rc::RoomModel& room, juce::String& error);

    static bool save (const rc::RoomModel& room, const juce::File& file, juce::String& error);
    static bool load (const juce::File& file, rc::RoomModel& room, juce::String& error);

    static juce::var materialToVar (const rc::Material& m);
    static bool materialFromVar (const juce::var& v, rc::Material& m);

    static juce::String toString (rc::SpeakerType);
    static rc::SpeakerType speakerTypeFromString (const juce::String&);
    static juce::String toString (rc::SpeakerRouting);
    static rc::SpeakerRouting routingFromString (const juce::String&);
    static juce::String toString (rc::SolidRole);
    static rc::SolidRole roleFromString (const juce::String&);
};
} // namespace acoustics
