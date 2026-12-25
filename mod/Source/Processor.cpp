#include "Processor.h"
#include "Editor.h"
using namespace juce;
using namespace vg8mod;

static AudioProcessorValueTreeState::ParameterLayout layout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    const auto whole = [&] (const char* id, const char* name, int lo, int hi, int def, const char* unit = "")
    {
        l.add (std::make_unique<AudioParameterInt> (ParameterID (id, 1), name, lo, hi, def, AudioParameterIntAttributes().withLabel (unit)));
    };
    l.add (std::make_unique<AudioParameterChoice> (ParameterID ("type", 1), "Type", StringArray { "DIM-CHO", "TWIN-CHO", "ST-CHO", "A-PHASER", "M-PHASER", "TREMOLO", "FLANGER" }, 2));
    whole ("level", "Chorus Level", 0, 100, 40);
    whole ("fback", "Feedback", 0, 100, 0);
    whole ("pdelay", "Pre Delay", 0, 50, 30, "ms");
    whole ("depth", "Depth", 0, 100, 40);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID ("rate", 1), "Rate", NormalisableRange<float> (0.1f, 20.f, 0.1f, 0.4f), 0.2f,
        AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return String (v, 1); })));
    whole ("reso", "Resonance", 0, 100, 47);
    whole ("freq", "Frequency", 0, 100, 0);
    whole ("mphase", "Mod Phase", 0, 100, 0);
    l.add (std::make_unique<AudioParameterBool> (ParameterID ("bypass", 1), "Bypass", false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID ("unit", 1), "Unit", StringArray { "VG-8", "VG-8EX" }, 0));
    return l;
}

// The parameter counts 0..6 with the flanger last, the patch memory of the unit 1..6 and 8
static int typeOf (int choice) { return choice >= 6 ? (int) kFlanger : choice + 1; }
const char* ModProcessor::typeName (int t)
{
    static const char* const n[] = { "", "DIM-CHO", "TWIN-CHO", "ST-CHO", "A-PHASER", "M-PHASER", "TREMOLO", "HEX-PAN", "FLANGER" };
    return n[jlimit (0, 8, t)];
}
std::vector<int> ModProcessor::types() const
{
    if (ex()) return { kDimCho, kTwinCho, kStCho, kFlanger, kAPhaser, kMPhaser, kTremolo };
    return { kDimCho, kTwinCho, kStCho, kAPhaser, kMPhaser, kTremolo };
}
void ModProcessor::setType (int t)
{
    auto* q = state.getParameter ("type");
    q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (t == kFlanger ? 6.f : (float) (t - 1))); q->endChangeGesture();
}

ModProcessor::ModProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo()).withOutput ("Output", AudioChannelSet::stereo())),
      state (*this, nullptr, "VG8MOD", layout())
{
}

bool ModProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto i = l.getMainInputChannelSet(), o = l.getMainOutputChannelSet();
    return (i == AudioChannelSet::mono() || i == AudioChannelSet::stereo()) && (o == AudioChannelSet::mono() || o == AudioChannelSet::stereo());
}

Params ModProcessor::params() const
{
    const auto v = [this] (const char* id) { return roundToInt (state.getRawParameterValue (id)->load()); };
    Params p;
    p.ex = v ("unit") != 0;
    p.type = typeOf (v ("type"));
    if (p.type == kFlanger && ! p.ex) p.type = kStCho;      // the VG-8 has none
    p.choLevel = v ("level"); p.feedback = v ("fback"); p.preDelay = v ("pdelay"); p.depth = v ("depth");
    p.rate = jlimit (0, 199, roundToInt (state.getRawParameterValue ("rate")->load() * 10.f) - 1);
    p.reso = v ("reso"); p.freq = v ("freq"); p.mPhase = v ("mphase");
    return p;
}

void ModProcessor::prepareToPlay (double rate, int)
{
    m_ratio = rate / Core::kRate;
    constexpr double kHalf = 32;    // filter half width in 32 kHz samples, or host samples below that rate
    const double unit = std::max (1.0, m_ratio), cut = std::min (14900.0, rate * 0.45);
    m_in.prepare (cut / rate, (int) std::ceil (kHalf * unit));
    m_out.prepare (cut / Core::kRate, (int) std::ceil (kHalf * std::max (1.0, 1 / m_ratio)));
    m_latency = (int) std::ceil (m_in.half() + (m_out.half() + 2) * m_ratio + 2);
    m_dry.assign ((size_t) m_latency * 2, 0.f);
    m_onStep = (float) (1 / (0.005 * rate));
    setLatencySamples (m_latency);
    reset();
}

void ModProcessor::reset()
{
    m_in.clear();
    m_out.clear();
    m_core.clear();
    m_t = m_n = 0;
    std::fill (m_dry.begin(), m_dry.end(), 0.f);
    m_dryPos = 0;
    m_params = params();
    m_type = m_params.type;
    m_target = m_now = Coefs::from (m_params);
    m_settled = true;
    m_wet = 1;
    m_on = state.getRawParameterValue ("bypass")->load() > 0.5f ? 0.f : 1.f;
}

// The members of Coefs as an array, to glide between settings
static std::array<int32_t*, 12> list (Coefs& c)
{
    return { &c.dry, &c.send, &c.feedback, &c.delay, &c.depth, &c.reso, &c.sweep, &c.centre, &c.phase, &c.trem, &c.tremBase, &c.rate };
}

void ModProcessor::tick (float x, float* out)
{
    // A new type: fade to the straight signal, change over, fade back
    constexpr float kFade = 1.f / 256;
    if (m_type != m_params.type)
    {
        m_wet = std::max (0.f, m_wet - kFade);
        if (m_wet == 0)
        {
            const int phase = m_core.phase();
            m_core.clear();
            m_core.setPhase (phase);
            m_type = m_params.type;
            m_target = m_now = Coefs::from (m_params);
            m_settled = true;
        }
    }
    else
    {
        m_wet = std::min (1.f, m_wet + kFade);
        if (! m_settled)
        {
            auto t = list (m_target), n = list (m_now);
            m_settled = true;
            for (size_t i = 0; i < t.size(); ++i)
            {
                m_glide[i] += ((float) *t[i] - m_glide[i]) * 0.003f;    // about 10 ms
                if (std::abs ((float) *t[i] - m_glide[i]) < 1.f) m_glide[i] = (float) *t[i];
                else m_settled = false;
                *n[i] = roundToInt (m_glide[i]);
            }
        }
    }

    // 6 dB below full scale inside, so that resonance has room
    constexpr float kScale = 4194304.f;
    // the fade also goes into the delay lines, or their fresh start would click one pre-delay later
    const int32_t v = roundToInt (jlimit (-2.f, 1.9999998f, x * m_wet) * kScale);
    const auto y = m_core.process (m_type, m_now, jlimit (-0x800000, 0x7fffff, v));
    out[0] = x + ((float) y.l / kScale - x) * m_wet;
    out[1] = x + ((float) y.r / kScale - x) * m_wet;
}

void ModProcessor::run (AudioBuffer<float>& b, bool bypassed)
{
    ScopedNoDenormals nd;
    const int n = b.getNumSamples(), ins = getTotalNumInputChannels(), outs = getTotalNumOutputChannels();
    if (m_dry.empty() || n == 0 || b.getNumChannels() == 0) return;

    const auto p = params();
    if (! (p == m_params))
    {
        const bool sameType = p.type == m_params.type && p.type == m_type;
        m_params = p;
        if (sameType)
        {
            if (m_settled) { auto l = list (m_now); for (size_t i = 0; i < l.size(); ++i) m_glide[i] = (float) *l[i]; }
            m_target = Coefs::from (p);
            m_settled = false;
        }
    }
    const float want = bypassed ? 0.f : 1.f;
    const float* inL = b.getReadPointer (0);
    const float* inR = b.getReadPointer (ins > 1 && b.getNumChannels() > 1 ? 1 : 0);
    float* outL = b.getWritePointer (0);
    float* outR = outs > 1 && b.getNumChannels() > 1 ? b.getWritePointer (1) : nullptr;
    for (int i = 0; i < n; ++i)
    {
        float l = inL[i], r = inR[i];
        if (! std::isfinite (l)) l = 0;
        if (! std::isfinite (r)) r = 0;
        const float mono = 0.5f * (l + r);      // the modulation of the unit has one input
        m_in.push (&mono);
        for (; (double) m_t * m_ratio <= m_in.limit(); ++m_t)
        {
            float x = 0, y[2];
            m_in.read ((double) m_t * m_ratio, &x);
            tick (x, y);
            m_out.push (y);
        }
        float w[2] = {};
        const double pos = (double) (m_n - m_latency) / m_ratio;
        if (pos >= m_out.half()) m_out.read (pos, w);
        ++m_n;

        float* d = &m_dry[m_dryPos * 2];
        const float dl = d[0], dr = d[1];
        d[0] = l; d[1] = r;
        if (++m_dryPos == (size_t) m_latency) m_dryPos = 0;
        m_on = m_on < want ? std::min (want, m_on + m_onStep) : std::max (want, m_on - m_onStep);
        const float a = dl + (w[0] - dl) * m_on, c = dr + (w[1] - dr) * m_on;
        if (outR != nullptr) { outL[i] = a; outR[i] = c; }
        else outL[i] = 0.5f * (a + c);
    }
    lfo = m_core.phase();
}

void ModProcessor::processBlock (AudioBuffer<float>& b, MidiBuffer&) { run (b, state.getRawParameterValue ("bypass")->load() > 0.5f); }

void ModProcessor::getStateInformation (MemoryBlock& m)
{
    if (auto x = state.copyState().createXml()) copyXmlToBinary (*x, m);
}

void ModProcessor::setStateInformation (const void* d, int n)
{
    if (auto x = getXmlFromBinary (d, n); x != nullptr && x->hasTagName (state.state.getType())) state.replaceState (ValueTree::fromXml (*x));
}

AudioProcessorEditor* ModProcessor::createEditor() { return new ModEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ModProcessor(); }
