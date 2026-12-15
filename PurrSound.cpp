/**
 * @file PurrSound.cpp
 *  The purr: a recording (assets/sounds/purr.mp3) readied for looping, or, if
 * there is none, one synthesized in code. A real purr is the voice box
 * fluttering 25-ish times a second, on the in-breath and (louder) on the
 * out-breath; the synthesized one makes each flutter a short burst of noise
 * shaped by two resonances (the chest rumble and a softer, higher throat
 * tone), with a little randomness in every burst.
 */

#include "PurrSound.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <random>
#include <vector>

namespace {
    constexpr float PI = 3.14159265f;

    // Two-pole resonant band-pass (RBJ biquad)
    struct BandPass {
        float b0, b2, a1, a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        BandPass(float freq, float q, float rate) {
            const float w = 2.0f * PI * freq / rate, alpha = std::sin(w) / (2.0f * q), a0 = 1.0f + alpha;
            b0 = alpha / a0; b2 = -alpha / a0;
            a1 = -2.0f * std::cos(w) / a0; a2 = (1.0f - alpha) / a0;
        }
        float operator()(float x) {
            const float y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            return y;
        }
    };
}

namespace PurrSound {

bool load(const std::string& path, sf::SoundBuffer& out) {
    sf::SoundBuffer raw;
    if (!raw.loadFromFile(path)) return false;
    const std::int16_t* s = raw.getSamples();
    const unsigned ch = raw.getChannelCount(), rate = raw.getSampleRate();
    const size_t frames = raw.getSampleCount() / ch;
    if (ch == 0 || frames < rate * 2) return false;

    // Loudness in 0.1 s windows, to find where the purr really starts and ends
    const size_t win = rate / 10;
    std::vector<double> level;
    for (size_t f = 0; f + win <= frames; f += win) {
        double e = 0.0;
        for (size_t i = f * ch; i < (f + win) * ch; ++i) e += double(s[i]) * s[i];
        level.push_back(std::sqrt(e / (win * ch)));
    }
    std::vector<double> sorted = level;
    std::sort(sorted.begin(), sorted.end());
    const double quiet = sorted[sorted.size() / 2] * 0.3;   // Well under the typical level
    size_t first = 0, last = level.size() - 1;
    while (first < last && level[first] < quiet) ++first;
    while (last > first && level[last] < quiet) --last;
    const size_t start = first * win, end = (last + 1) * win;

    // Crossfade the end into the start, so the loop runs on with no seam
    const size_t fade = rate / 2;
    if (end <= start + 3 * fade) return false;
    const size_t length = end - start - fade;
    std::vector<float> mix(length * ch);
    double energy = 0.0, peak = 1.0;
    for (size_t f = 0; f < length; ++f) {
        const float u = (f < fade) ? static_cast<float>(f) / fade : 1.0f;
        const float in = std::sin(0.5f * PI * u), outGain = std::cos(0.5f * PI * u);   // Equal power
        for (unsigned c = 0; c < ch; ++c) {
            float v = s[(start + f) * ch + c] * in;
            if (f < fade) v += s[(start + length + f) * ch + c] * outGain;
            mix[f * ch + c] = v;
            energy += double(v) * v;
            peak = std::max(peak, double(std::abs(v)));
        }
    }

    // Even out the level: a steady, moderate loudness that never clips, so
    // purr_volume means the same whatever recording is used
    const double rms  = std::sqrt(energy / mix.size());
    const double gain = std::min(0.12 * 32767.0 / std::max(rms, 1.0), 0.95 * 32767.0 / peak);
    std::vector<std::int16_t> pcm(mix.size());
    for (size_t i = 0; i < mix.size(); ++i)
        pcm[i] = static_cast<std::int16_t>(std::clamp(mix[i] * gain, -32767.0, 32767.0));
    return out.loadFromSamples(pcm.data(), pcm.size(), ch, rate, raw.getChannelMap());
}

bool make(sf::SoundBuffer& out) {
    constexpr unsigned RATE = 44100;
    // One breath cycle: in-breath, short pause, out-breath, pause
    struct Phase { float seconds, loudness, flutterHz; };
    const Phase cycle[] = {{0.78f, 0.55f, 23.0f}, {0.07f, 0.0f, 0.0f}, {1.0f, 1.0f, 26.0f}, {0.1f, 0.0f, 0.0f}};

    std::mt19937 rng(7);
    std::uniform_real_distribution<float> noise(-1.0f, 1.0f), jitter(-1.0f, 1.0f);
    BandPass chest(150.0f, 1.6f, RATE), throat(420.0f, 3.0f, RATE);

    std::vector<float> wave;
    for (int breath = 0; breath < 2; ++breath) {
        for (const Phase& phase : cycle) {
            const int n = static_cast<int>(phase.seconds * RATE);
            float flutter = 0.0f, burstGain = 1.0f, rate = phase.flutterHz;
            for (int i = 0; i < n; ++i) {
                const float u = static_cast<float>(i) / n;
                float sample = 0.0f;
                if (phase.loudness > 0.0f) {
                    // Each flutter: a burst that swells and dies within its cycle
                    flutter += rate / RATE;
                    if (flutter >= 1.0f) {
                        flutter -= 1.0f;
                        rate      = phase.flutterHz * (1.0f + 0.04f * jitter(rng));
                        burstGain = 1.0f + 0.18f * jitter(rng);
                    }
                    const float burst = (flutter < 0.6f) ? std::pow(std::sin(PI * flutter / 0.6f), 2.0f) : 0.0f;
                    const float breathEnv = std::pow(std::sin(PI * u), 0.5f);   // Swells in, eases out
                    const float source = noise(rng);
                    sample = phase.loudness * breathEnv * burst * burstGain
                           * (1.0f * chest(source) + 0.35f * throat(source));
                } else {
                    chest(0.0f); throat(0.0f);   // Let the resonances ring down in the pause
                }
                wave.push_back(sample);
            }
        }
    }

    // Soften the top end, then scale to a comfortable peak
    float low = 0.0f;
    float peak = 0.0f;
    for (float& s : wave) {
        low += (s - low) * 0.18f;   // One-pole low-pass, ~1.4 kHz
        s = low;
        peak = std::max(peak, std::abs(s));
    }
    if (peak <= 0.0f) return false;
    std::vector<std::int16_t> pcm(wave.size());
    for (size_t i = 0; i < wave.size(); ++i)
        pcm[i] = static_cast<std::int16_t>(0.75f * std::tanh(2.6f * wave[i] / peak) / std::tanh(2.6f) * 32767.0f);   // Soft-clip the odd spike, so it sounds fuller

    return out.loadFromSamples(pcm.data(), pcm.size(), 1, RATE, {sf::SoundChannel::Mono});
}

bool makeBell(sf::SoundBuffer& out) {
    constexpr unsigned RATE = 44100;
    constexpr float PI2 = 6.2831853f;
    std::vector<float> wave(static_cast<size_t>(RATE * 0.45f), 0.0f);
    // The ball rattles against the shell: a few strikes in quick succession,
    // each softer than a full ring
    struct Strike { float at, gain; };
    const Strike strikes[] = {{0.000f, 1.00f}, {0.034f, 0.55f}, {0.071f, 0.72f}, {0.118f, 0.38f}, {0.170f, 0.22f}};
    // A small bell's partials: bright, a little inharmonic, quick to die away
    struct Partial { float freq, gain, decay; };
    const Partial partials[] = {{2960.0f, 1.00f, 0.17f}, {4410.0f, 0.62f, 0.11f}, {6230.0f, 0.40f, 0.08f}, {8390.0f, 0.22f, 0.05f}};
    std::uint32_t noise = 12345;
    for (size_t s = 0; s < std::size(strikes); ++s) {
        const size_t start = static_cast<size_t>(strikes[s].at * RATE);
        const float detune = 1.0f + 0.004f * static_cast<float>(s % 3);   // Each strike lands a touch differently
        for (size_t i = start; i < wave.size(); ++i) {
            const float t = static_cast<float>(i - start) / RATE;
            float v = 0.0f;
            for (const Partial& p : partials) v += p.gain * std::exp(-t / p.decay) * std::sin(PI2 * p.freq * detune * t);
            if (t < 0.002f) {                                               // The tick of the hit
                noise = noise * 1664525u + 1013904223u;
                v += 0.5f * (static_cast<float>(noise >> 8) / 8388608.0f - 1.0f) * (1.0f - t / 0.002f);
            }
            wave[i] += strikes[s].gain * v;
        }
    }
    float peak = 0.0f;
    for (float v : wave) peak = std::max(peak, std::abs(v));
    if (peak <= 0.0f) return false;
    std::vector<std::int16_t> pcm(wave.size());
    for (size_t i = 0; i < wave.size(); ++i) {
        const float fadeOut = std::min(1.0f, static_cast<float>(wave.size() - i) / (0.02f * RATE));   // No click at the end
        pcm[i] = static_cast<std::int16_t>(0.8f * wave[i] / peak * fadeOut * 32767.0f);
    }
    return out.loadFromSamples(pcm.data(), pcm.size(), 1, RATE, {sf::SoundChannel::Mono});
}

}
