// Waves: the water of MMORPG Tycoon 2 moves.
//
// The two water shaders of the game get waves once at start. Each frame the mod tells the shader programs how far
// the waves have travelled. With the Environment mod installed, they follow its wind, rain and storms.
#include "water_shaders.h"
#include "mt2environment.h"
#include <mt2fw/plugin.h>
#include <nlohmann/json.hpp>
#include <windows.h>
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_opengl_glext.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace waves {
namespace {
using Json = nlohmann::json;
constexpr const char* mod_id = "doodesch.waves";
constexpr GLuint last_program = 4096;  // the game has a few hundred shader programs

struct Settings {
    float height = 1, speed = 1;
    bool sparkles = true, shore = true;
};
struct Water {
    GLuint program;
    GLint drift, look, wind;
};

const MT2FW_Host* host = nullptr;
uint64_t tokens[3]{};
Settings settings;
std::vector<Water> water;
double drift_x = 0, drift_z = 0, seconds = 0, wave_time = 0;
uint64_t next_search = 0, world_since = 0, told = 0;
MT2Environment_GetFn environment = nullptr;
std::string last_failure;

PFNGLISPROGRAMPROC is_program = nullptr;
PFNGLGETPROGRAMIVPROC get_program = nullptr;
PFNGLGETUNIFORMLOCATIONPROC get_location = nullptr;
PFNGLPROGRAMUNIFORM4FVPROC set_vector = nullptr;

Json request(const char* operation, const Json& arguments) {
    // The framework runs a request only with a buffer of the size it names for an empty one.
    static thread_local std::vector<char> output(host->request(host->context, operation, "{}", nullptr, 0));
    const auto encoded = arguments.dump();
    const auto length = host->request(host->context, operation, encoded.c_str(), output.data(), output.size());
    if (!length || length > output.size()) throw std::runtime_error(std::string("No framework response for ") + operation);
    const auto response = Json::parse(output.data(), output.data() + length - 1);
    if (!response.value("ok", false)) throw std::runtime_error(std::string(operation) + ": " + response.value("error", std::string("failed")));
    return response.at("result");
}
void log(const char* level, const std::string& message) {
    try {
        request("log", {{"level", level}, {"message", message}});
    } catch (const std::exception& error) {
        OutputDebugStringA(("error: Waves: " + message + "; log failed: " + error.what() + "\n").c_str());
    }
}
// A cause that repeats every frame is written once.
void failure(const std::string& cause) {
    if (cause == last_failure) return;
    last_failure = cause;
    log("error", cause);
}

template <class F> void find(F& target, const char* name) {
    target = reinterpret_cast<F>(reinterpret_cast<void*>(wglGetProcAddress(name)));
    if (!target) throw std::runtime_error(std::string("OpenGL function missing: ") + name);
}
// The game compiles its shaders itself, so the water programs are found by the uniform of this mod.
void search_programs() {
    std::vector<Water> found;
    for (GLuint id = 1; id <= last_program; ++id) {
        if (!is_program(id)) continue;
        GLint linked = 0;
        get_program(id, GL_LINK_STATUS, &linked);
        if (!linked) continue;
        const GLint drift = get_location(id, shaders::drift_uniform);
        if (drift >= 0) found.push_back({id, drift, get_location(id, shaders::look_uniform), get_location(id, shaders::wind_uniform)});
    }
    if (found.size() != told) {
        told = found.size();
        log("info", "Waves move in " + std::to_string(told) + " water shader programs");
    }
    water = std::move(found);
}
void send(const float (&drift)[4], const float (&look)[4], const float (&wind)[4]) {
    for (const auto& w : water) {
        set_vector(w.program, w.drift, 1, drift);
        if (w.look >= 0) set_vector(w.program, w.look, 1, look);
        if (w.wind >= 0) set_vector(w.program, w.wind, 1, wind);
    }
}

float smooth(float from, float to, float value) {
    const float t = std::clamp((value - from) / (to - from), 0.f, 1.f);
    return t * t * (3 - 2 * t);
}
void look_for_environment() {
    if (environment) return;
    const auto module = GetModuleHandleW(L"MT2Environment.dll");
    if (!module) return;
    environment = reinterpret_cast<MT2Environment_GetFn>(reinterpret_cast<void*>(GetProcAddress(module, "MT2Environment_Get")));
    if (environment) log("info", "Waves follow the wind and rain of the Environment mod");
}

void MT2FW_CALL on_render(void*, const char*, size_t) {
    static auto before = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    const float passed = std::clamp(std::chrono::duration<float>(now - before).count(), 0.f, 0.1f);
    before = now;
    try {
        if (const auto tick = GetTickCount64(); tick >= next_search) {
            look_for_environment();
            search_programs();
            // The game can compile the sea shader well after the lake shader, so the search goes on. One search
            // takes well under a millisecond.
            next_search = tick + 1000;
            if (world_since && tick > world_since + 10000 && water.empty()) failure("No water shader of this mod runs in the game");
        }
        if (water.empty()) return;

        float wind = 3, to_x = 0.8f, to_z = 0.6f, rain = 0, storm = 0, cover = 0, rough = 1;
        MT2EnvironmentState state{};
        state.size = sizeof state;
        if (environment && environment(&state) && (state.flags & MT2ENVIRONMENT_WEATHER)) {
            wind = std::hypot(state.wind_x, state.wind_z);
            if (wind > 0.01f) to_x = state.wind_x / wind, to_z = state.wind_z / wind;
            rain = state.rain;
            cover = state.cloud_cover;
            storm = std::max(smooth(0.6f, 0.95f, state.cloud_density), 0.6f * smooth(7, 10, wind));
            rough = 0.7f + wind / 12;
        }
        const float travel = (1.5f + wind * 0.7f) * settings.speed * passed;
        // Large numbers lose their fraction on the graphics card, so the way starts again after many hours.
        drift_x = std::fmod(drift_x + to_x * travel, 100000.0);
        drift_z = std::fmod(drift_z + to_z * travel, 100000.0);
        // Foam lines, rain rings and waves repeat without a jump after one hour.
        seconds = std::fmod(seconds + passed, 3600.0);
        wave_time = std::fmod(wave_time + passed * settings.speed * (0.75f + wind / 12), 3600.0);

        const float drift[4]{float(drift_x), float(drift_z), float(seconds), settings.height * rough};
        const float look[4]{settings.sparkles ? 1 - cover * 0.8f : 0, settings.shore ? 1.f : 0.f, rain, storm};
        const float blows[4]{to_x, to_z, wind, float(wave_time)};
        send(drift, look, blows);
        last_failure.clear();
    } catch (const std::exception& error) {
        failure(error.what());
    }
}

void define(const char* key, Json schema) { request("config.define", {{"key", key}, {"schema", std::move(schema)}}); }
void define_settings() {
    define("height", {{"type", "number"}, {"default", 1.0}, {"min", 0.0}, {"max", 2.0}, {"label", "Wave height"}, {"description", "1 is the normal height, 0 keeps the water of the game."}});
    define("speed", {{"type", "number"}, {"default", 1.0}, {"min", 0.0}, {"max", 2.0}, {"label", "Wave speed"}, {"description", "1 is the normal speed."}});
    define("sparkles", {{"type", "boolean"}, {"default", true}, {"label", "Sun sparkles on the water"}});
    define("shore", {{"type", "boolean"}, {"default", true}, {"label", "Foam rolls onto the shore"}});
}
void read_settings() {
    const auto get = [](const char* key) { return request("config.get", {{"key", key}}); };
    settings = {get("height").get<float>(), get("speed").get<float>(), get("sparkles").get<bool>(), get("shore").get<bool>()};
}
void MT2FW_CALL on_config(void*, const char*, size_t) {
    try {
        read_settings();
    } catch (const std::exception& error) {
        failure(std::string("Settings: ") + error.what());
    }
}
void MT2FW_CALL on_world_ready(void*, const char*, size_t) {
    world_since = GetTickCount64();
    next_search = 0;
    last_failure.clear();
}

bool change_shader(const char* name, bool (*change)(std::string&)) {
    const std::string path = std::string("shaders/") + name;
    auto text = request("data.read", {{"path", path}}).get<std::string>();
    if (!change(text)) return false;
    request("data.write", {{"path", path}, {"text", text}});
    return true;
}

void release() {
    for (auto& token : tokens)
        if (token) host->unsubscribe(host->context, std::exchange(token, 0));
    // Zeros give the water of the game again.
    if (wglGetCurrentContext()) {
        const float none[4]{};
        send(none, none, none);
    }
    water.clear();
}
}
}

extern "C" MT2FW_EXPORT int MT2FW_CALL MT2FW_PluginQuery(MT2FW_PluginInfo* info) {
    if (!info || info->size < sizeof *info || info->abi_version != MT2FW_ABI_VERSION) return 0;
    info->id = waves::mod_id;
    info->version = WAVES_VERSION;
    return 1;
}
extern "C" MT2FW_EXPORT int MT2FW_CALL MT2FW_PluginLoad(const MT2FW_Host* api) {
    using namespace waves;
    if (!api || api->size < sizeof *api || api->abi_version != MT2FW_ABI_VERSION) return 0;
    host = api;
    try {
        define_settings();
        read_settings();
        if (!wglGetCurrentContext()) throw std::runtime_error("The game has no OpenGL context yet");
        find(is_program, "glIsProgram");
        find(get_program, "glGetProgramiv");
        find(get_location, "glGetUniformLocation");
        find(set_vector, "glProgramUniform4fv");
        if (!change_shader("water_f.glsl", shaders::sea)) throw std::runtime_error("The game's water shader has another structure");
        if (!change_shader("lakewater_f.glsl", shaders::lake)) log("warn", "The game's lake shader has another structure, lakes stay still");
        tokens[0] = host->subscribe(host->context, "render", on_render, nullptr);
        tokens[1] = host->subscribe(host->context, "config_changed", on_config, nullptr);
        tokens[2] = host->subscribe(host->context, "world_ready", on_world_ready, nullptr);
        for (const auto token : tokens)
            if (!token) throw std::runtime_error("Event subscription failed");
        log("info", "Waves are ready");
        return 1;
    } catch (const std::exception& error) {
        log("error", std::string("Load: ") + error.what());
        release();
        host = nullptr;
        return 0;
    }
}
extern "C" MT2FW_EXPORT void MT2FW_CALL MT2FW_PluginShutdown() {
    using namespace waves;
    if (!host) return;
    release();
    host = nullptr;
}
