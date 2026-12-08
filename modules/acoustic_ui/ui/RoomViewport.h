#pragma once

namespace acoustics::ui
{
/** Software-rendered 3D view of a room (painter's algorithm, flat shading, no OpenGL).
    Shell faces are drawn "cut away": walls whose air side faces the camera are filled, the ones
    between the camera and the interior are drawn as wireframe only, so you always see inside.
    Speakers are drawn as discs with aim arrows, listeners as heads with a nose. Drag to orbit,
    right-drag/shift-drag to pan, wheel to zoom, double-click to frame the room. */
class RoomViewport : public juce::Component
{
public:
    struct Pick
    {
        enum Kind { None, Face, Speaker, Listener };
        Kind kind = None;
        int solid = -1, face = -1, index = -1;
        rc::Vec3 point;
        bool operator== (const Pick& o) const { return kind == o.kind && solid == o.solid && face == o.face && index == o.index; }
    };

    RoomViewport();
    ~RoomViewport() override;

    /** Non-owning. Call roomChanged() after editing the model. */
    void setRoom (const rc::RoomModel* room);
    void roomChanged();
    void fitToRoom();

    void setActiveListener (int index)               { if (index != activeListener) { activeListener = index; repaint(); } }
    void setSpeakerEnabled (std::vector<bool> on)    { if (on != speakerOn) { speakerOn = std::move (on); repaint(); } }
    void setSelection (const Pick& p)                { if (! (p == selection)) { selection = p; repaint(); } }
    const Pick& getSelection() const                 { return selection; }
    void setShowLabels (bool b)                      { if (b != showLabels) { showLabels = b; repaint(); } }
    void setHeadYawOffset (double deg)               { if (deg != headYawOffset) { headYawOffset = deg; repaint(); } }
    /** Dimension lines (W x D x H of the room shell) and a volume readout. */
    void setShowDimensions (bool b)                  { if (b != showDimensions) { showDimensions = b; repaint(); } }

    /** Called on a click (no drag). */
    std::function<void (const Pick&)> onPick;

    Pick pickAt (juce::Point<float> screen) const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    struct View
    {
        rc::Vec3 eye, right, up, fwd;
        double focal = 1;
        juce::Point<float> centre;
    };
    View computeView() const;
    bool project (const View& v, const rc::Vec3& p, juce::Point<float>& out, double& depth) const;
    juce::Path projectPolygon (const View& v, const std::vector<rc::Vec3>& poly, double& meanDepth, bool& ok) const;
    void drawDimensions (juce::Graphics&, const View&) const;

    struct CachedFace
    {
        int solid = -1, face = -1;
        std::vector<rc::Vec3> poly;
        std::vector<std::array<int, 3>> tris;
        rc::Vec3 normal, centroid;
        juce::Colour colour;
        rc::SolidRole role = rc::SolidRole::Shell;
    };

    const rc::RoomModel* room = nullptr;
    std::vector<CachedFace> faces;
    rc::Vec3 boundsMin, boundsMax, shellMin, shellMax;
    double shellVolume = 0;
    bool showDimensions = true;
    int unitsListener = 0;

    double yaw = -35.0, pitch = 28.0, distance = 8.0, fovDeg = 45.0;
    rc::Vec3 target;
    int activeListener = 0;
    std::vector<bool> speakerOn;
    double headYawOffset = 0;
    Pick selection;
    bool showLabels = true;

    juce::Point<float> lastMouse;
    bool dragged = false;
    bool autoFit = true;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoomViewport)
};
} // namespace acoustics::ui
