#include "unity.h"

#include "../MockStrip.h"
#include "show/Christmas.h"
#include "support/Color.h"

namespace {
    unsigned long fake_now = 0;

    unsigned long fakeClock() {
        return fake_now;
    }

    void runAt(Show::Christmas& show, MockStrip& strip, unsigned long now) {
        fake_now = now;
        show.execute(strip, 0);
    }
} // namespace

void setUp() {
    fake_now = 0;
}

void tearDown() {}

// --- palette ----------------------------------------------------------------

void test_palette_anchors_are_exact() {
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(255, 20, 10), Show::Christmas::paletteColor(0));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(30, 255, 0), Show::Christmas::paletteColor(37));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(229, 45, 8), Show::Christmas::paletteColor(65));
}

void test_palette_wraps_from_green_back_to_red() {
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(255, 20, 10), Show::Christmas::paletteColor(66));
}

void test_palette_ramp_entries_are_ordered() {
    for (std::size_t i = 29; i < 36; i++) {
        const Strip::Color current = Show::Christmas::paletteColor(i);
        const Strip::Color next = Show::Christmas::paletteColor(i + 1);
        TEST_ASSERT_GREATER_THAN(Support::Color::red(next), Support::Color::red(current));
        TEST_ASSERT_GREATER_THAN(Support::Color::green(current), Support::Color::green(next));
    }
}

// --- rotation ---------------------------------------------------------------

void test_rotation_one_step_shifts_the_palette() {
    Show::Christmas show(5, 3, 0, 0, fakeClock);
    MockStrip strip(20);

    runAt(show, strip, 0);
    runAt(show, strip, 5000);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::Rotation), static_cast<int>(show.phase()));
    TEST_ASSERT_EQUAL_UINT32(0, show.rotationOffset());

    Strip::Color before[20];
    for (Strip::PixelIndex i = 0; i < strip.length(); i++) {
        before[i] = strip.getPixelColor(i);
    }

    runAt(show, strip, 5100);
    TEST_ASSERT_EQUAL_UINT32(1, show.rotationOffset());
    for (Strip::PixelIndex i = 0; i < strip.length() - 1; i++) {
        TEST_ASSERT_EQUAL_HEX32(before[i + 1], strip.getPixelColor(i));
    }
}

void test_rotation_step_count_follows_the_strip_length() {
    Show::Christmas show(5, 3, 5, 0, fakeClock);
    MockStrip strip(60);

    runAt(show, strip, 0);
    runAt(show, strip, 5000);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::Rotation), static_cast<int>(show.phase()));

    for (unsigned long step = 1; step < 180; step++) {
        runAt(show, strip, 5000 + step * 100);
    }
    TEST_ASSERT_EQUAL_UINT32(179, show.rotationStepsDone());
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::Rotation), static_cast<int>(show.phase()));

    runAt(show, strip, 5000 + 180 * 100);
    TEST_ASSERT_EQUAL_UINT32(180, show.rotationStepsDone());
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::ChunkA), static_cast<int>(show.phase()));
}

void test_zero_rotation_cycles_skip_the_phase() {
    Show::Christmas show(5, 0, 1, 0, fakeClock);
    MockStrip strip(60);
    runAt(show, strip, 0);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::ChunkA), static_cast<int>(show.phase()));
}

// --- chunk frames -----------------------------------------------------------

void test_chunk_frame_a_boundaries() {
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(255, 0, 0), Show::Christmas::chunkColor(true, 0));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(255, 0, 0), Show::Christmas::chunkColor(true, 89));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(0, 255, 0), Show::Christmas::chunkColor(true, 90));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(0, 255, 0), Show::Christmas::chunkColor(true, 119));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(255, 0, 0), Show::Christmas::chunkColor(true, 120));
}

void test_chunk_frame_b_boundaries() {
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(0, 255, 0), Show::Christmas::chunkColor(false, 0));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(0, 255, 0), Show::Christmas::chunkColor(false, 29));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(255, 0, 0), Show::Christmas::chunkColor(false, 30));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(255, 0, 0), Show::Christmas::chunkColor(false, 119));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(0, 255, 0), Show::Christmas::chunkColor(false, 120));
}

void test_zero_chunk_cycles_skip_the_phase() {
    Show::Christmas show(5, 1, 0, 1, fakeClock);
    MockStrip strip(4);

    runAt(show, strip, 0);
    runAt(show, strip, 5000);
    runAt(show, strip, 5400); // 4 rotation steps end here
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::FadeRed), static_cast<int>(show.phase()));
}

// --- phase timing -----------------------------------------------------------

void test_no_phase_advance_without_elapsed_time() {
    Show::Christmas show(5, 3, 5, 5, fakeClock);
    MockStrip strip(10);

    runAt(show, strip, 0);
    runAt(show, strip, 0);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::RotationBlend), static_cast<int>(show.phase()));
    for (Strip::PixelIndex i = 0; i < strip.length(); i++) {
        TEST_ASSERT_EQUAL_HEX32(0, strip.getPixelColor(i));
    }
}

void test_blend_reaches_target_at_the_deadline() {
    Show::Christmas show(5, 3, 5, 5, fakeClock);
    MockStrip strip(10);

    runAt(show, strip, 0);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::RotationBlend), static_cast<int>(show.phase()));

    runAt(show, strip, 5000);
    for (Strip::PixelIndex i = 0; i < strip.length(); i++) {
        TEST_ASSERT_EQUAL_HEX32(Show::Christmas::paletteColor(static_cast<std::size_t>(i)), strip.getPixelColor(i));
    }
}

void test_chunk_blends_and_holds_follow_the_deadlines() {
    Show::Christmas show(5, 0, 1, 0, fakeClock);
    MockStrip strip(120);

    runAt(show, strip, 0);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::ChunkA), static_cast<int>(show.phase()));

    runAt(show, strip, 5000);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::ChunkHoldA), static_cast<int>(show.phase()));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(255, 0, 0), strip.getPixelColor(0));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(0, 255, 0), strip.getPixelColor(90));

    runAt(show, strip, 19999);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::ChunkHoldA), static_cast<int>(show.phase()));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(255, 0, 0), strip.getPixelColor(0));

    runAt(show, strip, 20000);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::ChunkB), static_cast<int>(show.phase()));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(255, 0, 0), strip.getPixelColor(0));

    runAt(show, strip, 25000);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::ChunkHoldB), static_cast<int>(show.phase()));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(0, 255, 0), strip.getPixelColor(0));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(255, 0, 0), strip.getPixelColor(30));
}

void test_fade_targets_are_reached_and_repeat() {
    Show::Christmas show(5, 0, 0, 1, fakeClock);
    MockStrip strip(10);

    runAt(show, strip, 0);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::FadeRed), static_cast<int>(show.phase()));

    runAt(show, strip, 5000);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::FadeHoldRed), static_cast<int>(show.phase()));
    for (Strip::PixelIndex i = 0; i < strip.length(); i++) {
        TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(255, 20, 10), strip.getPixelColor(i));
    }

    runAt(show, strip, 20000);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::FadeGreen), static_cast<int>(show.phase()));
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(255, 20, 10), strip.getPixelColor(0));

    runAt(show, strip, 25000);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::FadeHoldGreen), static_cast<int>(show.phase()));
    for (Strip::PixelIndex i = 0; i < strip.length(); i++) {
        TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(30, 255, 0), strip.getPixelColor(i));
    }

    runAt(show, strip, 40000);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Show::Christmas::Phase::FadeRed), static_cast<int>(show.phase()));
}

void test_full_phase_order_repeats() {
    Show::Christmas show(5, 1, 1, 1, fakeClock);
    MockStrip strip(4);

    const Show::Christmas::Phase expected[] = {
        Show::Christmas::Phase::RotationBlend, Show::Christmas::Phase::Rotation,
        Show::Christmas::Phase::ChunkA,        Show::Christmas::Phase::ChunkHoldA,
        Show::Christmas::Phase::ChunkB,        Show::Christmas::Phase::ChunkHoldB,
        Show::Christmas::Phase::FadeRed,       Show::Christmas::Phase::FadeHoldRed,
        Show::Christmas::Phase::FadeGreen,     Show::Christmas::Phase::FadeHoldGreen,
        Show::Christmas::Phase::RotationBlend,
    };

    std::size_t observed = 0;
    for (unsigned long now = 0; now <= 85400; now += 100) {
        runAt(show, strip, now);
        if (observed == 0 || show.phase() != expected[observed - 1]) {
            TEST_ASSERT_EQUAL_INT(static_cast<int>(expected[observed]), static_cast<int>(show.phase()));
            observed++;
        }
    }

    TEST_ASSERT_EQUAL(static_cast<int>(sizeof(expected) / sizeof(expected[0])), static_cast<int>(observed));
    TEST_ASSERT_FALSE(show.isComplete());
}

void test_all_zero_cycles_hold_the_static_palette() {
    Show::Christmas show(5, 0, 0, 0, fakeClock);
    MockStrip strip(70);

    runAt(show, strip, 0);
    for (Strip::PixelIndex i = 0; i < strip.length(); i++) {
        TEST_ASSERT_EQUAL_HEX32(Show::Christmas::paletteColor(static_cast<std::size_t>(i)), strip.getPixelColor(i));
    }

    runAt(show, strip, 100000);
    for (Strip::PixelIndex i = 0; i < strip.length(); i++) {
        TEST_ASSERT_EQUAL_HEX32(Show::Christmas::paletteColor(static_cast<std::size_t>(i)), strip.getPixelColor(i));
    }
    TEST_ASSERT_FALSE(show.isComplete());
}

// --- tempo and parameter clamping -------------------------------------------

void test_default_tempo_matches_the_reference() {
    Show::Christmas show;
    TEST_ASSERT_EQUAL_INT(5, show.speed());
    TEST_ASSERT_EQUAL_INT(3, show.rotationCycles());
    TEST_ASSERT_EQUAL_INT(5, show.chunkCycles());
    TEST_ASSERT_EQUAL_INT(5, show.fadeCycles());
    TEST_ASSERT_EQUAL_UINT32(5000, show.blendMs());
    TEST_ASSERT_EQUAL_UINT32(15000, show.holdMs());
    TEST_ASSERT_EQUAL_UINT32(100, show.stepMs());
}

void test_tempo_follows_speed() {
    Show::Christmas fast(10);
    TEST_ASSERT_EQUAL_UINT32(2500, fast.blendMs());
    TEST_ASSERT_EQUAL_UINT32(7500, fast.holdMs());
    TEST_ASSERT_EQUAL_UINT32(50, fast.stepMs());

    Show::Christmas slow(2);
    TEST_ASSERT_EQUAL_UINT32(12500, slow.blendMs());
    TEST_ASSERT_EQUAL_UINT32(37500, slow.holdMs());
    TEST_ASSERT_EQUAL_UINT32(250, slow.stepMs());
}

void test_full_and_partial_overrides() {
    Show::Christmas full(8, 2, 4, 1);
    TEST_ASSERT_EQUAL_INT(8, full.speed());
    TEST_ASSERT_EQUAL_INT(2, full.rotationCycles());
    TEST_ASSERT_EQUAL_INT(4, full.chunkCycles());
    TEST_ASSERT_EQUAL_INT(1, full.fadeCycles());

    Show::Christmas partial(10);
    TEST_ASSERT_EQUAL_INT(10, partial.speed());
    TEST_ASSERT_EQUAL_INT(3, partial.rotationCycles());
    TEST_ASSERT_EQUAL_INT(5, partial.chunkCycles());
    TEST_ASSERT_EQUAL_INT(5, partial.fadeCycles());
}

void test_speed_is_clamped() {
    TEST_ASSERT_EQUAL_INT(1, Show::Christmas(0).speed());
    TEST_ASSERT_EQUAL_INT(10, Show::Christmas(99).speed());
}

void test_cycle_counts_are_clamped() {
    Show::Christmas low(5, -1, -5, -3);
    TEST_ASSERT_EQUAL_INT(0, low.rotationCycles());
    TEST_ASSERT_EQUAL_INT(0, low.chunkCycles());
    TEST_ASSERT_EQUAL_INT(0, low.fadeCycles());

    Show::Christmas high(5, 21, 25, 99);
    TEST_ASSERT_EQUAL_INT(20, high.rotationCycles());
    TEST_ASSERT_EQUAL_INT(20, high.chunkCycles());
    TEST_ASSERT_EQUAL_INT(20, high.fadeCycles());
}

int runUnityTests() {
    UNITY_BEGIN();

    RUN_TEST(test_palette_anchors_are_exact);
    RUN_TEST(test_palette_wraps_from_green_back_to_red);
    RUN_TEST(test_palette_ramp_entries_are_ordered);

    RUN_TEST(test_rotation_one_step_shifts_the_palette);
    RUN_TEST(test_rotation_step_count_follows_the_strip_length);
    RUN_TEST(test_zero_rotation_cycles_skip_the_phase);

    RUN_TEST(test_chunk_frame_a_boundaries);
    RUN_TEST(test_chunk_frame_b_boundaries);
    RUN_TEST(test_zero_chunk_cycles_skip_the_phase);

    RUN_TEST(test_no_phase_advance_without_elapsed_time);
    RUN_TEST(test_blend_reaches_target_at_the_deadline);
    RUN_TEST(test_chunk_blends_and_holds_follow_the_deadlines);
    RUN_TEST(test_fade_targets_are_reached_and_repeat);
    RUN_TEST(test_full_phase_order_repeats);
    RUN_TEST(test_all_zero_cycles_hold_the_static_palette);

    RUN_TEST(test_default_tempo_matches_the_reference);
    RUN_TEST(test_tempo_follows_speed);
    RUN_TEST(test_full_and_partial_overrides);
    RUN_TEST(test_speed_is_clamped);
    RUN_TEST(test_cycle_counts_are_clamped);

    return UNITY_END();
}

int main() {
    return runUnityTests();
}
