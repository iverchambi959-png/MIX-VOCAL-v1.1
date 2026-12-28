#include "../Source/dsp/Preamp.h"
#include <cstdio>
#include <vector>
static int fails = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s  %s  (%.3g)\n", ok ? "OK  " : "FAIL", what, v); fails += ! ok; }

static std::vector<double> run (mv::PreampParams p, double sr, double hz, double amp, mv::Preamp& pre) {
    pre.params = p; pre.prepare ({ sr, 512, 1 });
    std::vector<double> x ((size_t) sr * 2);
    for (size_t i = 0; i < x.size(); ++i) x[i] = amp * std::sin (juce::MathConstants<double>::twoPi * hz * (double) i / sr);
    double* ch[] = { x.data() };
    for (size_t i = 0; i < x.size(); i += 512)
        pre.process ({ ch, 1, i, juce::jmin ((size_t) 512, x.size() - i) });
    return { x.end() - (long) sr, x.end() };   // último segundo: 1 Hz por bin
}
static double mag (const std::vector<double>& x, double hz) {
    double re = 0, im = 0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double w = juce::MathConstants<double>::twoPi * hz * (double) i / (double) x.size();
        re += x[i] * std::cos (w); im += x[i] * std::sin (w);
    }
    return juce::Decibels::gainToDecibels (2.0 * std::hypot (re, im) / (double) x.size(), -200.0);
}
int main() {
    mv::Preamp pre; mv::PreampParams p;
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 }) {
        auto y = run (p, sr, 1000, 0.25, pre);
        double peak = 0; for (double v : y) peak = std::isfinite (v) ? std::max (peak, std::abs (v)) : 1e9;
        check (peak > 0.1 && peak < 0.5, "estable y nivel coherente por frecuencia de muestreo", peak);
    }
    { auto q = p; q.enabled = false; auto y = run (q, 48000, 1000, 0.5, pre);
      const long lat = pre.latency(); double err = 0;
      for (long i = 0; i < 48000; ++i)
          err = std::max (err, std::abs (y[(size_t) i] - 0.5 * std::sin (juce::MathConstants<double>::twoPi * 1000.0 * (double) (48000 + i - lat) / 48000.0)));
      check (err < 1e-12, "bypass transparente (retardo compensado)", err); }
    { auto q = p; q.drive = 0.6; q.even = 0; auto a = run (q, 48000, 1000, 0.5, pre);
      q.even = 1; auto b = run (q, 48000, 1000, 0.5, pre);
      check (mag (b, 2000) > mag (a, 2000) + 30, "el control Even añade 2º armonico (dB)", mag (b, 2000) - mag (a, 2000));
      check (mag (a, 3000) > -60, "3er armonico presente (dBFS)", mag (a, 3000)); }
    { auto q = p; q.drive = 1; q.harmonics = 1; q.oversampling = 0;
      // 9 kHz: el 3er armonico (27 kHz) se pliega a 21 kHz
      const double off = mag (run (q, 48000, 9000, 0.7, pre), 21000);
      q.oversampling = 2; const double on = mag (run (q, 48000, 9000, 0.7, pre), 21000);
      std::printf ("      alias 1x %.1f dBFS, 4x %.1f dBFS\n", off, on);
      check (off - on > 30, "4x reduce el aliasing (dB)", off - on); }
    { pre.params = p; pre.prepare ({ 48000, 64, 1 });
      std::vector<double> x (64, std::nan ("")); x[1] = INFINITY; double* ch[] = { x.data() };
      pre.process ({ ch, 1, 64 }); bool ok = true; for (double v : x) ok &= std::isfinite (v);
      check (ok, "NaN/Inf no se propagan", 0); }
    std::printf ("fallos: %d, latencia: %d muestras\n", fails, pre.latency());
    return fails != 0;
}
