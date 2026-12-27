#include "unity.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "../MockStrip.h"
#include "show/Ripple.h"
#include "support/Color.h"
#include "support/Random.h"

using Show::Ripple;
using Show::RippleMode;

namespace {
    constexpr Strip::Color kBase = 0x0A3278; // (10, 50, 120)

    struct Params {
        Strip::Color base = kBase;
        RippleMode mode = RippleMode::Brightness;
        float probability = 0.0f;
        float speed = 0.5f;
        float wavelength = 12.0f;
        float reach = 80.0f;
        float intensity = 0.8f;
        float hue_step = 0.0f;
        float hue_range = 180.0f;
    };

    Ripple make(const Params& p) {
        return Ripple(Support::Color::red(p.base), Support::Color::green(p.base), Support::Color::blue(p.base), p.mode,
                      p.probability, p.speed, p.wavelength, p.reach, p.intensity, p.hue_step, p.hue_range);
    }

    void run(Ripple& show, MockStrip& strip, int frames) {
        for (int i = 0; i < frames; i++) {
            show.execute(strip, static_cast<Show::Iteration>(i));
        }
    }

    int maxChannel(Strip::Color c) {
        return std::max({Support::Color::red(c), Support::Color::green(c), Support::Color::blue(c)});
    }

    int minChannel(Strip::Color c) {
        return std::min({Support::Color::red(c), Support::Color::green(c), Support::Color::blue(c)});
    }

    void assertAll(const MockStrip& strip, Strip::Color expected) {
        for (Strip::PixelIndex i = 0; i < strip.length(); i++) {
            TEST_ASSERT_EQUAL_HEX32(expected, strip.getPixelColor(i));
        }
    }
} // namespace

void setUp() {
    Support::setRandomSeedOverride(42);
}

void tearDown() {
    Support::clearRandomSeedOverride();
}

// --- motion -----------------------------------------------------------------

void test_rests_at_base_colour_without_drops() {
    Ripple show = make({});
    MockStrip strip(50);
    for (int i = 0; i < 200; i++) {
        run(show, strip, 1);
        assertAll(strip, kBase);
    }
}

void test_ripple_spreads_symmetrically() {
    Params p;
    p.hue_step = 30.0f;
    Ripple show = make(p);
    MockStrip strip(201);
    run(show, strip, 1);
    show.drop(100.0f, 1.0f);
    bool moved = false;
    for (int frame = 0; frame < 170; frame++) {
        run(show, strip, 1);
        for (Strip::PixelIndex d = 1; d <= 100; d++) {
            TEST_ASSERT_EQUAL_HEX32(strip.getPixelColor(100 - d), strip.getPixelColor(100 + d));
            moved = moved || strip.getPixelColor(100 + d) != kBase;
        }
    }
    TEST_ASSERT_TRUE(moved);
}

void test_water_is_calm_ahead_of_and_behind_the_wave() {
    Ripple show = make({});
    MockStrip strip(201);
    run(show, strip, 1);
    show.drop(100.0f, 1.0f);
    run(show, strip, 80); // front at 40, train covers distances 16..40

    for (Strip::PixelIndex d = 0; d < 16; d++) {
        TEST_ASSERT_EQUAL_HEX32(kBase, strip.getPixelColor(100 + d));
        TEST_ASSERT_EQUAL_HEX32(kBase, strip.getPixelColor(100 - d));
    }
    for (Strip::PixelIndex d = 41; d <= 100; d++) {
        TEST_ASSERT_EQUAL_HEX32(kBase, strip.getPixelColor(100 + d));
    }
    // A quarter wavelength behind the front is the leading crest, three
    // quarters is the first trough; both sides carry them.
    TEST_ASSERT_GREATER_THAN(120, maxChannel(strip.getPixelColor(137)));
    TEST_ASSERT_GREATER_THAN(120, maxChannel(strip.getPixelColor(63)));
    TEST_ASSERT_LESS_THAN(120, maxChannel(strip.getPixelColor(131)));
    TEST_ASSERT_LESS_THAN(120, maxChannel(strip.getPixelColor(69)));
}

void test_ripple_decays_steadily_and_ends_at_reach() {
    Ripple show = make({});
    MockStrip strip(201);
    run(show, strip, 1);
    show.drop(100.0f, 1.0f);
    float previous = 2.0f;
    for (int frame = 0; frame < 159; frame++) { // front reaches 79.5 of 80
        run(show, strip, 1);
        TEST_ASSERT_EQUAL(1, show.activeCount());
        const float amplitude = show.amplitude(show.ripple(0));
        TEST_ASSERT_TRUE(amplitude < previous);
        previous = amplitude;
    }
    TEST_ASSERT_TRUE(previous < 0.001f);
    assertAll(strip, kBase); // already invisible, so the end cannot be seen
    run(show, strip, 1);
    TEST_ASSERT_EQUAL(0, show.activeCount());
    assertAll(strip, kBase);
}

void test_waves_do_not_reflect_at_the_ends() {
    Params p;
    p.reach = 1000.0f;
    Ripple show = make(p);
    MockStrip strip(60);
    run(show, strip, 1);
    show.drop(5.0f, 1.0f);
    run(show, strip, 2 * (54 + 24) + 2); // the train has just left the far end
    for (int i = 0; i < 300; i++) {
        run(show, strip, 1);
        assertAll(strip, kBase);
    }
}

void test_very_short_strips() {
    Params p;
    p.probability = 1.0f;
    p.hue_step = 180.0f;
    for (Strip::PixelIndex n = 0; n <= 2; n++) {
        Ripple show = make(p);
        MockStrip strip(n);
        run(show, strip, 500);
    }
}

// --- drops and overlap ------------------------------------------------------

void test_certain_drops_fill_up_to_the_limit() {
    Params p;
    p.probability = 1.0f;
    p.hue_step = 20.0f;
    Ripple show = make(p);
    MockStrip strip(100);
    for (std::size_t i = 1; i <= Ripple::kMaxRipples; i++) {
        run(show, strip, 1);
        TEST_ASSERT_EQUAL(i, show.activeCount());
    }
    const Ripple::Drop first = show.ripple(0);
    run(show, strip, 1);
    TEST_ASSERT_EQUAL(Ripple::kMaxRipples, show.activeCount());
    TEST_ASSERT_EQUAL_FLOAT(first.origin, show.ripple(0).origin);
    TEST_ASSERT_EQUAL_FLOAT(first.front + 0.5f, show.ripple(0).front);
    TEST_ASSERT_FALSE(show.drop(1.0f, 1.0f));
}

void test_random_drops_stay_in_range() {
    Params p;
    p.probability = 1.0f;
    p.reach = 1.0f; // every ripple ends quickly, so slots keep turning over
    p.hue_step = 20.0f;
    Ripple show = make(p);
    MockStrip strip(100);
    float lowest = 100.0f;
    float highest = 0.0f;
    for (int frame = 0; frame < 2000; frame++) {
        run(show, strip, 1);
        const Ripple::Drop& newest = show.ripple(show.activeCount() - 1);
        TEST_ASSERT_TRUE(newest.origin >= 0.0f && newest.origin <= 99.0f);
        TEST_ASSERT_TRUE(newest.strength >= 0.5f && newest.strength <= 1.0f);
        lowest = std::min(lowest, newest.origin);
        highest = std::max(highest, newest.origin);
    }
    TEST_ASSERT_TRUE(lowest < 5.0f && highest > 94.0f);
}

void test_crests_reinforce() {
    MockStrip one(201);
    MockStrip two(201);
    Ripple single = make({});
    Ripple both = make({});
    run(single, one, 1);
    run(both, two, 1);
    single.drop(80.0f, 0.5f);
    both.drop(80.0f, 0.5f);
    both.drop(120.0f, 0.5f);
    run(single, one, 46); // front at 23: leading crests meet at pixel 100
    run(both, two, 46);
    TEST_ASSERT_GREATER_THAN(120, maxChannel(one.getPixelColor(100)));
    TEST_ASSERT_GREATER_THAN(maxChannel(one.getPixelColor(100)), maxChannel(two.getPixelColor(100)));
}

void test_crest_and_trough_cancel() {
    Ripple show = make({});
    MockStrip strip(201);
    run(show, strip, 1);
    // A negative strength is the mirror image of a drop: a trough leads.
    show.drop(80.0f, 0.7f);
    show.drop(120.0f, -0.7f);
    run(show, strip, 46);
    TEST_ASSERT_EQUAL_HEX32(kBase, strip.getPixelColor(100));
    TEST_ASSERT_TRUE(strip.getPixelColor(98) != kBase);
}

void test_large_sums_are_limited_to_full_crest_and_trough() {
    Params p;
    p.intensity = 1.0f;
    Ripple show = make(p);
    MockStrip strip(201);
    run(show, strip, 1);
    for (std::size_t i = 0; i < Ripple::kMaxRipples; i++) {
        show.drop(100.0f, 1.0f);
    }
    run(show, strip, 40); // front at 20
    TEST_ASSERT_EQUAL_HEX32(Support::Color::from_rgb(21, 106, 255), strip.getPixelColor(117));
    TEST_ASSERT_EQUAL_HEX32(0x000000, strip.getPixelColor(111));
}

void test_length_change_starts_over() {
    Params p;
    p.hue_step = 90.0f;
    Ripple show = make(p);
    MockStrip strip(100);
    run(show, strip, 1);
    show.drop(50.0f, 1.0f);
    run(show, strip, 60);
    MockStrip longer(150);
    run(show, longer, 1);
    TEST_ASSERT_EQUAL(0, show.activeCount());
    assertAll(longer, kBase);
}

// --- hue step ---------------------------------------------------------------

void test_hue_step_is_the_same_everywhere() {
    for (const float speed : {0.3f, 0.5f, 4.0f}) {
        Params p;
        p.hue_step = 20.0f;
        p.speed = speed;
        Ripple show = make(p);
        MockStrip strip(301);
        run(show, strip, 1);
        show.drop(40.0f, 0.5f);
        run(show, strip, 1000);
        // Far beyond reach (80) as well: the whole strip has the new colour.
        TEST_ASSERT_EQUAL(0, show.activeCount());
        TEST_ASSERT_EQUAL(0, show.hueFrontCount());
        for (std::size_t i = 0; i < 301; i++) {
            TEST_ASSERT_EQUAL_FLOAT(20.0f, show.hueOffset(i));
        }
        const Strip::Color shifted = strip.getPixelColor(0);
        TEST_ASSERT_LESS_THAN(Support::Color::green(kBase), Support::Color::green(shifted)); // towards pure blue
        assertAll(strip, shifted);
    }
}

void test_background_stays_one_colour_in_the_long_run() {
    Params p;
    p.hue_step = 5.0f;
    p.probability = 0.3f; // more hue changes than slots
    Ripple show = make(p);
    MockStrip strip(300);
    std::size_t most = 0;
    for (int i = 0; i < 20000; i++) {
        run(show, strip, 1);
        most = std::max(most, show.hueFrontCount());
        TEST_ASSERT_TRUE(show.hueFrontCount() <= Ripple::kMaxHueFronts);
        // Only changes still under way can make two pixels differ.
        const float limit = 5.0f * static_cast<float>(show.hueFrontCount()) + 0.01f;
        TEST_ASSERT_TRUE(std::fabs(show.hueOffset(0) - show.hueOffset(150)) <= limit);
    }
    TEST_ASSERT_TRUE(most > 16);
}

void test_hue_step_travels_with_the_wave() {
    Params p;
    p.hue_step = 20.0f;
    Ripple show = make(p);
    MockStrip strip(201);
    run(show, strip, 1);
    show.drop(100.0f, 1.0f);
    run(show, strip, 80); // front at 40, train covers distances 16..40
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 20.0f, show.hueOffset(110));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 10.0f, show.hueOffset(128)); // halfway through the train
    TEST_ASSERT_EQUAL_FLOAT(0.0f, show.hueOffset(141));
}

void test_hue_steps_add_up_and_wrap() {
    Params p;
    p.hue_step = 50.0f;
    p.intensity = 0.0f; // show the local base colour only
    Ripple show = make(p);
    MockStrip strip(101);
    run(show, strip, 1);
    show.drop(50.0f, 1.0f);
    show.drop(50.0f, 1.0f);
    run(show, strip, 160);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, show.hueOffset(50));
    for (int i = 0; i < 6; i++) {
        show.drop(50.0f, 1.0f);
        run(show, strip, 160);
    }
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 40.0f, show.hueOffset(100)); // 400 degrees
}

void test_hue_step_keeps_the_extreme_channels() {
    Params p;
    p.probability = 0.3f;
    p.intensity = 0.0f;
    p.hue_step = -7.0f;
    Ripple show = make(p);
    MockStrip strip(120);
    for (int frame = 0; frame < 5000; frame++) {
        run(show, strip, 1);
        for (Strip::PixelIndex i = 0; i < strip.length(); i++) {
            TEST_ASSERT_EQUAL(120, maxChannel(strip.getPixelColor(i)));
            TEST_ASSERT_EQUAL(10, minChannel(strip.getPixelColor(i)));
        }
    }
}

void test_hue_rotation_reaches_every_sector() {
    const struct {
        float step;
        Strip::Color expected;
    } cases[] = {{60.0f, 0x646400},  {120.0f, 0x006400},  {180.0f, 0x006464},
                 {-60.0f, 0x640064}, {-120.0f, 0x000064}, {-180.0f, 0x006464}};
    for (const auto& c : cases) {
        Params p;
        p.base = 0x640000;
        p.intensity = 0.0f;
        p.hue_step = c.step;
        Ripple show = make(p);
        MockStrip strip(21);
        run(show, strip, 1);
        show.drop(10.0f, 1.0f);
        run(show, strip, 160);
        TEST_ASSERT_EQUAL_HEX32(c.expected, strip.getPixelColor(10));
    }
}

void test_zero_hue_step_returns_to_the_base_colour() {
    Params p;
    p.probability = 1.0f;
    Ripple show = make(p);
    MockStrip strip(100);
    run(show, strip, 2000);
    for (std::size_t i = 0; i < 100; i++) {
        TEST_ASSERT_EQUAL_FLOAT(0.0f, show.hueOffset(i));
    }
}

void test_hue_range_swings_around_the_base_colour() {
    // Resting hue after each of the first four waves.
    const float up[] = {15.0f, 10.0f, -5.0f, -20.0f};
    for (const float sign : {1.0f, -1.0f}) {
        Params p;
        p.hue_step = sign * 15.0f;
        p.hue_range = 20.0f;
        Ripple show = make(p);
        MockStrip strip(51);
        run(show, strip, 1);
        for (int round = 0; round < 3; round++) {
            for (std::size_t k = 0; k < 8; k++) {
                // 15 degrees per wave, 80 degrees per swing
                const float turned = 15.0f * static_cast<float>(round * 8 + k + 1);
                const float phase = std::fmod(turned + 20.0f, 80.0f);
                const float expected = phase < 40.0f ? phase - 20.0f : 60.0f - phase;
                if (round == 0 && k < 4) {
                    TEST_ASSERT_EQUAL_FLOAT(up[k], expected);
                }
                show.drop(25.0f, 1.0f);
                run(show, strip, 160);
                TEST_ASSERT_FLOAT_WITHIN(0.01f, sign * expected, show.hueOffset(0));
                TEST_ASSERT_EQUAL_FLOAT(show.hueOffset(0), show.hueOffset(50));
            }
        }
    }
}

void test_hue_range_is_never_exceeded() {
    for (const float step : {5.0f, -7.0f, 180.0f}) {
        Params p;
        p.probability = 0.1f;
        p.hue_step = step;
        p.hue_range = 30.0f;
        Ripple show = make(p);
        MockStrip strip(150);
        float lowest = 0.0f;
        float highest = 0.0f;
        for (int frame = 0; frame < 5000; frame++) {
            run(show, strip, 1);
            for (std::size_t i = 0; i < 150; i++) {
                lowest = std::min(lowest, show.hueOffset(i));
                highest = std::max(highest, show.hueOffset(i));
            }
        }
        TEST_ASSERT_TRUE(lowest >= -30.001f && lowest < -20.0f);
        TEST_ASSERT_TRUE(highest <= 30.001f && highest > 20.0f);
    }
}

void test_zero_hue_range_keeps_the_base_colour() {
    Params p;
    p.probability = 0.1f;
    p.intensity = 0.0f;
    p.hue_step = 5.0f;
    p.hue_range = 0.0f;
    Ripple show = make(p);
    MockStrip strip(100);
    for (int frame = 0; frame < 2000; frame++) {
        run(show, strip, 1);
        assertAll(strip, kBase);
    }
}

// --- colour modes -----------------------------------------------------------

namespace {
    // Colours of the leading crest and first trough of a single full ripple.
    struct Extremes {
        Strip::Color crest;
        Strip::Color trough;
    };

    Extremes extremes(Strip::Color base, RippleMode mode, float hue_step = 0.0f) {
        Params p;
        p.base = base;
        p.mode = mode;
        p.intensity = 1.0f;
        p.hue_step = hue_step;
        Ripple show = make(p);
        MockStrip strip(201);
        run(show, strip, 1);
        show.drop(100.0f, 1.0f);
        run(show, strip, 40); // front at 20
        return {strip.getPixelColor(117), strip.getPixelColor(111)};
    }
} // namespace

void test_brightness_mode_keeps_the_hue() {
    const auto [crest, trough] = extremes(kBase, RippleMode::Brightness);
    TEST_ASSERT_GREATER_THAN(120, Support::Color::blue(crest));
    TEST_ASSERT_LESS_THAN(120, Support::Color::blue(trough));
    for (const Strip::Color c : {crest, trough}) {
        const float scale = static_cast<float>(Support::Color::blue(c)) / 120.0f;
        TEST_ASSERT_FLOAT_WITHIN(1.0f, 10.0f * scale, Support::Color::red(c));
        TEST_ASSERT_FLOAT_WITHIN(1.0f, 50.0f * scale, Support::Color::green(c));
    }
}

void test_brightness_mode_with_full_brightness_base() {
    const auto [crest, trough] = extremes(0xFF8000, RippleMode::Brightness);
    TEST_ASSERT_EQUAL_HEX32(0xFF8000, crest);
    TEST_ASSERT_LESS_THAN(255, maxChannel(trough));
}

void test_brightness_mode_works_on_grey() {
    const auto [crest, trough] = extremes(0x646464, RippleMode::Brightness);
    TEST_ASSERT_GREATER_THAN(100, minChannel(crest));
    TEST_ASSERT_LESS_THAN(100, maxChannel(trough));
    TEST_ASSERT_EQUAL(minChannel(crest), maxChannel(crest));
}

void test_chroma_mode_varies_saturation_only() {
    const auto [crest, trough] = extremes(kBase, RippleMode::Chroma);
    TEST_ASSERT_EQUAL(120, Support::Color::blue(crest));
    TEST_ASSERT_EQUAL(120, Support::Color::blue(trough));
    TEST_ASSERT_GREATER_THAN(10, Support::Color::red(crest));
    TEST_ASSERT_GREATER_THAN(50, Support::Color::green(crest));
    TEST_ASSERT_LESS_THAN(10, Support::Color::red(trough));
    TEST_ASSERT_LESS_THAN(50, Support::Color::green(trough));
}

void test_colourless_bases() {
    for (const Strip::Color base : {0x000000u, 0x646464u, 0xFFFFFFu}) {
        const auto [crest, trough] = extremes(base, RippleMode::Chroma, 90.0f);
        TEST_ASSERT_EQUAL_HEX32(base, crest);
        TEST_ASSERT_EQUAL_HEX32(base, trough);
    }
    const auto [crest, trough] = extremes(0x000000, RippleMode::Brightness, 90.0f);
    TEST_ASSERT_EQUAL_HEX32(0x000000, crest);
    TEST_ASSERT_EQUAL_HEX32(0x000000, trough);
}

int runUnityTests() {
    UNITY_BEGIN();

    RUN_TEST(test_rests_at_base_colour_without_drops);
    RUN_TEST(test_ripple_spreads_symmetrically);
    RUN_TEST(test_water_is_calm_ahead_of_and_behind_the_wave);
    RUN_TEST(test_ripple_decays_steadily_and_ends_at_reach);
    RUN_TEST(test_waves_do_not_reflect_at_the_ends);
    RUN_TEST(test_very_short_strips);

    RUN_TEST(test_certain_drops_fill_up_to_the_limit);
    RUN_TEST(test_random_drops_stay_in_range);
    RUN_TEST(test_crests_reinforce);
    RUN_TEST(test_crest_and_trough_cancel);
    RUN_TEST(test_large_sums_are_limited_to_full_crest_and_trough);
    RUN_TEST(test_length_change_starts_over);

    RUN_TEST(test_hue_step_is_the_same_everywhere);
    RUN_TEST(test_background_stays_one_colour_in_the_long_run);
    RUN_TEST(test_hue_step_travels_with_the_wave);
    RUN_TEST(test_hue_steps_add_up_and_wrap);
    RUN_TEST(test_hue_step_keeps_the_extreme_channels);
    RUN_TEST(test_hue_rotation_reaches_every_sector);
    RUN_TEST(test_zero_hue_step_returns_to_the_base_colour);
    RUN_TEST(test_hue_range_swings_around_the_base_colour);
    RUN_TEST(test_hue_range_is_never_exceeded);
    RUN_TEST(test_zero_hue_range_keeps_the_base_colour);

    RUN_TEST(test_brightness_mode_keeps_the_hue);
    RUN_TEST(test_brightness_mode_with_full_brightness_base);
    RUN_TEST(test_brightness_mode_works_on_grey);
    RUN_TEST(test_chroma_mode_varies_saturation_only);
    RUN_TEST(test_colourless_bases);

    return UNITY_END();
}

int main() {
    return runUnityTests();
}
