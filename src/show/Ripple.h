#ifndef LEDZ_RIPPLE_H
#define LEDZ_RIPPLE_H

#include <array>
#include <cstddef>
#include <vector>

#include "Show.h"
#include "support/Random.h"

namespace Show {
    /** Which property of the base colour the waves modulate. */
    enum class RippleMode { Brightness, Chroma };

    /**
     * Ripple - stones thrown into water.
     *
     * Random drops send fading wave trains in both directions. The signed wave
     * heights of all ripples are summed per pixel and then modulate the base
     * colour, so ripples can reinforce or cancel each other. Each wave front
     * also turns the hue of the base colour by a constant step. That change
     * travels on to both strip ends after the wave itself has faded, so every
     * pixel gets the same steps and the background stays one colour.
     */
    class Ripple : public Show {
    public:
        static constexpr std::size_t kMaxRipples = 16;
        static constexpr std::size_t kMaxHueFronts = 64;

        struct Drop {
            float origin;   // pixel position of the impact
            float front;    // distance the wave front has travelled, in pixels
            float strength; // initial amplitude, 0..1
        };

        /**
         * @param r Red component of the base colour
         * @param g Green component of the base colour
         * @param b Blue component of the base colour
         * @param mode property of the base colour the waves modulate
         * @param probability chance of a new drop per frame, clamped to [0, 1]
         * @param speed pixels per frame, clamped to [0.05, 4]
         * @param wavelength pixels between two crests, clamped to [2, 100]
         * @param reach pixels a ripple travels before it has faded out, clamped to [1, 1000]
         * @param intensity strength of the modulation, clamped to [0, 1]
         * @param hue_step hue change in degrees each wave front leaves behind, clamped to [-180, 180]
         * @param hue_range largest hue distance from the base colour in degrees, clamped to [0, 180]; the hue
         *                  turns back at the limit, except that 180 lets it go round the colour wheel
         */
        Ripple(uint8_t r, uint8_t g, uint8_t b, RippleMode mode, float probability, float speed, float wavelength,
               float reach, float intensity, float hue_step, float hue_range);

        void execute(Strip::Strip& strip, Iteration iteration) override;

        /**
         * Start a ripple. It becomes visible as its front advances on the
         * following frames. If kMaxHueFronts hue changes are still under way,
         * the ripple does not change the hue.
         * @return false if kMaxRipples are already active
         */
        bool drop(float origin, float strength);

        [[nodiscard]] Strip::Color baseColor() const { return base_; }
        [[nodiscard]] RippleMode mode() const { return mode_; }
        [[nodiscard]] float probability() const { return probability_; }
        [[nodiscard]] float speed() const { return speed_; }
        [[nodiscard]] float wavelength() const { return wavelength_; }
        [[nodiscard]] float reach() const { return reach_; }
        [[nodiscard]] float intensity() const { return intensity_; }
        [[nodiscard]] float hueStep() const { return hue_step_; }
        [[nodiscard]] float hueRange() const { return hue_range_; }

        [[nodiscard]] std::size_t activeCount() const { return active_; }
        /** Active ripple @p i, with i < activeCount(). */
        [[nodiscard]] const Drop& ripple(std::size_t i) const { return ripples_[i]; }
        /** Current amplitude of a ripple: its strength, faded by the distance travelled. */
        [[nodiscard]] float amplitude(const Drop& ripple) const;
        /** Hue offset of pixel @p i's local base colour in degrees. */
        [[nodiscard]] float hueOffset(std::size_t i) const { return hue_offsets_[i]; }
        /** Hue changes still travelling along the strip. */
        [[nodiscard]] std::size_t hueFrontCount() const { return active_fronts_; }

    private:
        struct Rgb {
            float r;
            float g;
            float b;
        };

        struct HueFront {
            float origin;
            float front; // distance travelled, in pixels
        };

        Strip::Color base_;
        RippleMode mode_;
        float probability_;
        float speed_;
        float wavelength_;
        float reach_;
        float intensity_;
        float hue_step_;
        float hue_range_;

        float min_channel_; // smallest channel of the base colour
        float max_channel_; // largest channel of the base colour
        float hue_ = 0.0f;  // hue of the base colour in degrees; 0 for greys

        std::array<Drop, kMaxRipples> ripples_{};
        std::size_t active_ = 0; // ripples_[0, active_) are in use
        std::array<HueFront, kMaxHueFronts> hue_fronts_{};
        std::size_t active_fronts_ = 0;
        float settled_hue_ = 0.0f; // sum of the steps that have reached both ends

        // Rebuilt every frame
        std::vector<float> heights_;
        std::vector<float> hue_offsets_;
        Support::Random gen_;

        void advance();
        void spawn();
        void addHeights(const Drop& ripple);
        void updateHueOffsets();
        [[nodiscard]] float trainLength() const;
        [[nodiscard]] float limitHue(float turned) const;
        [[nodiscard]] Rgb localBase(float hue_offset) const;
        [[nodiscard]] Strip::Color modulate(const Rgb& base, float height) const;
    };
} // namespace Show

#endif // LEDZ_RIPPLE_H
