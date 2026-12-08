#pragma once

namespace acoustics
{
/** Display units. The room model and all physics stay in SI (metres, deg C); only what the user
    sees and types is converted. Imperial (feet, inches, deg F) is the default; the choice lives in
    %APPDATA%\Prototype Audio\Acoustic Space\settings.json so the Designer and the plugin agree.

    Room-scale lengths (positions, dimensions) show in ft or m; small sizes (driver radius, receiver
    sphere, material thickness) in inches or cm/mm. Typed input may carry its own unit: 12'6",
    12 ft 6 in, 150 in, 150", 3.2 m, 45 cm, 300 mm. A bare number uses the current display unit. */
class Units
{
public:
    enum class System { Imperial, Metric };

    static System current();
    static void set (System s);   // saves the choice and notifies listeners (message thread)
    static bool imperial() { return current() == System::Imperial; }

    static juce::String lengthUnit();   // "ft" | "m"
    static juce::String smallUnit();    // "in" | "cm"
    static double toDisplay (double metres);
    static double fromDisplay (double value);
    static double toDisplaySmall (double metres);
    static double fromDisplaySmall (double value);

    static juce::String length (double metres, int decimals = 2);   // "12.50 ft" | "3.81 m"
    static juce::String lengthShort (double metres);                // "30' 0"" | "9.14 m"
    static juce::String small (double metres, int decimals = 1);    // "3.0 in" | "7.6 cm"
    static juce::String area (double squareMetres, int decimals = 1);
    static juce::String volume (double cubicMetres);
    static juce::String dimensions (double x, double y, double z);  // "30' 0" x 20' 0" x 9' 0""

    static juce::String temperatureUnit();   // "F" | "C"
    static double temperatureToDisplay (double celsius);
    static double temperatureFromDisplay (double value);

    /** Parse a typed length (see class comment). small = bare numbers are in / cm. */
    static bool parseLength (const juce::String& text, bool small, double& metres);

    /** Called after every change of the unit system; returns an id for removeListener. */
    static int addListener (std::function<void()> fn);
    static void removeListener (int id);
};
} // namespace acoustics
