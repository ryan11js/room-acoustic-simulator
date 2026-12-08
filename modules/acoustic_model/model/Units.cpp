namespace acoustics
{
namespace
{
constexpr double kFoot = 0.3048, kInch = 0.0254;

juce::File settingsFile() { return PresetLibrary::appDataFolder().getChildFile ("settings.json"); }

struct UnitState
{
    std::mutex lock;
    bool loaded = false;
    Units::System system = Units::System::Imperial;
    int nextId = 1;
    std::map<int, std::function<void()>> listeners;
};

UnitState& state()
{
    static UnitState s;
    return s;
}

juce::String trimNumber (double v, int decimals)
{
    return juce::String (v, decimals);
}
} // namespace

Units::System Units::current()
{
    auto& s = state();
    std::lock_guard<std::mutex> g (s.lock);
    if (! s.loaded)
    {
        s.loaded = true;
        const auto v = juce::JSON::parse (settingsFile().loadFileAsString());
        if (auto* o = v.getDynamicObject())
            if (o->getProperty ("units").toString().equalsIgnoreCase ("metric")) s.system = System::Metric;
    }
    return s.system;
}

void Units::set (System sys)
{
    std::vector<std::function<void()>> toCall;
    {
        auto& s = state();
        std::lock_guard<std::mutex> g (s.lock);
        s.loaded = true;
        if (s.system == sys) return;
        s.system = sys;
        auto v = juce::JSON::parse (settingsFile().loadFileAsString());
        juce::DynamicObject::Ptr o = v.getDynamicObject() != nullptr ? v.getDynamicObject() : new juce::DynamicObject();
        o->setProperty ("units", sys == System::Metric ? "metric" : "imperial");
        settingsFile().getParentDirectory().createDirectory();
        settingsFile().replaceWithText (juce::JSON::toString (juce::var (o.get())));
        for (auto& [id, fn] : s.listeners) toCall.push_back (fn);
    }
    for (auto& fn : toCall) fn();
}

juce::String Units::lengthUnit() { return imperial() ? "ft" : "m"; }
juce::String Units::smallUnit()  { return imperial() ? "in" : "cm"; }
double Units::toDisplay (double m)        { return imperial() ? m / kFoot : m; }
double Units::fromDisplay (double v)      { return imperial() ? v * kFoot : v; }
double Units::toDisplaySmall (double m)   { return imperial() ? m / kInch : m * 100.0; }
double Units::fromDisplaySmall (double v) { return imperial() ? v * kInch : v / 100.0; }

juce::String Units::length (double m, int decimals) { return trimNumber (toDisplay (m), decimals) + " " + lengthUnit(); }
juce::String Units::small (double m, int decimals)  { return trimNumber (toDisplaySmall (m), decimals) + " " + smallUnit(); }

juce::String Units::lengthShort (double m)
{
    if (! imperial()) return juce::String (m, 2) + " m";
    const double totalIn = std::abs (m) / kInch;
    int ft = (int) std::floor (totalIn / 12.0);
    int inch = (int) std::lround (totalIn - 12.0 * ft);
    if (inch == 12) { ++ft; inch = 0; }
    return juce::String (m < 0 ? "-" : "") + juce::String (ft) + "' " + juce::String (inch) + "\"";
}

juce::String Units::area (double m2, int decimals)
{
    const juce::String sq (juce::CharPointer_UTF8 ("\xc2\xb2"));
    return imperial() ? juce::String (m2 / (kFoot * kFoot), decimals) + " ft" + sq : juce::String (m2, decimals) + " m" + sq;
}

juce::String Units::volume (double m3)
{
    const juce::String cu (juce::CharPointer_UTF8 ("\xc2\xb3"));
    if (imperial())
    {
        const double ft3 = m3 / (kFoot * kFoot * kFoot);
        return juce::String (ft3, ft3 < 100 ? 1 : 0) + " ft" + cu;
    }
    return juce::String (m3, m3 < 10 ? 2 : 1) + " m" + cu;
}

juce::String Units::dimensions (double x, double y, double z)
{
    if (imperial()) return lengthShort (x) + " x " + lengthShort (y) + " x " + lengthShort (z);
    return juce::String (x, 2) + " x " + juce::String (y, 2) + " x " + juce::String (z, 2) + " m";
}

juce::String Units::temperatureUnit() { return imperial() ? "F" : "C"; }
double Units::temperatureToDisplay (double c)   { return imperial() ? c * 9.0 / 5.0 + 32.0 : c; }
double Units::temperatureFromDisplay (double v) { return imperial() ? (v - 32.0) * 5.0 / 9.0 : v; }

bool Units::parseLength (const juce::String& textIn, bool smallSize, double& metres)
{
    auto t = textIn.trim().toLowerCase().replace ("feet", "ft").replace ("foot", "ft").replace ("inches", "in")
                 .replace ("inch", "in").replace ("''", "\"").replace (juce::CharPointer_UTF8 ("\xe2\x80\x99"), "'")
                 .replace (juce::CharPointer_UTF8 ("\xe2\x80\x9d"), "\"");
    if (t.isEmpty()) return false;

    // tokens: number followed by an optional unit
    double total = 0;
    bool any = false;
    int i = 0;
    const int n = t.length();
    while (i < n)
    {
        while (i < n && (t[i] == ' ' || t[i] == ',')) ++i;
        if (i >= n) break;
        const int start = i;
        if (t[i] == '-' || t[i] == '+') ++i;
        while (i < n && (juce::CharacterFunctions::isDigit (t[i]) || t[i] == '.')) ++i;
        if (i == start || (i == start + 1 && (t[start] == '-' || t[start] == '+'))) return false;
        const double v = t.substring (start, i).getDoubleValue();
        while (i < n && t[i] == ' ') ++i;
        const int us = i;
        while (i < n && ! juce::CharacterFunctions::isDigit (t[i]) && t[i] != ' ' && t[i] != '-' && t[i] != '+' && t[i] != '.') ++i;
        const auto unit = t.substring (us, i);
        double scale;
        if (unit.isEmpty())                       scale = smallSize ? fromDisplaySmall (1.0) : fromDisplay (1.0);
        else if (unit == "'" || unit == "ft")     scale = kFoot;
        else if (unit == "\"" || unit == "in")    scale = kInch;
        else if (unit == "m")                     scale = 1.0;
        else if (unit == "cm")                    scale = 0.01;
        else if (unit == "mm")                    scale = 0.001;
        else return false;
        // "12' 6" : a bare number right after feet means inches
        if (unit.isEmpty() && any && ! smallSize && imperial()) scale = kInch;
        total += v * scale;
        any = true;
    }
    if (! any) return false;
    metres = total;
    return true;
}

int Units::addListener (std::function<void()> fn)
{
    auto& s = state();
    std::lock_guard<std::mutex> g (s.lock);
    const int id = s.nextId++;
    s.listeners[id] = std::move (fn);
    return id;
}

void Units::removeListener (int id)
{
    auto& s = state();
    std::lock_guard<std::mutex> g (s.lock);
    s.listeners.erase (id);
}
} // namespace acoustics
