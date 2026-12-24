// shader_check SHADERFOLDER
// Compiles the water shaders of the game with the changes of this mod, without the game. With WITH_RADIANCE and
// WITH_ENVIRONMENT it also compiles them together with the changes of those mods, in both load orders.
#include "../src/water_shaders.h"
#include <windows.h>
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_opengl_glext.h>
#ifdef WITH_RADIANCE
#include "../../MMORPGTycoon2-Radiance/src/world_shaders.h"
#endif
#ifdef WITH_ENVIRONMENT
#include "../../MMORPGTycoon2-Environment/src/world_shaders.h"
#endif
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <regex>
#include <stdexcept>
#include <vector>

namespace {
PFNGLCREATESHADERPROC create_shader;
PFNGLSHADERSOURCEPROC shader_source;
PFNGLCOMPILESHADERPROC compile_shader;
PFNGLGETSHADERIVPROC get_shader;
PFNGLGETSHADERINFOLOGPROC get_log;
PFNGLDELETESHADERPROC delete_shader;

template <class F> void find(F& target, const char* name) {
    target = reinterpret_cast<F>(reinterpret_cast<void*>(wglGetProcAddress(name)));
    if (!target) throw std::runtime_error(std::string("OpenGL function missing: ") + name);
}
void open_context() {
    WNDCLASSA c{};
    c.lpfnWndProc = DefWindowProcA; c.hInstance = GetModuleHandleA(nullptr); c.lpszClassName = "waves_check"; c.style = CS_OWNDC;
    RegisterClassA(&c);
    const HWND window = CreateWindowA("waves_check", "", WS_OVERLAPPED, 0, 0, 64, 64, nullptr, nullptr, c.hInstance, nullptr);
    const HDC dc = GetDC(window);
    PIXELFORMATDESCRIPTOR p{};
    p.nSize = sizeof p; p.nVersion = 1; p.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER; p.cColorBits = 32;
    SetPixelFormat(dc, ChoosePixelFormat(dc, &p), &p);
    const HGLRC old = wglCreateContext(dc);
    wglMakeCurrent(dc, old);
    using Create = HGLRC(WINAPI*)(HDC, HGLRC, const int*);
    Create create = nullptr;
    find(create, "wglCreateContextAttribsARB");
    const int want[] = {0x2091, 3, 0x2092, 3, 0x9126, 1, 0};
    const HGLRC core = create(dc, nullptr, want);
    if (!core || !wglMakeCurrent(dc, core)) throw std::runtime_error("No OpenGL 3.3 core context");
    wglDeleteContext(old);
    find(create_shader, "glCreateShader"); find(shader_source, "glShaderSource"); find(compile_shader, "glCompileShader");
    find(get_shader, "glGetShaderiv"); find(get_log, "glGetShaderInfoLog"); find(delete_shader, "glDeleteShader");
}
std::string compile(const std::string& text) {
    const GLuint id = create_shader(GL_FRAGMENT_SHADER);
    const char* const p = text.c_str();
    GLint good = 0;
    char log[4096]{};
    shader_source(id, 1, &p, nullptr);
    compile_shader(id);
    get_shader(id, GL_COMPILE_STATUS, &good);
    get_log(id, sizeof log, nullptr, log);
    delete_shader(id);
    return good ? "" : std::string(" ") + log;
}

std::filesystem::path folder;
std::string read(const std::string& name) {
    std::ifstream file(folder / name, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot read " + name);
    std::string text{std::istreambuf_iterator<char>(file), {}};
    std::erase(text, '\r');
    return text;
}
std::string expand(const std::string& text) {
    static const std::regex line(R"re(\n[ \t]*#include[ \t]+"([^"]+)"[^\n]*)re");
    std::smatch found;
    if (!std::regex_search(text, found, line)) return text;
    return found.prefix().str() + "\n" + expand(read(found[1].str())) + expand(found.suffix().str());
}
// The game puts the defines of a variant right behind the version line.
std::string variant(std::string text, const std::vector<std::string>& defines) {
    std::string lines;
    for (const auto& name : defines) lines += "#define " + name + "\n";
    text.insert(text.find('\n', text.find("#version")) + 1, lines);
    return text;
}
}

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::runtime_error("Use: shader_check SHADERFOLDER");
        folder = argv[1];
        open_context();
        std::cout << glGetString(GL_RENDERER) << "\n";
        int bad = 0, good = 0;
        const auto check = [&](const std::string& name, const std::string& text) {
            if (const auto error = compile(text); !error.empty()) { ++bad; std::cout << name << " FAILED\n" << error << "\n"; }
            else ++good;
        };
        const std::vector<std::vector<std::string>> variants{{}, {"LIT"}, {"LIT", "INSTANCED"}, {"REZ", "LIT"}, {"SIMPLE", "LIT"}, {"REZ", "SIMPLE", "LIT"}};
        for (const auto& [name, change] : {std::pair{"water_f.glsl", &waves::shaders::sea}, std::pair{"lakewater_f.glsl", &waves::shaders::lake}}) {
            for (const auto& defines : variants) {
                std::string title = name;
                for (const auto& d : defines) title += " " + d;
                const auto plain = read(name);
                if (!compile(variant(expand(plain), defines)).empty()) { std::cout << title << " fails without the mod too\n"; continue; }
                std::string alone = plain;
                if (!change(alone)) { ++bad; std::cout << title << " unchanged\n"; continue; }
                check(title, variant(expand(alone), defines));
#ifdef WITH_ENVIRONMENT
                std::string with_environment = variant(expand(alone), defines);
                if (environment::world::change(with_environment)) check(title + " +Environment", with_environment);
#endif
#ifdef WITH_RADIANCE
                // Radiance writes into the files: first this mod, then Radiance, and the other way round.
                const auto radiance = [](std::string text, bool is_sea) {
                    const auto shade = radiance::world::shade(read("shade_h.glsl")), shadow = radiance::world::shadow(read("shadow_h.glsl"));
                    if (is_sea) text = radiance::world::water(text);
                    if (!radiance::world::place(text, "shade_h.glsl", shade) || !radiance::world::place(text, "shadow_h.glsl", shadow))
                        throw std::runtime_error("Radiance finds no include line");
                    return text;
                };
                const bool is_sea = std::string(name) == "water_f.glsl";
                check(title + " then Radiance", variant(expand(radiance(alone, is_sea)), defines));
                std::string after = radiance(plain, is_sea);
                if (!change(after)) { ++bad; std::cout << title << " unchanged after Radiance\n"; continue; }
                check(title + " after Radiance", variant(expand(after), defines));
#ifdef WITH_ENVIRONMENT
                std::string all = variant(expand(after), defines);
                if (environment::world::change(all)) check(title + " all three", all);
#endif
#endif
            }
        }
        std::cout << good << " compiled, " << bad << " failed\n";
        return bad || !good ? 1 : 0;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << "\n";
        return 2;
    }
}
