#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

// Valores del EQ ya traducidos a Hz (las perillas de frecuencia son selectores, como en un Pultec).
struct EQSettings
{
    float lowFreq, lowBoost, lowAtten, hiFreq, hiBoost, hiBW, hiAttFreq, hiAtten;
    bool operator== (const EQSettings& o) const { return std::memcmp (this, &o, sizeof (*this)) == 0; }
};

// Curva de transferencia de la saturación (tubo/cinta asimétrico). La usan el DSP y la interfaz,
// así la curva que ves es exactamente la que suena.
struct Shaper
{
    float g = 1.f, b = 0.f, tb = 0.f, n = 1.f;

    void set (float drive)
    {
        g  = 0.3f + drive * 4.7f;      // ganancia de entrada al "tubo"
        b  = 0.2f * drive;             // sesgo -> armónicos pares (calidez)
        tb = std::tanh (b);
        constexpr float ref = 0.25f;   // nivel de referencia (~ -12 dBFS) para mantener volumen parecido
        n  = ref / (std::tanh (g * ref + b) - tb);
    }
    float operator() (float x) const { return n * (std::tanh (g * x + b) - tb); }
};

class VelvetProcessor : public juce::AudioProcessor
{
public:
    using Coeffs = juce::dsp::IIR::Coefficients<float>;

    static constexpr std::array<int, 4> lowFreqs   { 20, 30, 60, 100 };
    static constexpr std::array<int, 7> hiFreqs    { 3000, 4000, 5000, 8000, 10000, 12000, 16000 };
    static constexpr std::array<int, 3> hiAttFreqs { 5000, 10000, 20000 };
    static constexpr int osFactor = 4;

    VelvetProcessor();
    ~VelvetProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Velvet EQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    EQSettings readEQ() const;
    static std::array<Coeffs::Ptr, 4> makeEQ (double sampleRate, const EQSettings& s);

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> inPeak { 0.f };   // nivel que entra a la saturación (para el punto en la curva)

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    double sampleRate = 44100.0;

    // EQ: 4 bandas por canal (low boost, low atten, high boost, high atten)
    std::array<std::array<juce::dsp::IIR::Filter<float>, 4>, 2> eq;
    EQSettings lastEQ {};
    bool eqDirty = true;

    // Saturación (a 4x de sobremuestreo)
    juce::dsp::Oversampling<float> oversampling { 2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true };
    std::array<juce::dsp::StateVariableTPTFilter<float>, 2> presenceBand;
    std::array<juce::dsp::IIR::Filter<float>, 2> dcBlock;
    juce::SmoothedValue<float> smDrive, smPres, smMix, smOut;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VelvetProcessor)
};
