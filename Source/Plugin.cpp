#include "Plugin.h"
#include <charconv>
using namespace juce;
using namespace bf;
namespace {
String key(int side, int i) {
    return String(side ? "d_" : "c_") + spec[i].id;
}
Identifier tag(int side) {
    return side ? "dirtyName" : "cleanName";
}
} // namespace
Foundry::Tree::ParameterLayout Foundry::layout() {
    Tree::ParameterLayout result;
    auto choices = [&](String id, String title, StringArray items, int v) {
        result.add(std::make_unique<AudioParameterChoice>(ParameterID{id, 1}, title, items, v));
    };
    choices("channel", "Channel", {"Clean", "Dirty"}, 0);
    choices("source", "Source", {"Left", "Right", "Sum"}, 0);
    result.add(std::make_unique<AudioParameterBool>(ParameterID{"dry", 1}, "Dry monitor", false));
    // Keep the original host indices as well as the stable parameter IDs.
    auto addRange = [&](int s, int start, int end) {
        for (int i = start; i < end; i++) {
            const auto &d = spec[i];
            String title = String(s ? "Dirty " : "Clean ") + d.name;
            const float v = bank(s)[0].values[i];
            if (i == Model)
                choices(key(s, i), title, StringArray(circuits, 6), int(v));
            else {
                NormalisableRange<float> range(d.lo, d.hi, d.step);
                if (i == BodyHz || i == BiteHz || i == Cab || i == Attack || i == Release || i == Speed ||
                    i == MotionRate || i == Decay || i == BodyQ || i == BiteQ || i == WahQ)
                    range.setSkewForCentre(d.normal);
                result.add(
                    std::make_unique<AudioParameterFloat>(ParameterID{key(s, i), 1}, title, range, v,
                                                          AudioParameterFloatAttributes{}.withLabel(d.unit)));
            }
        }
    };
    for (int s : {0, 1})
        addRange(s, 0, legacyCount);
    for (int s : {0, 1})
        addRange(s, legacyCount, Count);
    return result;
}
Foundry::Foundry()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", AudioChannelSet::stereo(), true)
                         .withOutput("Output", AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "FOUNDRY", layout()) {
    channel = state.getRawParameterValue("channel");
    source = state.getRawParameterValue("source");
    bypass = state.getRawParameterValue("dry");
    for (int s = 0; s < 2; ++s) {
        state.state.setProperty(tag(s), bank(s)[0].name, nullptr);
        for (int i = 0; i < Count; i++) {
            slot[s].params[i] = state.getParameter(key(s, i));
            slot[s].raw[i] = state.getRawParameterValue(key(s, i));
        }
    }
}
Values Foundry::Slot::values() const noexcept {
    Values v{};
    for (int i = 0; i < Count; ++i) {
        auto f = raw[i]->load(std::memory_order_relaxed);
        v[i] = std::isfinite(f) ? std::clamp(f, spec[i].lo, spec[i].hi) : spec[i].normal;
    }
    return v;
}
String Foundry::label(int s) const {
    return state.state.getProperty(tag(s), bank(s)[0].name).toString();
}
// Store the last saved control positions alongside the name, so the editor never
// needs disk access to show a modified patch after reopening a session.
static Identifier snapshotKey(int side) {
    return side ? "dirtyBase" : "cleanBase";
}
static Identifier userKey(int side) {
    return side ? "dirtyUser" : "cleanUser";
}
static String positions(const Values &v, int first = 0) {
    String values;
    for (int i = first; i < Count; ++i)
        values << roundToInt((v[i] - spec[i].lo) / spec[i].step) << ',';
    return values;
}
int Foundry::factoryIndex(int s) const {
    if (bool(state.state.getProperty(userKey(s), false)))
        return -1;
    const auto current = label(s);
    const auto &list = bank(s);
    for (size_t i = 0; i < list.size(); ++i)
        if (current == list[i].name)
            return int(i);
    return -1;
}
bool Foundry::isModified(int s) const {
    const auto now = slot[s].values();
    const int index = factoryIndex(s);
    if (index >= 0) {
        const auto &item = bank(s)[size_t(index)];
        for (int i = 0; i < Count; ++i)
            if (std::abs(now[i] - item.values[i]) > spec[i].step * .45f)
                return true;
        return false;
    }
    return positions(now) != state.state.getProperty(snapshotKey(s)).toString();
}
void Foundry::set(Param &param, float val) {
    param.beginChangeGesture();
    param.setValueNotifyingHost(param.convertTo0to1(val));
    param.endChangeGesture();
}
void Foundry::apply(int s, const String &title, const Values &v, bool user) {
    for (int i = 0; i < Count; i++)
        set(*slot[s].params[i], v[i]);
    state.state.setProperty(snapshotKey(s), positions(v), nullptr);
    state.state.setProperty(tag(s), title, nullptr);
    state.state.setProperty(userKey(s), user, nullptr);
}
void Foundry::factory(int s, int number) {
    const auto &f = bank(s).at(size_t(number));
    apply(s, f.name, f.values, false);
}
File Foundry::library(int s) {
    return File::getSpecialLocation(File::userApplicationDataDirectory)
        .getChildFile("Majkey Lab/Bass Foundry/Presets")
        .getChildFile(s ? "Dirty" : "Clean");
}
Result Foundry::store(int s, const String &title) {
    const auto name = title.trim();
    if (name.isEmpty() || name.length() > 58 || File::createLegalFileName(name) != name ||
        name.endsWithChar('.'))
        return Result::fail("Use a short, valid file name.");
    for (const auto &item : bank(s))
        if (name.equalsIgnoreCase(item.name))
            return Result::fail("A factory preset already has this name.");
    auto folder = library(s);
    if (auto r = folder.createDirectory(); r.failed())
        return r;
    auto file = folder.getChildFile(name + ".bfpatch");
    if (file.exists())
        return Result::fail("Name already used. Pick a new name.");
    XmlElement doc("BASS_FOUNDRY");
    doc.setAttribute("version", 2);
    auto v = slot[s].values();
    for (int i = 0; i < Count; ++i)
        doc.setAttribute(spec[i].id, double(v[i]));
    if (!doc.writeTo(file))
        return Result::fail("Could not write preset.");
    state.state.setProperty(snapshotKey(s), positions(v), nullptr);
    state.state.setProperty(tag(s), name, nullptr);
    state.state.setProperty(userKey(s), true, nullptr);
    return Result::ok();
}
Result Foundry::recall(int s, const File &file) {
    auto node = file.getSize() < 64000 ? parseXML(file) : nullptr;
    if (!node || !node->hasTagName("BASS_FOUNDRY") ||
        !(node->compareAttribute("version", "1") || node->compareAttribute("version", "2")))
        return Result::fail("Unrecognized preset.");
    Values v = bank(s)[0].values;
    const int fields = node->compareAttribute("version", "1") ? legacyCount : Count;
    for (int i = 0; i < fields; ++i) {
        const auto &d = spec[i];
        auto text = node->getStringAttribute(d.id);
        if (text.isEmpty() || !text.containsOnly("0123456789.-+Ee") || !text.containsAnyOf("0123456789"))
            return Result::fail("Incomplete preset.");
        auto begin = text.toRawUTF8(), end = begin + text.getNumBytesAsUTF8();
        auto result = std::from_chars(begin, end, v[i]);
        if (result.ec != std::errc{} || result.ptr != end)
            return Result::fail("Invalid preset value.");
        if (!std::isfinite(v[i]) || v[i] < d.lo || v[i] > d.hi)
            return Result::fail("Value out of range.");
    }
    apply(s, file.getFileNameWithoutExtension(), v);
    return Result::ok();
}
bool Foundry::isBusesLayoutSupported(const BusesLayout &l) const {
    const auto i = l.getMainInputChannelSet(), o = l.getMainOutputChannelSet();
    return (i == AudioChannelSet::mono() || i == AudioChannelSet::stereo()) &&
           (o == i || o == AudioChannelSet::stereo());
}
void Foundry::prepareToPlay(double sr, int) {
    for (auto &sl : slot)
        sl.engine.init(float(sr));
    starting = true;
    ramp = 1.f / float(.010 * sr);
    vu.reset(sr);
    for (auto &m : meters)
        m.store(0);
}
void Foundry::processBlock(AudioBuffer<float> &b, MidiBuffer &) {
    ScopedNoDenormals denormals;
    const int n = b.getNumSamples();
    if (!n || !b.getNumChannels())
        return;
    float *l = b.getWritePointer(0);
    float *r = b.getNumChannels() > 1 ? b.getWritePointer(1) : nullptr;
    const bool stereo = r && getTotalNumInputChannels() > 1;
    const auto a = slot[0].values(), d = slot[1].values();
    const float to = channel->load() > .5f ? 1.f : 0.f, off = bypass->load() > .5f ? 1.f : 0.f;
    const int pick = int(source->load());
    if (starting) {
        morph = to;
        dry = off;
        starting = false;
    }
    float peaks[3]{};
    for (int i = 0; i < n; ++i) {
        const float in = !stereo || pick == 0 ? l[i] : (pick == 1 ? r[i] : .5f * (r[i] + l[i]));
        const float x = std::isfinite(in) ? std::clamp(in, -4.f, 4.f) : 0.f;
        const auto c = slot[0].engine.run(x, a), f = slot[1].engine.run(x, d);
        morph += std::clamp(to - morph, -ramp, ramp);
        dry += std::clamp(off - dry, -ramp, ramp);
        float left = ceiling(std::lerp(std::lerp(c.first, f.first, morph), x, dry));
        float right = ceiling(std::lerp(std::lerp(c.second, f.second, morph), x, dry));
        l[i] = r ? left : .5f * (left + right);
        if (r)
            r[i] = right;
        vu.sample(x, l[i], r ? right : l[i]);
        peaks[0] = std::max(peaks[0], std::abs(x));
        peaks[1] = std::max(peaks[1], std::max(std::abs(left), std::abs(right)));
        peaks[2] = std::max(peaks[2],
                            std::lerp(slot[0].engine.reduction, slot[1].engine.reduction, morph) * (1 - dry));
    }
    vu.publish();
    monitor.push(l, r, n);
    for (int i = 0; i < 3; i++) {
        float prev = meters[i].load();
        if (peaks[i] > prev)
            meters[i].store(peaks[i]);
    }
}
void Foundry::getStateInformation(MemoryBlock &out) {
    if (auto x = state.copyState().createXml())
        copyXmlToBinary(*x, out);
}
void Foundry::setStateInformation(const void *ptr, int bytes) {
    if (auto x = getXmlFromBinary(ptr, bytes); x && x->hasTagName("FOUNDRY")) {
        auto data = ValueTree::fromXml(*x);
        if (data.isValid()) {
            // Version 1.1 saved a baseline but no origin. Factory presets
            // beyond the original 10 clean and 14 dirty entries came later.
            for (int s : {0, 1}) {
                if (data.hasProperty(userKey(s)) || !data.hasProperty(snapshotKey(s)))
                    continue;
                const auto name = data.getProperty(tag(s)).toString();
                for (size_t i = s ? 14 : 10; i < bank(s).size(); ++i)
                    if (name == bank(s)[i].name)
                        data.setProperty(userKey(s), true, nullptr);
            }
            // A legacy session can be opened in an already running instance.
            // Explicitly reset missing controls and extend saved edit markers.
            for (int s : {0, 1}) {
                const auto &defaults = bank(s)[0].values;
                for (int i = legacyCount; i < Count; ++i) {
                    if (data.getChildWithProperty("id", key(s, i)).isValid())
                        continue;
                    ValueTree param("PARAM");
                    param.setProperty("id", key(s, i), nullptr);
                    param.setProperty("value", defaults[i], nullptr);
                    data.appendChild(param, nullptr);
                }
                const auto base = data.getProperty(snapshotKey(s)).toString();
                if (base.retainCharacters(",").length() == legacyCount)
                    data.setProperty(snapshotKey(s), base + positions(defaults, legacyCount), nullptr);
            }
            state.replaceState(data);
        }
    }
}
AudioProcessor *JUCE_CALLTYPE createPluginFilter() {
    return new Foundry();
}
