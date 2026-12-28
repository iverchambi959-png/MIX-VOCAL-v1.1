#pragma once
#include "Module.h"
#include <array>
#include <cmath>
#include <memory>
namespace mv {
struct PreampParams {
    bool enabled = true, mic = false, hpfOn = true, noise = false;
    double inputDb = 0, outputDb = 0, drive = 0.25, transformer = 0.3, harmonics = 0.5,
           even = 0.3, lowDb = 0, highDb = 0, hpfHz = 80;
    int oversampling = 2;   // 0=1x 1=2x 2=4x 3=8x
};

class Preamp final : public Module {
    using OS = juce::dsp::Oversampling<double>;
    using Delay = juce::dsp::DelayLine<double, juce::dsp::DelayLineInterpolationTypes::None>;
    using Smooth = juce::SmoothedValue<double>;
    using Coefs = juce::dsp::IIR::ArrayCoefficients<double>;
public:
    PreampParams params;    // escribir solo desde el hilo de audio

    void prepare (const juce::dsp::ProcessSpec& s) override {
        sr = s.sampleRate; channels = (int) juce::jmin (s.numChannels, 2u);
        maxBlock = (int) s.maximumBlockSize;
        maxLat = 0;
        for (int i = 0; i < 4; ++i) {
            // FIR con latencia entera
            os[i] = std::make_unique<OS> ((size_t) channels, (size_t) i,
                        OS::filterHalfBandFIREquiripple, true, true);
            os[i]->initProcessing ((size_t) maxBlock);
            maxLat = juce::jmax (maxLat, juce::roundToInt (os[i]->getLatencyInSamples()));
        }
        juce::dsp::ProcessSpec mono { sr, s.maximumBlockSize, 1 };
        for (int c = 0; c < 2; ++c) {
            dry[c].prepare (mono); dry[c].setMaximumDelayInSamples (maxLat + 1); dry[c].setDelay ((float) maxLat);
            pad[c].prepare (mono); pad[c].setMaximumDelayInSamples (maxLat + 1);
            for (auto* f : { &hpf[c], &low[c], &high[c] }) {
                f->coefficients = new juce::dsp::IIR::Coefficients<double> (1, 0, 0, 1, 0, 0);
                f->prepare (mono);
            }
        }
        dryBuf.setSize (channels, maxBlock);
        for (auto* v : { &in, &out, &drv, &col, &har, &evn, &mix }) v->reset (sr, 0.02);
        current = -1;
        updateTargets(); 
        for (auto* v : { &in, &out, &drv, &col, &har, &evn, &mix }) v->setCurrentAndTargetValue (v->getTargetValue());
        reset();
    }

    void reset() override {
        for (auto& o : os) if (o) o->reset();
        for (int c = 0; c < 2; ++c) {
            dry[c].reset(); pad[c].reset(); hpf[c].reset(); low[c].reset(); high[c].reset();
            lp[c] = dcX[c] = dcY[c] = 0;
        }
    }

    int latency() const override { return maxLat; }

    void process (juce::dsp::AudioBlock<double> block) override {
        const int n = (int) block.getNumSamples();
        jassert (n <= maxBlock);
        updateTargets();

        // Señal seca alineada con la latencia; además filtra NaN/Inf
        for (int c = 0; c < channels; ++c) {
            auto* x = block.getChannelPointer ((size_t) c);
            auto* d = dryBuf.getWritePointer (c);
            for (int i = 0; i < n; ++i) {
                if (! std::isfinite (x[i])) x[i] = 0;
                x[i] = juce::jlimit (-64.0, 64.0, x[i]);
                dry[c].pushSample (0, x[i]); d[i] = dry[c].popSample (0);
            }
        }

        // Ganancia de entrada, ruido y filtros
        for (int i = 0; i < n; ++i) {
            const double g = in.getNextValue();
            for (int c = 0; c < channels; ++c) {
                double v = block.getSample (c, i) * g;
                if (params.noise) v += (rng.nextDouble() * 2.0 - 1.0) * 3.0e-5;  // aprox. -95 dBFS RMS
                if (params.hpfOn) v = hpf[c].processSample (v);
                v = high[c].processSample (low[c].processSample (v));
                block.setSample (c, i, v);
            }
        }

        // Etapa no lineal sobremuestreada
        auto up = os[current]->processSamplesUp (block);
        const int factor = 1 << current, m = (int) up.getNumSamples();
        const double a = 1.0 - std::exp (-juce::MathConstants<double>::twoPi * 150.0 / (sr * factor));
        double k = 0, color = 0, amount = 0, bias = 0;
        for (int i = 0; i < m; ++i) {
            if (i % factor == 0) {
                k = 0.1 + 2.4 * drv.getNextValue(); color = col.getNextValue();
                amount = har.getNextValue(); bias = 0.6 * evn.getNextValue();
            }
            const double tb = std::tanh (bias), norm = 1.0 / (k * (1.0 - tb * tb));
            for (int c = 0; c < channels; ++c) {
                double v = up.getSample (c, i);
                lp[c] += a * (v - lp[c]);
                // transformador: saturación extra solo en graves
                v += color * (std::tanh (2.0 * lp[c]) * 0.5 - lp[c]);
                // válvula/transistor: bias -> armónicos pares; ganancia unidad a bajo nivel
                const double s = (std::tanh (k * v + bias) - tb) * norm;
                up.setSample (c, i, v + amount * (s - v));
            }
        }
        os[current]->processSamplesDown (block);

        // Bloqueo DC (10 Hz), igualado de latencia, salida y crossfade de bypass
        const double r = std::exp (-juce::MathConstants<double>::twoPi * 10.0 / sr);
        for (int i = 0; i < n; ++i) {
            const double g = out.getNextValue(), w = mix.getNextValue();
            for (int c = 0; c < channels; ++c) {
                const double v = block.getSample (c, i);
                dcY[c] = v - dcX[c] + r * dcY[c]; dcX[c] = v;
                pad[c].pushSample (0, dcY[c]);
                const double wet = pad[c].popSample (0) * g;
                const double d = dryBuf.getSample (c, i);
                block.setSample (c, i, w == 0.0 ? d : d + w * (wet - d));
            }
        }
    }

private:
    void updateTargets() {
        const auto& p = params;
        const int f = juce::jlimit (0, 3, p.oversampling);
        if (f != current) {   // cambio de calidad: latencia total constante
            current = f; os[f]->reset();
            const int l = maxLat - juce::roundToInt (os[f]->getLatencyInSamples());
            for (auto& d : pad) { d.reset(); d.setDelay ((float) l); }
        }
        in.setTargetValue (juce::Decibels::decibelsToGain (p.inputDb + (p.mic ? 12.0 : 0.0)));
        out.setTargetValue (juce::Decibels::decibelsToGain (p.outputDb));
        drv.setTargetValue (p.drive); col.setTargetValue (p.transformer);
        har.setTargetValue (p.harmonics); evn.setTargetValue (p.even);
        mix.setTargetValue (p.enabled ? 1.0 : 0.0);
        const auto h = Coefs::makeHighPass (sr, p.hpfHz);
        const auto l = Coefs::makeLowShelf (sr, 110.0, 0.707, juce::Decibels::decibelsToGain (p.lowDb));
        const auto t = Coefs::makeHighShelf (sr, 12000.0, 0.707, juce::Decibels::decibelsToGain (p.highDb));
        for (int c = 0; c < channels; ++c) {   // asignación en sitio, sin memoria nueva
            *hpf[c].coefficients = h; *low[c].coefficients = l; *high[c].coefficients = t;
        }
    }

    double sr = 48000; int channels = 2, maxBlock = 0, maxLat = 0, current = -1;
    std::array<std::unique_ptr<OS>, 4> os;
    Delay dry[2], pad[2];
    juce::dsp::IIR::Filter<double> hpf[2], low[2], high[2];
    juce::AudioBuffer<double> dryBuf;
    Smooth in, out, drv, col, har, evn, mix;
    juce::Random rng;
    double lp[2] {}, dcX[2] {}, dcY[2] {};
};
}
