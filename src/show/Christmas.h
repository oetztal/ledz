#ifndef LEDZ_CHRISTMAS_H
#define LEDZ_CHRISTMAS_H

#include <cstddef>
#include <vector>

#include "Show.h"

namespace Show {
    /**
     * Christmas - an endless festive loop of red/green candy-cane patterns.
     *
     * The show cycles through three phases in order: a rotating 66-entry
     * candy-cane palette, blends between alternating 60-pixel red/green
     * blocks, and whole-strip fades between warm red and dark green. Every
     * blend, hold and rotation step is paced from wall-clock milliseconds so
     * execute() never blocks the LED task.
     *
     * The clock is injectable so native tests can jump across blends and
     * holds without sleeping. The factory passes no clock and therefore uses
     * millis().
     */
    class Christmas : public Show {
    public:
        using Clock = unsigned long (*)();

        /** Entries in the rotation palette, including both ramps. */
        static constexpr std::size_t kPaletteSize = 66;
        /** Width of one chunk block in pixels. */
        static constexpr int kChunkBlock = 60;
        /** Chunk pattern period in pixels (two blocks). */
        static constexpr int kChunkPeriod = 120;

        enum class Phase {
            RotationBlend,
            Rotation,
            ChunkA,
            ChunkHoldA,
            ChunkB,
            ChunkHoldB,
            FadeRed,
            FadeHoldRed,
            FadeGreen,
            FadeHoldGreen,
        };

        /**
         * @param speed tempo control, clamped to [1, 10]
         * @param rotation_cycles rotation repeats, clamped to [0, 20]
         * @param chunk_cycles block-blend repeats, clamped to [0, 20]
         * @param fade_cycles whole-strip fade repeats, clamped to [0, 20]
         * @param clock time source in milliseconds; nullptr uses millis()
         */
        explicit Christmas(int speed = 5, int rotation_cycles = 3, int chunk_cycles = 5, int fade_cycles = 5,
                           Clock clock = nullptr);

        void execute(Strip::Strip& strip, Iteration iteration) override;

        [[nodiscard]] int speed() const { return speed_; }
        [[nodiscard]] int rotationCycles() const { return rotation_cycles_; }
        [[nodiscard]] int chunkCycles() const { return chunk_cycles_; }
        [[nodiscard]] int fadeCycles() const { return fade_cycles_; }

        /** Blend duration in milliseconds: 25000 / speed. */
        [[nodiscard]] unsigned long blendMs() const { return blend_ms_; }
        /** Hold duration in milliseconds: 3 * blendMs(). */
        [[nodiscard]] unsigned long holdMs() const { return hold_ms_; }
        /** Rotation step interval in milliseconds: 500 / speed. */
        [[nodiscard]] unsigned long stepMs() const { return step_ms_; }

        [[nodiscard]] Phase phase() const { return phase_; }
        [[nodiscard]] unsigned long rotationOffset() const { return rotation_offset_; }
        [[nodiscard]] unsigned long rotationStepsDone() const { return rotation_steps_done_; }

        /** Candy-cane palette entry at @p index, wrapped modulo kPaletteSize. */
        [[nodiscard]] static Strip::Color paletteColor(std::size_t index);

        /** Chunk pattern colour for frame A or B at @p pixel_index. */
        [[nodiscard]] static Strip::Color chunkColor(bool frame_a, Strip::PixelIndex pixel_index);

        /** Warm red used by the fade phase and the palette's first section. */
        [[nodiscard]] static Strip::Color warmRed();
        /** Dark green used by the fade phase and the palette's middle section. */
        [[nodiscard]] static Strip::Color darkGreen();

    private:
        Clock clock_;
        int speed_;
        int rotation_cycles_;
        int chunk_cycles_;
        int fade_cycles_;
        unsigned long blend_ms_;
        unsigned long hold_ms_;
        unsigned long step_ms_;

        Phase phase_ = Phase::RotationBlend;
        bool started_ = false;
        unsigned long phase_start_ms_ = 0;
        unsigned long rotation_offset_ = 0;
        unsigned long rotation_steps_done_ = 0;
        unsigned long rotation_steps_total_ = 0;
        int chunk_cycle_ = 0;
        int fade_cycle_ = 0;

        std::vector<Strip::Color> initial_colors_;
        std::vector<Strip::Color> target_colors_;

        [[nodiscard]] bool allPhasesDisabled() const;

        [[nodiscard]] static bool isBlendPhase(Phase phase);
        [[nodiscard]] static bool isHoldPhase(Phase phase);

        [[nodiscard]] Phase firstPhase() const;
        [[nodiscard]] Phase afterRotation() const;
        [[nodiscard]] Phase afterChunkCycle() const;
        [[nodiscard]] Phase afterFadeCycle() const;

        void enterPhase(Strip::Strip& strip, unsigned long now, Phase phase);
        void advance(Strip::Strip& strip, unsigned long now);

        void fillTargetColors(Phase phase, Strip::PixelIndex length);
        void paintTargetPhase(Strip::Strip& strip, Phase phase, Strip::PixelIndex length) const;
        void paintPalette(Strip::Strip& strip, unsigned long offset) const;
        void paintBlend(Strip::Strip& strip, unsigned long elapsed) const;

        [[nodiscard]] static Strip::Color blendColor(Strip::Color from, Strip::Color to, float progress);
    };
} // namespace Show

#endif // LEDZ_CHRISTMAS_H
