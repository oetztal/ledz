#include "Ripple.h"

#include <algorithm>
#include <cmath>
#include <random>

#include "support/Color.h"

namespace {
    constexpr float kTwoPi = 6.28318530717958647692f;

    // Length of a wave train in wavelengths.
    constexpr float kTrainWavelengths = 2.0f;

    // A hue range of half the colour wheel to either side is no limit.
    constexpr float kFullHueRange = 180.0f;

    uint8_t toChannel(float value) {
        return static_cast<uint8_t>(std::clamp(value, 0.0f, 255.0f) + 0.5f);
    }
} // namespace

namespace Show {
    Ripple::Ripple(uint8_t r, uint8_t g, uint8_t b, RippleMode mode, float probability, float speed, float wavelength,
                   float reach, float intensity, float hue_step, float hue_range)
        : base_(Support::Color::from_rgb(r, g, b)), mode_(mode), probability_(std::clamp(probability, 0.0f, 1.0f)),
          speed_(std::clamp(speed, 0.05f, 4.0f)), wavelength_(std::clamp(wavelength, 2.0f, 100.0f)),
          reach_(std::clamp(reach, 1.0f, 1000.0f)), intensity_(std::clamp(intensity, 0.0f, 1.0f)),
          hue_step_(std::clamp(hue_step, -180.0f, 180.0f)), hue_range_(std::clamp(hue_range, 0.0f, 180.0f)),
          min_channel_(std::min({r, g, b})), max_channel_(std::max({r, g, b})) {
        const float chroma = max_channel_ - min_channel_;
        if (chroma > 0.0f) {
            const auto red = static_cast<float>(r);
            const auto green = static_cast<float>(g);
            const auto blue = static_cast<float>(b);
            if (max_channel_ == red) {
                hue_ = 60.0f * (green - blue) / chroma;
            } else if (max_channel_ == green) {
                hue_ = 120.0f + 60.0f * (blue - red) / chroma;
            } else {
                hue_ = 240.0f + 60.0f * (red - green) / chroma;
            }
        }
        gen_.seed(Support::randomSeed());
    }

    bool Ripple::drop(float origin, float strength) {
        if (active_ == kMaxRipples) {
            return false;
        }
        ripples_[active_++] = {origin, 0.0f, strength};
        if (hue_step_ != 0.0f && active_fronts_ < kMaxHueFronts) {
            hue_fronts_[active_fronts_++] = {origin, 0.0f};
        }
        return true;
    }

    float Ripple::amplitude(const Drop& ripple) const {
        const float remaining = std::max(0.0f, 1.0f - ripple.front / reach_);
        return ripple.strength * remaining * remaining;
    }

    void Ripple::advance() {
        std::size_t kept = 0;
        for (std::size_t i = 0; i < active_; i++) {
            Drop ripple = ripples_[i];
            ripple.front += speed_;
            if (ripple.front < reach_) {
                ripples_[kept++] = ripple;
            }
        }
        active_ = kept;

        const float last = static_cast<float>(heights_.size()) - 1.0f;
        kept = 0;
        for (std::size_t i = 0; i < active_fronts_; i++) {
            HueFront hue = hue_fronts_[i];
            hue.front += speed_;
            if (hue.front - trainLength() < std::max(hue.origin, last - hue.origin)) {
                hue_fronts_[kept++] = hue;
            } else {
                // Both the colour wheel and the swing in limitHue() repeat
                // after this many degrees.
                const float period = hue_range_ < kFullHueRange ? 4.0f * hue_range_ : 360.0f;
                settled_hue_ = period > 0.0f ? std::fmod(settled_hue_ + hue_step_, period) : 0.0f;
            }
        }
        active_fronts_ = kept;
    }

    void Ripple::spawn() {
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        if (heights_.empty() || unit(gen_) >= probability_) {
            return;
        }
        // Drawn one by one: the evaluation order of call arguments is
        // unspecified, and seeded previews must not depend on the compiler.
        const float origin = unit(gen_) * static_cast<float>(heights_.size() - 1);
        const float strength = 0.5f + 0.5f * unit(gen_);
        drop(origin, strength);
    }

    float Ripple::trainLength() const {
        return kTrainWavelengths * wavelength_;
    }

    float Ripple::limitHue(float turned) const {
        if (hue_range_ >= kFullHueRange) {
            return turned;
        }
        if (hue_range_ == 0.0f) {
            return 0.0f;
        }
        // Swing from 0 to +range, back to -range and to 0 again.
        float phase = std::fmod(turned + hue_range_, 4.0f * hue_range_);
        if (phase < 0.0f) {
            phase += 4.0f * hue_range_;
        }
        return phase < 2.0f * hue_range_ ? phase - hue_range_ : 3.0f * hue_range_ - phase;
    }

    void Ripple::addHeights(const Drop& ripple) {
        const float train = trainLength();
        const float amp = amplitude(ripple);
        const float last = static_cast<float>(heights_.size()) - 1.0f;
        const float from = std::max(0.0f, std::ceil(ripple.origin - ripple.front));
        const float to = std::min(last, std::floor(ripple.origin + ripple.front));
        for (int i = static_cast<int>(from); i <= static_cast<int>(to); i++) {
            const float behind = ripple.front - std::fabs(static_cast<float>(i) - ripple.origin);
            if (behind > train) {
                // Calm water between the two trains: jump to the far one.
                const auto next = static_cast<int>(std::ceil(ripple.origin + ripple.front - train));
                i = std::max(i, next - 1);
                continue;
            }
            heights_[i] += amp * std::sin(kTwoPi * behind / wavelength_) * (1.0f - behind / train);
        }
    }

    void Ripple::updateHueOffsets() {
        std::fill(hue_offsets_.begin(), hue_offsets_.end(), settled_hue_);
        // The step builds up evenly along the wave train, which makes the
        // boundary between old and new colour a soft edge.
        const float train = trainLength();
        for (std::size_t k = 0; k < active_fronts_; k++) {
            const HueFront& hue = hue_fronts_[k];
            for (std::size_t i = 0; i < hue_offsets_.size(); i++) {
                const float behind = hue.front - std::fabs(static_cast<float>(i) - hue.origin);
                if (behind > 0.0f) {
                    hue_offsets_[i] += hue_step_ * std::min(behind / train, 1.0f);
                }
            }
        }
        for (float& offset : hue_offsets_) {
            offset = limitHue(offset);
        }
    }

    Ripple::Rgb Ripple::localBase(float hue_offset) const {
        if (hue_offset == 0.0f || max_channel_ == min_channel_) {
            return {static_cast<float>(Support::Color::red(base_)), static_cast<float>(Support::Color::green(base_)),
                    static_cast<float>(Support::Color::blue(base_))};
        }
        // HSV to RGB with the largest and smallest channel kept.
        float sector = std::fmod((hue_ + hue_offset) / 60.0f, 6.0f);
        if (sector < 0.0f) {
            sector += 6.0f;
        }
        const float middle =
            min_channel_ + (max_channel_ - min_channel_) * (1.0f - std::fabs(std::fmod(sector, 2.0f) - 1.0f));
        switch (static_cast<int>(sector)) {
            case 1:
                return {middle, max_channel_, min_channel_};
            case 2:
                return {min_channel_, max_channel_, middle};
            case 3:
                return {min_channel_, middle, max_channel_};
            case 4:
                return {middle, min_channel_, max_channel_};
            case 5:
                return {max_channel_, min_channel_, middle};
            default: // 0, and 6 after rounding up a tiny negative sector
                return {max_channel_, middle, min_channel_};
        }
    }

    Strip::Color Ripple::modulate(const Rgb& base, float height) const {
        const float chroma = max_channel_ - min_channel_;
        const float amount = std::fabs(height);
        const auto channel = [&](float c) {
            float target = c;
            if (mode_ == RippleMode::Brightness) {
                if (height < 0.0f) {
                    target = 0.0f;
                } else if (max_channel_ > 0.0f) {
                    target = c * 255.0f / max_channel_;
                }
            } else if (chroma > 0.0f) {
                target = height < 0.0f ? (c - min_channel_) * max_channel_ / chroma : max_channel_;
            }
            return toChannel(c + (target - c) * amount);
        };
        return Support::Color::from_rgb(channel(base.r), channel(base.g), channel(base.b));
    }

    void Ripple::execute(Strip::Strip& strip, Iteration /*iteration*/) {
        const auto n = static_cast<std::size_t>(std::max<Strip::PixelIndex>(strip.length(), 0));
        if (n != heights_.size()) {
            heights_.assign(n, 0.0f);
            hue_offsets_.assign(n, 0.0f);
            active_ = 0;
            active_fronts_ = 0;
            settled_hue_ = 0.0f;
        }

        advance();
        spawn();

        std::fill(heights_.begin(), heights_.end(), 0.0f);
        for (std::size_t i = 0; i < active_; i++) {
            addHeights(ripples_[i]);
        }
        updateHueOffsets();
        for (std::size_t i = 0; i < n; i++) {
            const float height = std::clamp(intensity_ * heights_[i], -1.0f, 1.0f);
            strip.setPixelColor(static_cast<Strip::PixelIndex>(i), modulate(localBase(hue_offsets_[i]), height));
        }
    }
} // namespace Show
