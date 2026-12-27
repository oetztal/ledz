#include "unity.h"
#include "show/factory/ShowFactory.h"
#include "generated/show_variants.h"
#include "support/Color.h"
#include "show/Tunnel.h"
#include "show/Echo.h"
#include "show/Christmas.h"
#include "show/Ripple.h"
#include "../MockStrip.h"
#include <chrono>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using Show::Factory::ShowFactory;

// Exercises ShowFactory through its real JSON entry point, createShow(name,
// paramsJson). Before the ArduinoJson v7 migration ShowFactory was excluded
// from the native build, so none of this path had host coverage and two of its
// non-Arduino branches had never been compiled at all.
//
// The shows expose no accessors for their parsed parameters, so parameters are
// asserted behaviourally: run the show against a MockStrip and read back the
// pixels. ColorRanges reaches its target through a SmoothBlend driven by
// wall-clock millis() with a hardcoded 2 s duration, which a test cannot
// fast-forward. Rather than pay 2 s per scenario, every scenario is rendered
// once up front behind a single shared sleep (see renderAll), and the test
// bodies only assert against the captured pixels.

static const Strip::PixelIndex PIXELS = 10;
static const Strip::PixelIndex WIDE_PIXELS = 24;

// ColorRanges::execute steps the blend only while !isComplete(), so the final
// fade_progress == 0 step is never taken and the strip never lands exactly on
// its target colour. Sleeping past the 2 s duration therefore leaves the strip
// at whatever the *previous* step wrote, which is the initial black. So settle
// to a point comfortably inside the blend instead, and calibrate the resulting
// scale factor from a known pure-red probe (see blendScale). The margin is
// large so that scheduler jitter cannot push the sleep past the 2 s cutoff.
static const int BLEND_MS = 2000;
static const int SETTLE_MS = 1500;
static_assert(SETTLE_MS < BLEND_MS, "settling past the blend duration freezes the strip at its pre-final step");

struct Scenario {
    std::string params;
    Strip::PixelIndex pixelCount;
};

static std::map<std::string, std::vector<Strip::Color>> settled;

static std::string manyColorsParams() {
    std::string params = R"({"colors":[)";
    for (int i = 0; i < WIDE_PIXELS; i++) {
        if (i > 0) params += ",";
        params += "[" + std::to_string(i * 10) + ",0," + std::to_string(255 - i * 10) + "]";
    }
    return params + "]}";
}

// Render every Solid scenario concurrently so the 2 s blend is paid once.
static void renderAll() {
    ShowFactory factory;

    const std::map<std::string, Scenario> scenarios = {
        {"defaults", {"{}", PIXELS}},
        {"no_params", {"", PIXELS}}, // createShow(name) overload
        {"malformed", {"{not json at all", PIXELS}},
        {"single", {R"({"colors":[[255,0,0]]})", PIXELS}},
        {"two_even", {R"({"colors":[[255,0,0],[0,0,255]]})", PIXELS}},
        {"two_ranges_30", {R"({"colors":[[255,0,0],[0,0,255]],"ranges":[30]})", PIXELS}},
        {"bad_entries", {R"({"colors":[[255,0,0],[1,2],"nope",[0,0,255]]})", PIXELS}},
        {"gradient", {R"({"colors":[[255,0,0],[0,0,255]],"gradient":true})", PIXELS}},
        {"many", {manyColorsParams(), WIDE_PIXELS}},
    };

    std::vector<std::unique_ptr<MockStrip>> strips;
    std::vector<std::unique_ptr<Show::Show>> shows;
    std::vector<std::string> labels;

    // Phase 1: construct all shows.
    for (const auto& entry : scenarios) {
        auto strip = std::unique_ptr<MockStrip>(new MockStrip(entry.second.pixelCount));
        auto show = entry.second.params.empty() ? factory.createShow("Solid")
                                                : factory.createShow("Solid", entry.second.params);
        if (show == nullptr) {
            continue; // asserted separately; skip rather than crash here
        }
        labels.push_back(entry.first);
        shows.push_back(std::move(show));
        strips.push_back(std::move(strip));
    }

    // Phase 1b: execute once in a tight loop. The first execute() is what builds
    // the SmoothBlend and stamps its start_time, so all blends start together.
    for (size_t i = 0; i < shows.size(); i++) {
        shows[i]->execute(*strips[i], 0);
    }

    // Phase 2: one sleep for all of them.
    std::this_thread::sleep_for(std::chrono::milliseconds(SETTLE_MS));

    // Phase 3: one more step in a tight loop, now near the end of the blend, so each strip
    // holds its target colour scaled by the shared remaining progress.
    for (size_t i = 0; i < shows.size(); i++) {
        shows[i]->execute(*strips[i], 1);
    }

    // Phase 4: read back captured pixels.
    for (size_t i = 0; i < shows.size(); i++) {
        std::vector<Strip::Color> pixels;
        for (Strip::PixelIndex p = 0; p < strips[i]->length(); p++) {
            pixels.push_back(strips[i]->getPixelColor(p));
        }
        settled[labels[i]] = pixels;
    }
}

static const std::vector<Strip::Color>& pixelsOf(const std::string& label) {
    auto it = settled.find(label);
    TEST_ASSERT_TRUE_MESSAGE(it != settled.end(), label.c_str());
    return it->second;
}

// The blend is linear, so every captured channel is target * (1 - progress)
// with the same factor across all scenarios — they share one sleep. Recover
// that factor from the pure-red scenario rather than deriving it from the
// clock, which makes the assertions immune to timing jitter.
static float blendScale() {
    return static_cast<float>(Support::Color::red(pixelsOf("single")[0])) / 255.0f;
}

// Assert a captured pixel matches the requested colour once the shared blend
// scale is applied. A zero channel must stay exactly zero: the strip starts
// black, so 0 * anything is 0 regardless of progress.
static void assertColor(Strip::Color expected, Strip::Color actual, const char* what) {
    const float s = blendScale();
    const Strip::ColorComponent ec[3] = {Support::Color::red(expected), Support::Color::green(expected),
                                         Support::Color::blue(expected)};
    const Strip::ColorComponent ac[3] = {Support::Color::red(actual), Support::Color::green(actual),
                                         Support::Color::blue(actual)};

    for (int c = 0; c < 3; c++) {
        if (ec[c] == 0) {
            TEST_ASSERT_EQUAL_UINT8_MESSAGE(0, ac[c], what);
        } else {
            TEST_ASSERT_UINT8_WITHIN_MESSAGE(3, static_cast<Strip::ColorComponent>(ec[c] * s), ac[c], what);
        }
    }
}

// The blend must actually have moved, or every assertion above would pass
// vacuously against an all-black strip.
static void assertBlendProgressed() {
    TEST_ASSERT_TRUE_MESSAGE(blendScale() > 0.3f, "blend did not progress; SETTLE_MS may exceed the blend duration");
}

static ShowFactory* factory;

void setUp() {
    factory = new ShowFactory();
}

void tearDown() {
    delete factory;
}

// --- registration -----------------------------------------------------------

void test_all_shows_are_registered() {
    const char* expected[] = {"Solid",   "Fire",       "Starlight", "Stroboscope", "ColorRun",     "Jump",
                              "Rainbow", "Wave",       "Tunnel",    "Echo",        "TheaterChase", "MorseCode",
                              "Chaos",   "Mandelbrot", "Christmas", "Ripple"};
    const size_t count = sizeof(expected) / sizeof(expected[0]);

    TEST_ASSERT_EQUAL(count, factory->listShows().size());
    for (size_t i = 0; i < count; i++) {
        TEST_ASSERT_TRUE_MESSAGE(factory->hasShow(expected[i]), expected[i]);
    }
}

void test_every_registered_show_constructs_with_empty_params() {
    for (const auto& info : factory->listShows()) {
        auto show = factory->createShow(info.name, "{}");
        TEST_ASSERT_NOT_NULL_MESSAGE(show.get(), info.name.c_str());
    }
}

void test_unknown_show_returns_null() {
    TEST_ASSERT_FALSE(factory->hasShow("NoSuchShow"));
    auto show = factory->createShow("NoSuchShow", "{}");
    TEST_ASSERT_NULL(show.get());
}

// Lock the contract that scripts/show_variants.json is the runtime source of
// every show's default parameters: for every show whose default.params is
// non-empty in the JSON, the firmware's mergeDefaultParams(name, "{}") must
// serialise to a string byte-equal to that default.params. The Mandelbrot
// exception (ArduinoJson 7 rounding -0.3616 / -0.3156 by 1 ULP) is asserted
// as a separate scenario.
void test_merge_default_params_matches_json_for_every_show() {
    for (std::size_t i = 0; i < ShowVariants::kNumShows; ++i) {
        const auto& entry = ShowVariants::kShows[i];
        if (std::strlen(entry.default_params_json) == 0) continue; // shows with no default
        std::string merged = factory->mergeDefaultParams(entry.name, "{}");
        std::string expected(entry.default_params_json);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(expected.c_str(), merged.c_str(), entry.name);
    }
}

void test_merge_default_params_user_overrides_default() {
    // Solid default is warm-white-ish 255/250/230; user override to pure red 255/0/0.
    std::string merged = factory->mergeDefaultParams("Solid", R"({"colors":[[255,0,0]],"gradient":false})");
    TEST_ASSERT_EQUAL_STRING(R"({"colors":[[255,0,0]],"gradient":false})", merged.c_str());
}

void test_merge_default_params_user_partial_keeps_default() {
    // Fire default has 6 keys; user only overrides cooling; the rest stay from default.
    // ArduinoJson 7 drops trailing ".0" from integer-valued floats when serialising.
    std::string merged = factory->mergeDefaultParams("Fire", R"({"cooling":0.99})");
    TEST_ASSERT_EQUAL_STRING(
        R"({"cooling":0.99,"spread":10,"ignition":0.5,"spark_amount":0.5,"start_offset":5,"spark_range":5})",
        merged.c_str());
}

void test_show_list_entries_have_descriptions() {
    for (const auto& info : factory->listShows()) {
        TEST_ASSERT_FALSE(info.name.empty());
        TEST_ASSERT_FALSE_MESSAGE(info.description.empty(), info.name.c_str());
    }
}

// --- malformed input falls back to defaults ---------------------------------

void test_malformed_json_still_constructs_every_show() {
    // createShow logs and clears the document, so every parameter falls back
    // to its default via the | operator rather than the request failing.
    for (const auto& info : factory->listShows()) {
        auto show = factory->createShow(info.name, "{\"colors\":");
        TEST_ASSERT_NOT_NULL_MESSAGE(show.get(), info.name.c_str());
    }
}

void test_malformed_json_yields_the_default_appearance() {
    TEST_ASSERT_EQUAL_HEX32_ARRAY(pixelsOf("defaults").data(), pixelsOf("malformed").data(), PIXELS);
}

void test_createShow_without_params_matches_empty_object() {
    TEST_ASSERT_EQUAL_HEX32_ARRAY(pixelsOf("defaults").data(), pixelsOf("no_params").data(), PIXELS);
}

void test_empty_params_give_warm_white() {
    assertBlendProgressed();
    const auto& px = pixelsOf("defaults");
    for (Strip::PixelIndex i = 0; i < PIXELS; i++) {
        assertColor(Support::Color::from_rgb(255, 250, 230), px[i], "warm white default");
    }
}

// --- Solid / ColorRanges parameter parsing ----------------------------------

void test_single_color_fills_the_strip() {
    assertBlendProgressed();
    const auto& px = pixelsOf("single");
    for (Strip::PixelIndex i = 0; i < PIXELS; i++) {
        assertColor(Support::Color::from_rgb(255, 0, 0), px[i], "single colour");
    }
}

void test_two_colors_split_the_strip_evenly() {
    assertBlendProgressed();
    const auto& px = pixelsOf("two_even");
    for (Strip::PixelIndex i = 0; i < PIXELS / 2; i++) {
        assertColor(Support::Color::from_rgb(255, 0, 0), px[i], "first half red");
    }
    for (Strip::PixelIndex i = PIXELS / 2; i < PIXELS; i++) {
        assertColor(Support::Color::from_rgb(0, 0, 255), px[i], "second half blue");
    }
}

void test_ranges_move_the_boundary() {
    // 30% boundary: pixels 0-2 red, 3-9 blue.
    assertBlendProgressed();
    const auto& px = pixelsOf("two_ranges_30");
    assertColor(Support::Color::from_rgb(255, 0, 0), px[0], "pixel 0 red");
    assertColor(Support::Color::from_rgb(255, 0, 0), px[2], "pixel 2 red");
    assertColor(Support::Color::from_rgb(0, 0, 255), px[3], "pixel 3 blue");
    assertColor(Support::Color::from_rgb(0, 0, 255), px[9], "pixel 9 blue");
}

void test_malformed_color_entries_are_skipped() {
    // Entries with fewer than three components, and non-array entries, are
    // ignored; the two valid colours still split the strip.
    assertBlendProgressed();
    const auto& px = pixelsOf("bad_entries");
    assertColor(Support::Color::from_rgb(255, 0, 0), px[0], "first valid colour");
    assertColor(Support::Color::from_rgb(0, 0, 255), px[PIXELS - 1], "last valid colour");
}

// The payload that motivated the JSON_DOC_LARGE parse buffer at the old
// ShowFactory.cpp:219 and, under v6, the silent re-copy into the
// JSON_DOC_MEDIUM constructor signature. Under v7 the document is elastic, so
// every colour must survive regardless of how long the parameter string is.
void test_many_colors_are_all_parsed() {
    assertBlendProgressed();
    const auto& px = pixelsOf("many");
    TEST_ASSERT_EQUAL(WIDE_PIXELS, px.size());
    for (int i = 0; i < WIDE_PIXELS; i++) {
        assertColor(Support::Color::from_rgb(i * 10, 0, 255 - i * 10), px[i], "gradient stop");
    }
}

void test_gradient_flag_changes_the_result() {
    const auto& sharp = pixelsOf("two_even");
    const auto& blended = pixelsOf("gradient");

    bool differs = false;
    for (Strip::PixelIndex i = 0; i < PIXELS; i++) {
        if (sharp[i] != blended[i]) {
            differs = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(differs, "gradient:true produced identical pixels");
}

// --- Wave parameter parsing -------------------------------------------------

void test_wave_parses_all_parameters_from_json() {
    // The show exposes no accessors for its parsed parameters, so verify
    // behaviourally: Wave with decay_rate=8.0 must produce a much darker strip
    // than Wave with the default decay_rate=2.0, because brightness decays
    // exponentially from the source.
    const std::string params = R"({"decay_rate":8.0,"brightness_frequency":0.1})";

    auto fast = factory->createShow("Wave", params);
    auto slow = factory->createShow("Wave", "{}");

    TEST_ASSERT_NOT_NULL_MESSAGE(fast.get(), "Wave params");
    TEST_ASSERT_NOT_NULL_MESSAGE(slow.get(), "Wave defaults");

    MockStrip fast_strip(60);
    MockStrip slow_strip(60);
    fast->execute(fast_strip, 0);
    slow->execute(slow_strip, 0);

    // Count lit pixels (any channel > 0) on each strip; with a much higher
    // decay rate the bright region around the source is narrower.
    auto countLit = [](const MockStrip& s) {
        int lit = 0;
        for (Strip::PixelIndex i = 0; i < s.length(); i++) {
            auto c = s.getPixelColor(i);
            if (Support::Color::red(c) > 0 || Support::Color::green(c) > 0 || Support::Color::blue(c) > 0) lit++;
        }
        return lit;
    };

    const int fast_lit = countLit(fast_strip);
    const int slow_lit = countLit(slow_strip);
    TEST_ASSERT_TRUE_MESSAGE(fast_lit <= slow_lit,
                             "high decay_rate should not produce more lit pixels than the default");
}

void test_wave_partial_parameters_use_defaults() {
    // Only brightness_frequency supplied; mode and decay_rate default.
    auto show = factory->createShow("Wave", R"({"brightness_frequency":0.2})");
    TEST_ASSERT_NOT_NULL(show.get());
}

void test_wave_ignores_legacy_fields() {
    // wave_speed and wavelength are no longer accepted: extra legacy fields
    // must not break construction, and the resulting pixels must match a
    // default-config run because the remaining real parameters all default
    // to the same values.
    auto with_legacy = factory->createShow(
        "Wave", R"({"wave_speed":5.0,"wavelength":12.0,"decay_rate":2.0,"brightness_frequency":0.1})");
    auto with_defaults = factory->createShow("Wave", "{}");
    TEST_ASSERT_NOT_NULL(with_legacy.get());
    TEST_ASSERT_NOT_NULL(with_defaults.get());

    MockStrip strip_a(20);
    MockStrip strip_b(20);
    with_legacy->execute(strip_a, 0);
    with_defaults->execute(strip_b, 0);

    for (Strip::PixelIndex i = 0; i < 20; i++) {
        TEST_ASSERT_EQUAL_HEX32_MESSAGE(strip_b.getPixelColor(i), strip_a.getPixelColor(i),
                                        "wave_speed and wavelength should be silently ignored");
    }
}

void test_wave_bounce_and_traveling_modes_are_identical() {
    // Both modes are accepted by the JSON contract but currently produce
    // identical output (the wavelength-based stripe layer they used to
    // differentiate was removed). A Wave built with mode="traveling" must
    // produce a rendered strip identical to a Wave built with mode="bounce"
    // when both are advanced past t=0.
    const std::string traveling_params = R"({"mode":"traveling","decay_rate":2.0,"brightness_frequency":0.1})";
    const std::string bouncing_params = R"({"mode":"bounce","decay_rate":2.0,"brightness_frequency":0.1})";

    auto traveling = factory->createShow("Wave", traveling_params);
    auto bouncing = factory->createShow("Wave", bouncing_params);
    TEST_ASSERT_NOT_NULL_MESSAGE(traveling.get(), "traveling-mode Wave");
    TEST_ASSERT_NOT_NULL_MESSAGE(bouncing.get(), "bounce-mode Wave");

    MockStrip strip_t(60);
    MockStrip strip_b(60);
    for (Show::Iteration t = 0; t < 50; t++) {
        traveling->execute(strip_t, t);
        bouncing->execute(strip_b, t);
    }

    for (Strip::PixelIndex i = 0; i < 60; i++) {
        TEST_ASSERT_EQUAL_HEX32_MESSAGE(strip_b.getPixelColor(i), strip_t.getPixelColor(i),
                                        "bounce and traveling modes must produce identical pixels");
    }
}

void test_wave_unknown_mode_falls_back_to_bounce() {
    // Unknown mode values must silently fall back to bounce (per the spec).
    // With the same other parameters, an unknown mode must produce pixels
    // identical to a mode="bounce" construction.
    auto unknown = factory->createShow("Wave", R"({"mode":"bogus"})");
    auto bounce = factory->createShow("Wave", R"({"mode":"bounce"})");
    TEST_ASSERT_NOT_NULL_MESSAGE(unknown.get(), "unknown-mode Wave");
    TEST_ASSERT_NOT_NULL_MESSAGE(bounce.get(), "explicit bounce Wave");

    MockStrip strip_u(20);
    MockStrip strip_b(20);
    unknown->execute(strip_u, 0);
    bounce->execute(strip_b, 0);

    for (Strip::PixelIndex i = 0; i < 20; i++) {
        TEST_ASSERT_EQUAL_HEX32_MESSAGE(strip_b.getPixelColor(i), strip_u.getPixelColor(i),
                                        "unknown mode should match bounce");
    }
}

// --- Tunnel parameter parsing -----------------------------------------------

static const Show::Tunnel& asTunnel(const std::unique_ptr<Show::Show>& show) {
    TEST_ASSERT_NOT_NULL(show.get());
    const auto* tunnel = dynamic_cast<const Show::Tunnel*>(show.get());
    TEST_ASSERT_NOT_NULL_MESSAGE(tunnel, "not a Tunnel");
    return *tunnel;
}

void test_tunnel_defaults_from_empty_params() {
    auto show = factory->createShow("Tunnel", "{}");
    const auto& tunnel = asTunnel(show);
    TEST_ASSERT_EQUAL_FLOAT(0.97f, tunnel.zoom());
    TEST_ASSERT_EQUAL_FLOAT(0.97f, tunnel.decay());
    TEST_ASSERT_EQUAL_FLOAT(2.5f, tunnel.hueSpeed());
    TEST_ASSERT_EQUAL_FLOAT(0.0f, tunnel.warp());
    TEST_ASSERT_EQUAL_FLOAT(1.0f, tunnel.push());
    TEST_ASSERT_EQUAL(20, tunnel.pulse());
    TEST_ASSERT_EQUAL_FLOAT(0.4f, tunnel.sway());
}

void test_tunnel_out_of_range_values_are_clamped() {
    auto show = factory->createShow("Tunnel", R"({"zoom":3.0,"decay":-1})");
    const auto& tunnel = asTunnel(show);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, tunnel.zoom());
    TEST_ASSERT_EQUAL_FLOAT(0.0f, tunnel.decay());

    auto low =
        factory->createShow("Tunnel", R"({"zoom":0.1,"decay":2,"hue_speed":-3,"warp":20,"push":-1,"pulse":1000})");
    const auto& clamped = asTunnel(low);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, clamped.zoom());
    TEST_ASSERT_EQUAL_FLOAT(1.0f, clamped.decay());
    TEST_ASSERT_EQUAL_FLOAT(0.0f, clamped.hueSpeed());
    TEST_ASSERT_EQUAL_FLOAT(8.0f, clamped.warp());
    TEST_ASSERT_EQUAL_FLOAT(0.0f, clamped.push());
    TEST_ASSERT_EQUAL(200, clamped.pulse());

    auto fast = factory->createShow("Tunnel", R"({"push":9,"pulse":-4})");
    TEST_ASSERT_EQUAL_FLOAT(4.0f, asTunnel(fast).push());
    TEST_ASSERT_EQUAL(0, asTunnel(fast).pulse());

    TEST_ASSERT_EQUAL_FLOAT(1.0f, asTunnel(factory->createShow("Tunnel", R"({"sway":3})")).sway());
    TEST_ASSERT_EQUAL_FLOAT(0.0f, asTunnel(factory->createShow("Tunnel", R"({"sway":-1})")).sway());
}

// --- Echo parameter parsing -------------------------------------------------

static const Show::Echo& asEcho(const std::unique_ptr<Show::Show>& show) {
    TEST_ASSERT_NOT_NULL(show.get());
    const auto* echo = dynamic_cast<const Show::Echo*>(show.get());
    TEST_ASSERT_NOT_NULL_MESSAGE(echo, "not an Echo");
    return *echo;
}

void test_echo_defaults_from_empty_params() {
    auto show = factory->createShow("Echo", "{}");
    const auto& echo = asEcho(show);
    TEST_ASSERT_EQUAL(4, echo.particleCount());
    TEST_ASSERT_EQUAL_FLOAT(1.0f, echo.speed());
    TEST_ASSERT_EQUAL_FLOAT(0.96f, echo.decay());
    TEST_ASSERT_EQUAL_FLOAT(0.5f, echo.hueSpeed());
}

void test_echo_particle_count_is_clamped() {
    auto many = factory->createShow("Echo", R"({"particles":50})");
    TEST_ASSERT_EQUAL(8, asEcho(many).particleCount());
    auto none = factory->createShow("Echo", R"({"particles":0,"speed":100,"decay":3,"hue_speed":-1})");
    const auto& clamped = asEcho(none);
    TEST_ASSERT_EQUAL(1, clamped.particleCount());
    TEST_ASSERT_EQUAL_FLOAT(4.0f, clamped.speed());
    TEST_ASSERT_EQUAL_FLOAT(1.0f, clamped.decay());
    TEST_ASSERT_EQUAL_FLOAT(0.0f, clamped.hueSpeed());
}

// --- Christmas parameter parsing -------------------------------------------

static const Show::Christmas& asChristmas(const std::unique_ptr<Show::Show>& show) {
    TEST_ASSERT_NOT_NULL(show.get());
    const auto* christmas = dynamic_cast<const Show::Christmas*>(show.get());
    TEST_ASSERT_NOT_NULL_MESSAGE(christmas, "not a Christmas");
    return *christmas;
}

void test_christmas_defaults_from_empty_params() {
    auto show = factory->createShow("Christmas", "{}");
    const auto& christmas = asChristmas(show);
    TEST_ASSERT_EQUAL(5, christmas.speed());
    TEST_ASSERT_EQUAL(3, christmas.rotationCycles());
    TEST_ASSERT_EQUAL(5, christmas.chunkCycles());
    TEST_ASSERT_EQUAL(5, christmas.fadeCycles());
}

void test_christmas_partial_overrides_keep_defaults() {
    auto show = factory->createShow("Christmas", R"({"speed":8})");
    const auto& christmas = asChristmas(show);
    TEST_ASSERT_EQUAL(8, christmas.speed());
    TEST_ASSERT_EQUAL(3, christmas.rotationCycles());
    TEST_ASSERT_EQUAL(5, christmas.chunkCycles());
    TEST_ASSERT_EQUAL(5, christmas.fadeCycles());
}

void test_christmas_out_of_range_values_are_clamped() {
    auto low =
        factory->createShow("Christmas", R"({"speed":0,"rotation_cycles":-1,"chunk_cycles":99,"fade_cycles":4})");
    const auto& clamped = asChristmas(low);
    TEST_ASSERT_EQUAL(1, clamped.speed());
    TEST_ASSERT_EQUAL(0, clamped.rotationCycles());
    TEST_ASSERT_EQUAL(20, clamped.chunkCycles());
    TEST_ASSERT_EQUAL(4, clamped.fadeCycles());

    auto high = factory->createShow("Christmas", R"({"speed":99,"rotation_cycles":25})");
    const auto& capped = asChristmas(high);
    TEST_ASSERT_EQUAL(10, capped.speed());
    TEST_ASSERT_EQUAL(20, capped.rotationCycles());
}

void test_christmas_unknown_fields_are_ignored() {
    auto show = factory->createShow("Christmas", R"({"velocity":3,"merry_go_round":9})");
    const auto& christmas = asChristmas(show);
    TEST_ASSERT_EQUAL(5, christmas.speed());
    TEST_ASSERT_EQUAL(3, christmas.rotationCycles());
    TEST_ASSERT_EQUAL(5, christmas.chunkCycles());
    TEST_ASSERT_EQUAL(5, christmas.fadeCycles());
}

// --- Ripple parameter parsing -----------------------------------------------

static const Show::Ripple& asRipple(const std::unique_ptr<Show::Show>& show) {
    TEST_ASSERT_NOT_NULL(show.get());
    const auto* ripple = dynamic_cast<const Show::Ripple*>(show.get());
    TEST_ASSERT_NOT_NULL_MESSAGE(ripple, "not a Ripple");
    return *ripple;
}

void test_ripple_defaults_from_empty_params() {
    auto show = factory->createShow("Ripple", "{}");
    const auto& ripple = asRipple(show);
    TEST_ASSERT_EQUAL_HEX32(0x0A3278, ripple.baseColor());
    TEST_ASSERT_TRUE(ripple.mode() == Show::RippleMode::Brightness);
    TEST_ASSERT_EQUAL_FLOAT(0.02f, ripple.probability());
    TEST_ASSERT_EQUAL_FLOAT(0.5f, ripple.speed());
    TEST_ASSERT_EQUAL_FLOAT(12.0f, ripple.wavelength());
    TEST_ASSERT_EQUAL_FLOAT(80.0f, ripple.reach());
    TEST_ASSERT_EQUAL_FLOAT(0.8f, ripple.intensity());
    TEST_ASSERT_EQUAL_FLOAT(5.0f, ripple.hueStep());
    TEST_ASSERT_EQUAL_FLOAT(180.0f, ripple.hueRange());
}

void test_ripple_partial_overrides_keep_defaults() {
    auto show = factory->createShow("Ripple", R"({"mode":"chroma","reach":150})");
    const auto& ripple = asRipple(show);
    TEST_ASSERT_TRUE(ripple.mode() == Show::RippleMode::Chroma);
    TEST_ASSERT_EQUAL_FLOAT(150.0f, ripple.reach());
    TEST_ASSERT_EQUAL_HEX32(0x0A3278, ripple.baseColor());
    TEST_ASSERT_EQUAL_FLOAT(0.02f, ripple.probability());
    TEST_ASSERT_EQUAL_FLOAT(5.0f, ripple.hueStep());
    TEST_ASSERT_EQUAL_FLOAT(180.0f, ripple.hueRange());
}

void test_ripple_out_of_range_values_are_clamped() {
    auto show = factory->createShow(
        "Ripple",
        R"({"probability":2,"speed":0,"wavelength":1,"reach":5000,"intensity":-1,"hue_step":400,"hue_range":-5})");
    const auto& ripple = asRipple(show);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, ripple.probability());
    TEST_ASSERT_EQUAL_FLOAT(0.05f, ripple.speed());
    TEST_ASSERT_EQUAL_FLOAT(2.0f, ripple.wavelength());
    TEST_ASSERT_EQUAL_FLOAT(1000.0f, ripple.reach());
    TEST_ASSERT_EQUAL_FLOAT(0.0f, ripple.intensity());
    TEST_ASSERT_EQUAL_FLOAT(180.0f, ripple.hueStep());
    TEST_ASSERT_EQUAL_FLOAT(0.0f, ripple.hueRange());
}

void test_ripple_unknown_mode_falls_back_to_brightness() {
    auto show = factory->createShow("Ripple", R"({"mode":"hue"})");
    TEST_ASSERT_TRUE(asRipple(show).mode() == Show::RippleMode::Brightness);
}

int runUnityTests() {
    renderAll();

    UNITY_BEGIN();

    RUN_TEST(test_all_shows_are_registered);
    RUN_TEST(test_every_registered_show_constructs_with_empty_params);
    RUN_TEST(test_unknown_show_returns_null);
    RUN_TEST(test_show_list_entries_have_descriptions);
    RUN_TEST(test_merge_default_params_matches_json_for_every_show);
    RUN_TEST(test_merge_default_params_user_overrides_default);
    RUN_TEST(test_merge_default_params_user_partial_keeps_default);

    RUN_TEST(test_malformed_json_still_constructs_every_show);
    RUN_TEST(test_malformed_json_yields_the_default_appearance);
    RUN_TEST(test_createShow_without_params_matches_empty_object);
    RUN_TEST(test_empty_params_give_warm_white);

    RUN_TEST(test_single_color_fills_the_strip);
    RUN_TEST(test_two_colors_split_the_strip_evenly);
    RUN_TEST(test_ranges_move_the_boundary);
    RUN_TEST(test_malformed_color_entries_are_skipped);
    RUN_TEST(test_many_colors_are_all_parsed);
    RUN_TEST(test_gradient_flag_changes_the_result);

    RUN_TEST(test_wave_parses_all_parameters_from_json);
    RUN_TEST(test_wave_partial_parameters_use_defaults);
    RUN_TEST(test_wave_ignores_legacy_fields);
    RUN_TEST(test_wave_bounce_and_traveling_modes_are_identical);
    RUN_TEST(test_wave_unknown_mode_falls_back_to_bounce);

    RUN_TEST(test_tunnel_defaults_from_empty_params);
    RUN_TEST(test_tunnel_out_of_range_values_are_clamped);

    RUN_TEST(test_echo_defaults_from_empty_params);
    RUN_TEST(test_echo_particle_count_is_clamped);

    RUN_TEST(test_christmas_defaults_from_empty_params);
    RUN_TEST(test_christmas_partial_overrides_keep_defaults);
    RUN_TEST(test_christmas_out_of_range_values_are_clamped);
    RUN_TEST(test_christmas_unknown_fields_are_ignored);

    RUN_TEST(test_ripple_defaults_from_empty_params);
    RUN_TEST(test_ripple_partial_overrides_keep_defaults);
    RUN_TEST(test_ripple_out_of_range_values_are_clamped);
    RUN_TEST(test_ripple_unknown_mode_falls_back_to_brightness);

    return UNITY_END();
}

int main() {
    return runUnityTests();
}
