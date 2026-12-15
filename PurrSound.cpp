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


bool makeCrunch(sf::SoundBuffer& out) {
    constexpr unsigned RATE = 44100;
    constexpr float FIRST = 0.27f, EVERY = 0.34f, LENGTH = 0.09f;
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    std::vector<float> wave(static_cast<size_t>(RATE * (FIRST + 3 * EVERY + LENGTH + 0.05f)), 0.0f);
    for (int k = 0; k < 4; ++k) {
        // Each crunch: a crackle of tiny clicks, thick at first and thinning out,
        // through a bright band (the biscuit cracking) and a duller one (the mouth)
        BandPass bright(2600.0f + 300.0f * u(rng), 0.9f, RATE), dull(900.0f, 1.2f, RATE);
        const size_t start = static_cast<size_t>(RATE * (FIRST + k * EVERY + 0.01f * (u(rng) - 0.5f)));
        const size_t n = static_cast<size_t>(RATE * LENGTH);
        const float gain = (k == 0) ? 1.0f : 0.85f - 0.1f * k;
        for (size_t i = 0; i < n && start + i < wave.size(); ++i) {
            const float t = static_cast<float>(i) / n;
            const float density = 0.25f * std::pow(1.0f - t, 2.0f);
            const float click = (u(rng) < density) ? (u(rng) * 2.0f - 1.0f) : 0.0f;
            const float env = std::min(1.0f, t * 40.0f) * std::pow(1.0f - t, 1.5f);
            wave[start + i] += gain * env * (1.6f * bright(click) + 0.9f * dull(click));
        }
    }
    float peak = 0.0f;
    for (float s : wave) peak = std::max(peak, std::abs(s));
    std::vector<std::int16_t> pcm(wave.size());
    for (size_t i = 0; i < wave.size(); ++i)
        pcm[i] = static_cast<std::int16_t>(std::clamp(wave[i] / std::max(peak, 1e-6f) * 0.7f, -1.0f, 1.0f) * 32767.0f);
    return out.loadFromSamples(pcm.data(), pcm.size(), 1, RATE, {sf::SoundChannel::Mono});
}

}
