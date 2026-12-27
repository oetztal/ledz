#include "ShowFactory.h"
#include "generated/show_variants.h"
#include "Log.h"
#include "show/Rainbow.h"
#include "show/ColorRanges.h"
#include "show/ColorRun.h"
#include "show/Mandelbrot.h"
#include "show/Chaos.h"
#include "show/Jump.h"
#include "show/Starlight.h"
#include "show/Wave.h"
#include "show/Tunnel.h"
#include "show/Echo.h"
#include "show/Ripple.h"
#include "show/MorseCode.h"
#include "show/TheaterChase.h"
#include "show/Stroboscope.h"
#include "show/Fire.h"
#include "show/Christmas.h"
#include "ColorRangesFactory.h"

static const char* const TAG = "show";

namespace Show::Factory {

    ShowFactory::ShowFactory() {
        // Register all available shows (in display order)
        // Each lambda receives a JsonDocument and uses defaults via | operator

        registerShow("Solid",
                     "Static light: one color, or the strip split into sections with optional gradient blending "
                     "(flags, patterns)",
                     ColorRangesFactory::createSolid);

        registerShow("Fire", "Flickering flames rising from one end, fed by random sparks and cooling into embers",
                     [](const JsonDocument& doc) {
                         float cooling = doc["cooling"] | 0.1f;
                         float spread = doc["spread"] | 10.0f;
                         float ignition = doc["ignition"] | 0.5f;
                         float spark_amount = doc["spark_amount"] | 0.5f;
                         int start_offset = doc["start_offset"] | 5;
                         int spark_range = doc["spark_range"] | 5;
                         ESP_LOGI(TAG,
                                  "Creating Fire cooling=%.2f, spread=%.2f, ignition=%.2f, spark_amount=%.2f, "
                                  "start_offset=%d, spark_range=%d",
                                  cooling, spread, ignition, spark_amount, start_offset, spark_range);
                         return std::make_unique<Fire>(cooling, spread, ignition, spark_amount,
                                                       std::vector<float>{1.0f}, start_offset, spark_range);
                     });

        registerShow("Starlight", "Single pixels light up at random and slowly fade away, like stars in a night sky",
                     [](const JsonDocument& doc) {
                         float probability = doc["probability"] | 0.1f;
                         unsigned long length_ms = doc["length"] | 5000;
                         unsigned long fade_ms = doc["fade"] | 1000;
                         auto r = static_cast<uint8_t>(doc["r"] | 255);
                         auto g = static_cast<uint8_t>(doc["g"] | 180);
                         auto b = static_cast<uint8_t>(doc["b"] | 50);
                         ESP_LOGI(TAG, "Creating Starlight probability=%.2f, length=%lums, fade=%lums, RGB(%d,%d,%d)",
                                  probability, length_ms, fade_ms, r, g, b);
                         return std::make_unique<Starlight>(probability, length_ms, fade_ms, r, g, b);
                     });

        registerShow("Stroboscope", "Hard on/off flashes of a single color at an adjustable rhythm",
                     [](const JsonDocument& doc) {
                         auto r = static_cast<uint8_t>(doc["r"] | 255);
                         auto g = static_cast<uint8_t>(doc["g"] | 255);
                         auto b = static_cast<uint8_t>(doc["b"] | 255);
                         unsigned int on_cycles = doc["on_cycles"] | 1;
                         unsigned int off_cycles = doc["off_cycles"] | 10;
                         ESP_LOGI(TAG, "Creating Stroboscope RGB(%d,%d,%d), on=%u, off=%u", r, g, b, on_cycles,
                                  off_cycles);
                         return std::make_unique<Stroboscope>(r, g, b, on_cycles, off_cycles);
                     });

        registerShow("ColorRun", "Colored dots appear at random and race along the strip at their own speed",
                     [](const JsonDocument&) {
                         // ColorRun has no parameters yet
                         return std::make_unique<ColorRun>();
                     });

        registerShow(
            "Jump",
            "Several balls bounce along the strip at different heights and speeds, swapping colors at each bounce",
            [](const JsonDocument&) {
                // Jump has no parameters yet
                return std::make_unique<Jump>();
            });

        registerShow("Rainbow", "The full color spectrum drifting smoothly along the strip",
                     [](const JsonDocument& doc) {
                         float time_step = doc["time_step"] | 1.0f;
                         float pixel_step = doc["pixel_step"] | 1.0f;
                         ESP_LOGI(TAG, "Creating Rainbow time_step=%.2f, pixel_step=%.2f", time_step, pixel_step);
                         return std::make_unique<Rainbow>(time_step, pixel_step);
                     });

        registerShow("Wave",
                     "Cosine-bouncing rainbow source with exponential brightness decay; mode is accepted for future "
                     "expansion but currently produces identical output in both values",
                     [](const JsonDocument& doc) {
                         // wave_speed and wavelength are no longer used; if present in JSON they
                         // are silently ignored so existing configs keep loading.
                         const char* mode_str = doc["mode"] | "bounce";
                         WaveMode mode = (strcmp(mode_str, "traveling") == 0) ? WaveMode::Traveling : WaveMode::Bounce;
                         float decay_rate = doc["decay_rate"] | 2.0f;
                         float brightness_frequency = doc["brightness_frequency"] | 0.1f;
                         ESP_LOGI(TAG, "Creating Wave mode=%s, decay=%.2f, freq=%.2f", mode_str, decay_rate,
                                  brightness_frequency);
                         return std::make_unique<Wave>(decay_rate, brightness_frequency, mode);
                     });

        registerShow(
            "Tunnel", "Pulsing rings of colour fly outward from the centre of the strip, like flying through a tunnel",
            [](const JsonDocument& doc) {
                float zoom = doc["zoom"] | 0.97f;
                float decay = doc["decay"] | 0.97f;
                float hue_speed = doc["hue_speed"] | 2.5f;
                float warp = doc["warp"] | 0.0f;
                float push = doc["push"] | 1.0f;
                int pulse = doc["pulse"] | 20;
                float sway = doc["sway"] | 0.4f;
                ESP_LOGI(TAG,
                         "Creating Tunnel zoom=%.2f, decay=%.2f, hue_speed=%.2f, warp=%.2f, push=%.2f, pulse=%d, "
                         "sway=%.2f",
                         zoom, decay, hue_speed, warp, push, pulse, sway);
                return std::make_unique<Tunnel>(zoom, decay, hue_speed, warp, push, pulse, sway);
            });

        registerShow("Echo",
                     "Coloured particles bounce between the ends of the strip, each trailing a long fading comet tail",
                     [](const JsonDocument& doc) {
                         int particles = doc["particles"] | 4;
                         float speed = doc["speed"] | 1.0f;
                         float decay = doc["decay"] | 0.96f;
                         float hue_speed = doc["hue_speed"] | 0.5f;
                         ESP_LOGI(TAG, "Creating Echo particles=%d, speed=%.2f, decay=%.2f, hue_speed=%.2f", particles,
                                  speed, decay, hue_speed);
                         return std::make_unique<Echo>(particles, speed, decay, hue_speed);
                     });

        registerShow("Ripple",
                     "Drops fall at random onto calm water: fading waves spread both ways, overlap, and slightly "
                     "recolour the base colour",
                     [](const JsonDocument& doc) {
                         auto r = static_cast<uint8_t>(doc["r"] | 10);
                         auto g = static_cast<uint8_t>(doc["g"] | 50);
                         auto b = static_cast<uint8_t>(doc["b"] | 120);
                         const char* mode_str = doc["mode"] | "brightness";
                         RippleMode mode =
                             (strcmp(mode_str, "chroma") == 0) ? RippleMode::Chroma : RippleMode::Brightness;
                         float probability = doc["probability"] | 0.02f;
                         float speed = doc["speed"] | 0.5f;
                         float wavelength = doc["wavelength"] | 12.0f;
                         float reach = doc["reach"] | 80.0f;
                         float intensity = doc["intensity"] | 0.8f;
                         float hue_step = doc["hue_step"] | 5.0f;
                         ESP_LOGI(TAG,
                                  "Creating Ripple RGB(%d,%d,%d), mode=%s, probability=%.3f, speed=%.2f, "
                                  "wavelength=%.1f, reach=%.1f, intensity=%.2f, hue_step=%.1f",
                                  r, g, b, mode_str, probability, speed, wavelength, reach, intensity, hue_step);
                         return std::make_unique<Ripple>(r, g, b, mode, probability, speed, wavelength, reach,
                                                         intensity, hue_step);
                     });

        registerShow("TheaterChase",
                     "Evenly spaced rainbow dots march along the strip, like lights around a theater marquee",
                     [](const JsonDocument& doc) {
                         unsigned int num_steps_per_cycle = doc["num_steps_per_cycle"] | 21;
                         ESP_LOGI(TAG, "Creating TheaterChase num_steps_per_cycle=%u", num_steps_per_cycle);
                         return std::make_unique<TheaterChase>(num_steps_per_cycle);
                     });

        registerShow("MorseCode",
                     "Your own message spelled out in Morse code, scrolling across the strip as dots and dashes",
                     [](const JsonDocument& doc) {
                         // MorseCode takes a const std::string& and copies, so handing it the
                         // document's own pointer is safe for the duration of the call.
                         // Canonical default "HELLO WORLD" is also declared in scripts/show_variants.json
                         // MorseCode.default.params.message and data/control.html#morseMessage — keep all four in sync.
                         const char* message = doc["message"] | "HELLO WORLD";
                         float speed = doc["speed"] | 0.5f;
                         unsigned int dot_length = doc["dot_length"] | 2;
                         unsigned int dash_length = doc["dash_length"] | 4;
                         unsigned int symbol_space = doc["symbol_space"] | 2;
                         unsigned int letter_space = doc["letter_space"] | 3;
                         unsigned int word_space = doc["word_space"] | 5;
                         ESP_LOGI(TAG, "Creating MorseCode message=\"%s\", speed=%.2f, dot=%u, dash=%u", message, speed,
                                  dot_length, dash_length);
                         return std::make_unique<MorseCode>(message, speed, dot_length, dash_length, symbol_space,
                                                            letter_space, word_space);
                     });

        registerShow("Chaos",
                     "The logistic map drawn live: steady points split again and again until they dissolve into chaos",
                     [](const JsonDocument& doc) {
                         float Rmin = doc["Rmin"] | 2.95f;
                         float Rmax = doc["Rmax"] | 4.0f;
                         float Rdelta = doc["Rdelta"] | 0.0002f;
                         ESP_LOGI(TAG, "Creating Chaos Rmin=%.4f, Rmax=%.4f, Rdelta=%.6f", Rmin, Rmax, Rdelta);
                         return std::make_unique<Chaos>(Rmin, Rmax, Rdelta);
                     });

        registerShow(
            "Mandelbrot", "A slow scan across the Mandelbrot set, one fractal slice at a time, colored by escape time",
            [](const JsonDocument& doc) {
                float Cre0 = doc["Cre0"] | -1.05f;
                float Cim0 = doc["Cim0"] | -0.3616f;
                float Cim1 = doc["Cim1"] | -0.3156f;
                unsigned int scale = doc["scale"] | 5;
                unsigned int max_iterations = doc["max_iterations"] | 50;
                unsigned int color_scale = doc["color_scale"] | 10;
                ESP_LOGI(TAG,
                         "Creating Mandelbrot Cre0=%.4f, Cim0=%.4f, Cim1=%.4f, scale=%u, max_iter=%u, color_scale=%u",
                         Cre0, Cim0, Cim1, scale, max_iterations, color_scale);
                return std::make_unique<Mandelbrot>(Cre0, Cim0, Cim1, scale, max_iterations, color_scale);
            });

        registerShow("Christmas",
                     "Festive red and green candy-cane palette: rotating stripes, alternating block blends, and "
                     "whole-strip fades",
                     [](const JsonDocument& doc) {
                         int speed = doc["speed"] | 5;
                         int rotation_cycles = doc["rotation_cycles"] | 3;
                         int chunk_cycles = doc["chunk_cycles"] | 5;
                         int fade_cycles = doc["fade_cycles"] | 5;
                         ESP_LOGI(TAG,
                                  "Creating Christmas speed=%d, rotation_cycles=%d, chunk_cycles=%d, fade_cycles=%d",
                                  speed, rotation_cycles, chunk_cycles, fade_cycles);
                         return std::make_unique<Christmas>(speed, rotation_cycles, chunk_cycles, fade_cycles);
                     });
    }

    void ShowFactory::registerShow(const std::string& name, const std::string& description,
                                   ShowConstructor&& constructor) {
        showConstructors[name] = std::move(constructor);
        showList.push_back({name, description});
    }

    std::unique_ptr<Show> ShowFactory::createShow(const std::string& name) {
        return createShow(name, "{}"); // Default to empty params
    }

    std::string ShowFactory::mergeDefaultParams(const std::string& name, const std::string& paramsJson) const {
        JsonDocument merged;
        if (const char* defaultJson = ShowVariants::findDefaultParamsJson(name.c_str());
            defaultJson != nullptr && defaultJson[0] != '\0') {
            DeserializationError defaultError = deserializeJson(merged, defaultJson);
            if (defaultError) {
                ESP_LOGW(TAG, "Failed to parse generated default for %s: %s; falling back to user payload",
                         name.c_str(), defaultError.c_str());
                merged.clear();
            }
        }

        JsonDocument user;
        if (DeserializationError error = deserializeJson(user, paramsJson.c_str()); error) {
            ESP_LOGW(TAG, "Failed to parse params for %s: %s; using default parameters", name.c_str(), error.c_str());
        } else {
            // ArduinoJson 7's JsonDocument::set() replaces the destination with
            // the source (not a deep-merge), so manually copy each user key onto
            // the merged doc to get the desired "user overrides, default fills"
            // semantics. Works for flat scalars and one-level arrays.
            for (JsonPairConst kv : user.as<JsonObjectConst>()) {
                merged[kv.key().c_str()] = kv.value();
            }
        }

        std::string out;
        serializeJson(merged, out);
        return out;
    }

    std::unique_ptr<Show> ShowFactory::createShow(const std::string& name, const std::string& paramsJson) {
        // Check if show exists
        auto it = showConstructors.find(name);
        if (it == showConstructors.end()) {
            ESP_LOGW(TAG, "show %s not found", name.c_str());
            return {};
        }

        // Merge JSON default (from the generated header) with the user-supplied
        // paramsJson. The default is the source of truth at runtime; the user's
        // payload is overlaid on top via per-key copy, so explicit user keys
        // override the default and omitted user keys fall back to it.
        JsonDocument merged;
        if (const char* defaultJson = ShowVariants::findDefaultParamsJson(name.c_str());
            defaultJson != nullptr && defaultJson[0] != '\0') {
            DeserializationError defaultError = deserializeJson(merged, defaultJson);
            if (defaultError) {
                ESP_LOGW(TAG, "Failed to parse generated default for %s: %s; continuing without default", name.c_str(),
                         defaultError.c_str());
                merged.clear();
            }
        }

        JsonDocument user;
        if (DeserializationError error = deserializeJson(user, paramsJson.c_str()); error) {
            ESP_LOGW(TAG, "Failed to parse params for %s: %s; using default parameters", name.c_str(), error.c_str());
        } else {
            for (JsonPairConst kv : user.as<JsonObjectConst>()) {
                merged[kv.key().c_str()] = kv.value();
            }
        }

        // Call the stored factory function with the merged JSON document.
        // The factory lambdas still carry `|` fallbacks as defense-in-depth
        // (a missing JSON entry, an ArduinoJson 7 1-ULP rounding exception,
        // etc.) but those branches are unreachable for any key the JSON default
        // declares.
        return it->second(merged);
    }

    const std::vector<ShowFactory::ShowInfo>& ShowFactory::listShows() const {
        return showList;
    }

    bool ShowFactory::hasShow(const std::string& name) const {
        return showConstructors.find(name) != showConstructors.end();
    }

} // namespace Show::Factory
