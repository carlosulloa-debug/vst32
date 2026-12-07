#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    size_t choiceIndex (float v, int maxIdx) { return (size_t) juce::jlimit (0, maxIdx, (int) std::lround (v)); }
}

VelvetProcessor::VelvetProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout VelvetProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;

    auto flt = [&] (const char* id, const char* name, float lo, float hi, float def, float step)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, step), def));
    };

    // --- Low (como el Pultec: selector de frecuencia + boost + atten) ---
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "lowFreq", 1 }, "Low Freq", StringArray { "20", "30", "60", "100" }, 2));
    flt ("lowBoost", "Low Boost", 0.f, 10.f, 0.f, 0.1f);
    flt ("lowAtten", "Low Atten", 0.f, 10.f, 0.f, 0.1f);

    // --- High ---
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "hiFreq", 1 }, "High Boost Freq",
                                                   StringArray { "3k", "4k", "5k", "8k", "10k", "12k", "16k" }, 3));
    flt ("hiBoost", "High Boost", 0.f, 10.f, 0.f, 0.1f);
    flt ("hiBW",    "Bandwidth",  0.f, 10.f, 5.f, 0.1f);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "hiAttFreq", 1 }, "High Atten Freq",
                                                   StringArray { "5k", "10k", "20k" }, 1));
    flt ("hiAtten", "High Atten", 0.f, 10.f, 0.f, 0.1f);

    // --- Saturación ---
    flt ("drive",    "Drive",    0.f, 1.f, 0.25f, 0.01f);
    flt ("presence", "Presence", 0.f, 1.f, 0.30f, 0.01f);
    flt ("mix",      "Mix",      0.f, 1.f, 1.00f, 0.01f);
    flt ("output",   "Output",  -12.f, 12.f, 0.f, 0.1f);

    return l;
}

EQSettings VelvetProcessor::readEQ() const
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    EQSettings s;
    s.lowFreq   = (float) lowFreqs[choiceIndex (v ("lowFreq"), 3)];
    s.lowBoost  = v ("lowBoost");
    s.lowAtten  = v ("lowAtten");
    s.hiFreq    = (float) hiFreqs[choiceIndex (v ("hiFreq"), 6)];
    s.hiBoost   = v ("hiBoost");
    s.hiBW      = v ("hiBW");
    s.hiAttFreq = (float) hiAttFreqs[choiceIndex (v ("hiAttFreq"), 2)];
    s.hiAtten   = v ("hiAtten");
    return s;
}

std::array<VelvetProcessor::Coeffs::Ptr, 4> VelvetProcessor::makeEQ (double sr, const EQSettings& s)
{
    using juce::Decibels;
    const float nyq = (float) (0.45 * sr);

    std::array<Coeffs::Ptr, 4> c;

    // Low boost: shelf que sube. Low atten: shelf que baja, un poco más arriba y más ancho.
    // Usar los dos a la vez da el famoso "truco Pultec" (bulto + hueco = graves gordos pero limpios).
    c[0] = Coeffs::makeLowShelf (sr, s.lowFreq, 0.60f, Decibels::decibelsToGain (s.lowBoost * 1.3f));
    c[1] = Coeffs::makeLowShelf (sr, s.lowFreq * 1.6f, 0.45f, Decibels::decibelsToGain (-s.lowAtten * 1.6f));

    // High boost: campana con ancho de banda variable (0 = estrecha, 10 = ancha).
    c[2] = Coeffs::makePeakFilter (sr, juce::jmin (s.hiFreq, nyq), 2.2f - s.hiBW * 0.18f,
                                   Decibels::decibelsToGain (s.hiBoost * 1.5f));

    // High atten: shelf que baja los agudos.
    c[3] = Coeffs::makeHighShelf (sr, juce::jmin (s.hiAttFreq, nyq), 0.50f, Decibels::decibelsToGain (-s.hiAtten * 1.4f));
    return c;
}

void VelvetProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    const double osRate = sr * osFactor;

    oversampling.initProcessing ((size_t) samplesPerBlock);
    oversampling.reset();
    setLatencySamples ((int) std::ceil (oversampling.getLatencyInSamples()));

    juce::dsp::ProcessSpec osSpec { osRate, (juce::uint32) (samplesPerBlock * osFactor), 2 };
    for (auto& f : presenceBand)
    {
        f.prepare (osSpec);
        f.setType (juce::dsp::StateVariableTPTFilterType::bandpass);
        f.setCutoffFrequency (3200.f);   // zona de medios altos donde queremos el "carácter"
        f.setResonance (0.7f);
    }

    auto init = makeEQ (sr, readEQ());
    for (auto& ch : eq)
        for (size_t k = 0; k < 4; ++k)
        {
            ch[k].coefficients = init[k];
            ch[k].reset();
        }
    eqDirty = true;

    for (auto& d : dcBlock)
    {
        d.coefficients = Coeffs::makeHighPass (sr, 10.f);
        d.reset();
    }

    smDrive.reset (osRate, 0.03);
    smPres .reset (osRate, 0.03);
    smMix  .reset (osRate, 0.03);
    smOut  .reset (sr,     0.03);
    smDrive.setCurrentAndTargetValue (apvts.getRawParameterValue ("drive")->load());
    smPres .setCurrentAndTargetValue (apvts.getRawParameterValue ("presence")->load());
    smMix  .setCurrentAndTargetValue (apvts.getRawParameterValue ("mix")->load());
    smOut  .setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
}

bool VelvetProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
           && out == l.getMainInputChannelSet();
}

void VelvetProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int nCh        = juce::jmin (buffer.getNumChannels(), 2);

    for (int i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, numSamples);

    // ---------- 1) EQ Pultec ----------
    const auto settings = readEQ();
    if (eqDirty || ! (settings == lastEQ))
    {
        auto c = makeEQ (sampleRate, settings);
        for (auto& ch : eq)
            for (size_t k = 0; k < 4; ++k)
                ch[k].coefficients = c[k];
        lastEQ  = settings;
        eqDirty = false;
    }

    for (int ch = 0; ch < nCh; ++ch)
    {
        auto* d = buffer.getWritePointer (ch);
        auto& bank = eq[(size_t) ch];
        for (int s = 0; s < numSamples; ++s)
        {
            float x = d[s];
            for (auto& f : bank)
                x = f.processSample (x);
            d[s] = x;
        }
    }

    // ---------- 2) Saturación analógica (sobremuestreada) ----------
    smDrive.setTargetValue (apvts.getRawParameterValue ("drive")->load());
    smPres .setTargetValue (apvts.getRawParameterValue ("presence")->load());
    smMix  .setTargetValue (apvts.getRawParameterValue ("mix")->load());
    smOut  .setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));

    juce::dsp::AudioBlock<float> block (buffer);
    auto sub = block.getSubsetChannelBlock (0, (size_t) nCh);
    auto os  = oversampling.processSamplesUp (sub);

    float peak = 0.f;
    const int osN = (int) os.getNumSamples();
    Shaper sh;

    for (int s = 0; s < osN; ++s)
    {
        const float drive = smDrive.getNextValue();
        const float pres  = smPres.getNextValue();
        const float mix   = smMix.getNextValue();

        sh.set (drive);
        const float k    = 1.f + pres * 6.f;
        const float bias = 0.1f * pres;
        const float tb   = std::tanh (bias);

        for (int ch = 0; ch < nCh; ++ch)
        {
            float* p = os.getChannelPointer ((size_t) ch);
            const float x = p[s];
            peak = juce::jmax (peak, std::abs (x));

            // Presence: se satura SOLO la banda de medios altos y se mezcla de vuelta
            // (agrega armónicos y "mordida" sin ensuciar graves ni aire).
            const float band = presenceBand[(size_t) ch].processSample (ch, x);
            float y = x + pres * ((std::tanh (k * band + bias) - tb) / k - band);

            // Drive: saturación general tipo tubo/cinta (asimétrica).
            y = sh (y);

            p[s] = x + (y - x) * mix;
        }
    }

    oversampling.processSamplesDown (sub);
    inPeak.store (peak);

    // ---------- 3) Quitar DC (por el sesgo) y volumen de salida ----------
    for (int s = 0; s < numSamples; ++s)
    {
        const float g = smOut.getNextValue();
        for (int ch = 0; ch < nCh; ++ch)
        {
            auto* d = buffer.getWritePointer (ch);
            d[s] = dcBlock[(size_t) ch].processSample (d[s]) * g;
        }
    }
}

juce::AudioProcessorEditor* VelvetProcessor::createEditor() { return new VelvetEditor (*this); }

void VelvetProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void VelvetProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VelvetProcessor(); }
