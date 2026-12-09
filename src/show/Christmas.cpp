#include "Christmas.h"

#include <algorithm>
#include <array>

#include "../support/Color.h"
#include "../Timer.h"

#ifdef ARDUINO
#include <Arduino.h>
#endif

namespace {
    constexpr Strip::Color kWarmRed = 0xFF140A;   // (255, 20, 10)
    constexpr Strip::Color kDarkGreen = 0x1EFF00; // (30, 255, 0)
    constexpr Strip::Color kPureRed = 0xFF0000;   // (255, 0, 0)
    constexpr Strip::Color kPureGreen = 0x00FF00; // (0, 255, 0)

    // 29 warm-red pixels, the eight ramp entries toward dark green, 21 dark
    // green pixels, then the same eight ramp entries in reverse.
    constexpr std::array<Strip::Color, Show::Christmas::kPaletteSize> kPalette = {{
        kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,
        kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,
        kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,
        kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,   kWarmRed,
        0xE52D08, // (229, 45, 8)
        0xCC4707, // (204, 71, 7)
        0xB46206, // (180, 98, 6)
        0x9A7C05, // (154, 124, 5)
        0x819504, // (129, 149, 4)
        0x69B003, // (105, 176, 3)
        0x4FCA02, // (79, 202, 2)
        0x36E401, // (54, 228, 1)
        kDarkGreen, kDarkGreen, kDarkGreen, kDarkGreen, kDarkGreen, kDarkGreen, kDarkGreen, kDarkGreen,
        kDarkGreen, kDarkGreen, kDarkGreen, kDarkGreen, kDarkGreen, kDarkGreen, kDarkGreen, kDarkGreen,
        kDarkGreen, kDarkGreen, kDarkGreen, kDarkGreen, kDarkGreen,
        0x36E401, // (54, 228, 1)
        0x4FCA02, // (79, 202, 2)
        0x69B003, // (105, 176, 3)
        0x819504, // (129, 149, 4)
        0x9A7C05, // (154, 124, 5)
        0xB46206, // (180, 98, 6)
        0xCC4707, // (204, 71, 7)
        0xE52D08, // (229, 45, 8)
    }};

    unsigned long defaultClock() {
#ifdef ARDUINO
        return millis();
#else
        return ::millis();
#endif
    }

    Strip::ColorComponent lerpComponent(Strip::ColorComponent from, Strip::ColorComponent to, float progress) {
        const float value = static_cast<float>(from) + (static_cast<float>(to) - static_cast<float>(from)) * progress;
        return static_cast<Strip::ColorComponent>(std::clamp(value, 0.0f, 255.0f));
    }
} // namespace

namespace Show {
    Christmas::Christmas(int speed, int rotation_cycles, int chunk_cycles, int fade_cycles, Clock clock)
        : clock_(clock == nullptr ? &defaultClock : clock), speed_(std::clamp(speed, 1, 10)),
          rotation_cycles_(std::clamp(rotation_cycles, 0, 20)), chunk_cycles_(std::clamp(chunk_cycles, 0, 20)),
          fade_cycles_(std::clamp(fade_cycles, 0, 20)) {
        blend_ms_ = 25000UL / static_cast<unsigned long>(speed_);
        hold_ms_ = 3UL * blend_ms_;
        step_ms_ = 500UL / static_cast<unsigned long>(speed_);
    }

    Strip::Color Christmas::warmRed() {
        return kWarmRed;
    }

    Strip::Color Christmas::darkGreen() {
        return kDarkGreen;
    }

    Strip::Color Christmas::paletteColor(std::size_t index) {
        return kPalette[index % kPaletteSize];
    }

    Strip::Color Christmas::chunkColor(bool frame_a, Strip::PixelIndex pixel_index) {
        const int position = static_cast<int>(pixel_index) % kChunkPeriod;
        if (frame_a) {
            return position < 90 ? kPureRed : kPureGreen;
        }
        return position < 30 ? kPureGreen : kPureRed;
    }

    bool Christmas::allPhasesDisabled() const {
        return rotation_cycles_ == 0 && chunk_cycles_ == 0 && fade_cycles_ == 0;
    }

    bool Christmas::isBlendPhase(Phase phase) {
        switch (phase) {
            case Phase::RotationBlend:
            case Phase::ChunkA:
            case Phase::ChunkB:
            case Phase::FadeRed:
            case Phase::FadeGreen:
                return true;
            default:
                return false;
        }
    }

    bool Christmas::isHoldPhase(Phase phase) {
        switch (phase) {
            case Phase::ChunkHoldA:
            case Phase::ChunkHoldB:
            case Phase::FadeHoldRed:
            case Phase::FadeHoldGreen:
                return true;
            default:
                return false;
        }
    }

    Christmas::Phase Christmas::firstPhase() const {
        if (rotation_cycles_ > 0) return Phase::RotationBlend;
        if (chunk_cycles_ > 0) return Phase::ChunkA;
        return Phase::FadeRed;
    }

    Christmas::Phase Christmas::afterRotation() const {
        if (chunk_cycles_ > 0) return Phase::ChunkA;
        if (fade_cycles_ > 0) return Phase::FadeRed;
        return Phase::RotationBlend;
    }

    Christmas::Phase Christmas::afterChunkCycle() const {
        if (fade_cycles_ > 0) return Phase::FadeRed;
        if (rotation_cycles_ > 0) return Phase::RotationBlend;
        return Phase::ChunkA;
    }

    Christmas::Phase Christmas::afterFadeCycle() const {
        if (rotation_cycles_ > 0) return Phase::RotationBlend;
        if (chunk_cycles_ > 0) return Phase::ChunkA;
        return Phase::FadeRed;
    }

    void Christmas::fillTargetColors(Phase phase, Strip::PixelIndex length) {
        target_colors_.resize(static_cast<std::size_t>(length));
        for (Strip::PixelIndex i = 0; i < length; i++) {
            switch (phase) {
                case Phase::RotationBlend:
                    target_colors_[i] = paletteColor(static_cast<std::size_t>(i));
                    break;
                case Phase::ChunkA:
                    target_colors_[i] = chunkColor(true, i);
                    break;
                case Phase::ChunkB:
                    target_colors_[i] = chunkColor(false, i);
                    break;
                case Phase::FadeRed:
                    target_colors_[i] = kWarmRed;
                    break;
                case Phase::FadeGreen:
                    target_colors_[i] = kDarkGreen;
                    break;
                default:
                    break;
            }
        }
    }

    void Christmas::enterPhase(Strip::Strip& strip, unsigned long now, Phase phase) {
        phase_ = phase;
        phase_start_ms_ = now;

        if (phase == Phase::Rotation) {
            rotation_offset_ = 0;
            rotation_steps_done_ = 0;
            rotation_steps_total_ =
                static_cast<unsigned long>(rotation_cycles_) * static_cast<unsigned long>(strip.length());
            return;
        }

        if (!isBlendPhase(phase)) {
            return;
        }

        const Strip::PixelIndex length = strip.length();
        initial_colors_.resize(static_cast<std::size_t>(length));
        for (Strip::PixelIndex i = 0; i < length; i++) {
            initial_colors_[i] = strip.getPixelColor(i);
        }
        fillTargetColors(phase, length);
    }

    void Christmas::paintPalette(Strip::Strip& strip, unsigned long offset) const {
        for (Strip::PixelIndex i = 0; i < strip.length(); i++) {
            strip.setPixelColor(i, paletteColor(static_cast<std::size_t>(i) + offset));
        }
    }

    void Christmas::paintTargetPhase(Strip::Strip& strip, Phase phase, Strip::PixelIndex length) const {
        switch (phase) {
            case Phase::RotationBlend:
                paintPalette(strip, 0);
                break;
            case Phase::Rotation:
                paintPalette(strip, rotation_offset_);
                break;
            case Phase::ChunkA:
            case Phase::ChunkHoldA:
                for (Strip::PixelIndex i = 0; i < length; i++) {
                    strip.setPixelColor(i, chunkColor(true, i));
                }
                break;
            case Phase::ChunkB:
            case Phase::ChunkHoldB:
                for (Strip::PixelIndex i = 0; i < length; i++) {
                    strip.setPixelColor(i, chunkColor(false, i));
                }
                break;
            case Phase::FadeRed:
            case Phase::FadeHoldRed:
                strip.fill(kWarmRed);
                break;
            case Phase::FadeGreen:
            case Phase::FadeHoldGreen:
                strip.fill(kDarkGreen);
                break;
        }
    }

    Strip::Color Christmas::blendColor(Strip::Color from, Strip::Color to, float progress) {
        return Support::Color::from_rgb(lerpComponent(Support::Color::red(from), Support::Color::red(to), progress),
                                        lerpComponent(Support::Color::green(from), Support::Color::green(to), progress),
                                        lerpComponent(Support::Color::blue(from), Support::Color::blue(to), progress));
    }

    void Christmas::paintBlend(Strip::Strip& strip, unsigned long elapsed) const {
        float progress = 1.0f;
        if (blend_ms_ > 0) {
            progress = std::min(static_cast<float>(elapsed) / static_cast<float>(blend_ms_), 1.0f);
        }

        const Strip::PixelIndex length = strip.length();
        for (Strip::PixelIndex i = 0; i < length; i++) {
            const auto index = static_cast<std::size_t>(i);
            const Strip::Color from = index < initial_colors_.size() ? initial_colors_[index] : strip.getPixelColor(i);
            const Strip::Color to = index < target_colors_.size() ? target_colors_[index] : from;
            strip.setPixelColor(i, blendColor(from, to, progress));
        }
    }

    void Christmas::advance(Strip::Strip& strip, unsigned long now) {
        const Strip::PixelIndex length = strip.length();

        while (true) {
            const unsigned long elapsed = now - phase_start_ms_;

            if (isBlendPhase(phase_)) {
                if (elapsed >= blend_ms_) {
                    paintTargetPhase(strip, phase_, length);
                    switch (phase_) {
                        case Phase::RotationBlend:
                            enterPhase(strip, now, Phase::Rotation);
                            break;
                        case Phase::ChunkA:
                            enterPhase(strip, now, Phase::ChunkHoldA);
                            break;
                        case Phase::ChunkB:
                            enterPhase(strip, now, Phase::ChunkHoldB);
                            break;
                        case Phase::FadeRed:
                            enterPhase(strip, now, Phase::FadeHoldRed);
                            break;
                        case Phase::FadeGreen:
                            enterPhase(strip, now, Phase::FadeHoldGreen);
                            break;
                        default:
                            break;
                    }
                    continue;
                }
                paintBlend(strip, elapsed);
                return;
            }

            if (isHoldPhase(phase_)) {
                paintTargetPhase(strip, phase_, length);
                if (elapsed < hold_ms_) {
                    return;
                }
                switch (phase_) {
                    case Phase::ChunkHoldA:
                        enterPhase(strip, now, Phase::ChunkB);
                        break;
                    case Phase::ChunkHoldB:
                        chunk_cycle_++;
                        if (chunk_cycle_ >= chunk_cycles_) {
                            chunk_cycle_ = 0;
                            enterPhase(strip, now, afterChunkCycle());
                        } else {
                            enterPhase(strip, now, Phase::ChunkA);
                        }
                        break;
                    case Phase::FadeHoldRed:
                        enterPhase(strip, now, Phase::FadeGreen);
                        break;
                    case Phase::FadeHoldGreen:
                        fade_cycle_++;
                        if (fade_cycle_ >= fade_cycles_) {
                            fade_cycle_ = 0;
                            enterPhase(strip, now, afterFadeCycle());
                        } else {
                            enterPhase(strip, now, Phase::FadeRed);
                        }
                        break;
                    default:
                        break;
                }
                continue;
            }

            // Phase::Rotation
            if (step_ms_ > 0) {
                const unsigned long steps = elapsed / step_ms_;
                if (steps > 0) {
                    const unsigned long remaining = rotation_steps_total_ - rotation_steps_done_;
                    const unsigned long applied = std::min(steps, remaining);
                    rotation_offset_ += applied;
                    rotation_steps_done_ += applied;
                    phase_start_ms_ += applied * step_ms_;
                    if (rotation_steps_done_ >= rotation_steps_total_) {
                        enterPhase(strip, now, afterRotation());
                        continue;
                    }
                }
            }
            paintPalette(strip, rotation_offset_);
            return;
        }
    }

    void Christmas::execute(Strip::Strip& strip, Iteration iteration) {
        (void)iteration;

        if (allPhasesDisabled()) {
            paintPalette(strip, 0);
            return;
        }

        const unsigned long now = clock_();
        if (!started_) {
            started_ = true;
            chunk_cycle_ = 0;
            fade_cycle_ = 0;
            enterPhase(strip, now, firstPhase());
        }
        advance(strip, now);
    }
} // namespace Show
