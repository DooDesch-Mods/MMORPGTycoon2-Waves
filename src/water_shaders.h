// Changes to the two water files of the game. All new lines read two uniforms that are zero until the mod sets
// them, and with zeros the water looks as without the mod.
#pragma once
#include <string>
#include <string_view>

namespace waves::shaders {
constexpr const char* drift_uniform = "mt2wavesDrift";  // xy: distance the waves have travelled, z: seconds, w: height
constexpr const char* look_uniform = "mt2wavesLook";    // x: sparkles, y: foam at the shore, z: rain, w: storm

constexpr const char* helpers = R"glsl(
uniform vec4 mt2wavesDrift;
uniform vec4 mt2wavesLook;

float mt2waves_hash(vec2 p)
{
	vec3 q = fract(vec3(p.xyx) * 0.1031);
	q += dot(q, q.yzx + 33.33);
	return fract((q.x + q.y) * q.z);
}
float mt2waves_noise(vec2 p)
{
	vec2 i = floor(p), f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(mt2waves_hash(i), mt2waves_hash(i + vec2(1.0, 0.0)), f.x),
		mix(mt2waves_hash(i + vec2(0.0, 1.0)), mt2waves_hash(i + vec2(1.0, 1.0)), f.x), f.y);
}
vec2 mt2waves_gradient(vec2 p)
{
	vec2 i = floor(p), f = fract(p);
	vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0), d = 30.0 * f * f * (f - 1.0) * (f - 1.0);
	float a = mt2waves_hash(i), b = mt2waves_hash(i + vec2(1.0, 0.0));
	float c = mt2waves_hash(i + vec2(0.0, 1.0)), e = mt2waves_hash(i + vec2(1.0, 1.0));
	return d * vec2(b - a + (a - b - c + e) * u.y, c - a + (a - b - c + e) * u.x);
}
// Slope of the water at a place. pixel is the size of one pixel in the world: waves of only a few pixels fade out.
vec2 mt2waves_slope(vec2 at, float pixel)
{
	vec2 sum = vec2(0.0), heading = vec2(1.0, 0.0);
	float size = 110.0;
	for (int i = 0; i < 4; i++)
	{
		float seen = clamp(size / (pixel * 6.0) - 0.7, 0.0, 1.0);
		if (seen <= 0.0) break;
		// Long waves travel faster, and each size runs a little to another side than the one before.
		vec2 way = mat2(heading.x, heading.y, -heading.y, heading.x) * mt2wavesDrift.xy;
		vec2 moved = way * sqrt(size / 20.0) / size, p = at / size;
		// One noise per size keeps the water cheap. Its grid is turned, so that no squares show.
		float turn = 0.6 + 1.9 * float(i);
		mat2 grid = mat2(cos(turn), sin(turn), -sin(turn), cos(turn));
		sum += grid * mt2waves_gradient((p - moved) * grid) * seen;
		float side = (i % 2 == 0) ? 0.55 + 0.2 * float(i) : -0.5 - 0.2 * float(i);
		heading = vec2(cos(side), sin(side));
		size *= 0.42;
	}
	return sum * 0.078 * mt2wavesDrift.w;
}
// Rings of rain drops, one drop at a time in each cell.
vec2 mt2waves_ring(vec2 p, float seconds)
{
	vec2 cell = floor(p);
	vec2 away = fract(p) - 0.3 - 0.4 * vec2(mt2waves_hash(cell), mt2waves_hash(cell + 17.0));
	float age = fract(seconds * 1.3 + mt2waves_hash(cell + 31.0));
	float r = length(away), edge = r - age * 0.42;
	return away / max(r, 0.001) * sin(edge * 55.0) * smoothstep(0.09, 0.0, abs(edge)) * (1.0 - age);
}
)glsl";

// Before the normal of the water goes to the light.
constexpr const char* sea_surface = R"glsl(
	if (mt2wavesDrift.w > 0.0)
	{
		float pixel = max(length(fwidth(worldPosition.xz)), 0.001), depth = -deltaHeight;
		vec2 slope = mt2waves_slope(worldPosition.xz, pixel);
		float rings = mt2wavesLook.z * clamp(2.0 - pixel * 6.0, 0.0, 1.0);
		if (rings > 0.0)
			slope += (mt2waves_ring(worldPosition.xz * 0.9, mt2wavesDrift.z) + mt2waves_ring(worldPosition.xz * 1.4 + 9.4, mt2wavesDrift.z + 0.37)) * rings * 0.35;
		nForLighting = normalize(normalize(nForLighting) - vec3(slope.x, 0.0, slope.y));
		// The side of a wave that faces the sun is lighter.
		vec3 sunward = lightSource[0].position.xyz / max(length(lightSource[0].position.xyz), 0.001);
		color.rgb *= 1.0 + clamp(-dot(slope, sunward.xz) * 2.2, -0.22, 0.35);
		// Lines of foam roll onto the shore, one after the other.
		float fine = 1.0 - smoothstep(0.12, 0.35, fwidth(depth) * 0.7);
		float shore = smoothstep(0.95, 1.2, depth) * (1.0 - smoothstep(1.6, 4.5, depth)) * (1.0 - smoothstep(40.0, 90.0, distanceToLand));
		if (mt2wavesLook.y * shore * fine > 0.0)
		{
			float band = fract(depth * 0.7 + mt2waves_noise(worldPosition.xz * 0.11) * 1.4 + mt2wavesDrift.z * 0.35);
			float line = smoothstep(0.62, 0.86, band) * (1.0 - smoothstep(0.88, 0.98, band));
			line *= smoothstep(0.2, 0.6, mt2waves_noise(worldPosition.xz * 0.06 - mt2wavesDrift.xy * 0.02));
			color.rgb = mix(color.rgb, vec3(1.0), line * shore * fine * mt2wavesLook.y * 0.85);
		}
		// White crests on open water in a storm.
		float caps = mt2wavesLook.w * smoothstep(2.0, 5.0, depth) * clamp(9.0 / (pixel * 6.0) - 0.7, 0.0, 1.0);
		if (caps > 0.0)
		{
			vec2 p = (worldPosition.xz - mt2wavesDrift.xy * 1.6) / 9.0;
			float crest = smoothstep(0.42, 0.66, mt2waves_noise(p) * mt2waves_noise(p * 0.37 + 5.0));
			color.rgb = mix(color.rgb, vec3(0.95), crest * caps * 0.8);
		}
	}
)glsl";

// Over the finished colour of the sea.
constexpr const char* sea_glitter = R"glsl(
	if (mt2wavesDrift.w > 0.0 && mt2wavesLook.x > 0.0)
	{
		// The sun glitters where a wave turns its image to the eye.
		float glint = pow(max(dot(N, H), 0.0), 220.0) * smoothstep(0.02, 0.2, dot(directionalColor, vec3(0.333)));
		finalColor += vec3(1.0, 0.95, 0.85) * glint * illuminated * fogFactor * mt2wavesLook.x * 0.7;
	}
)glsl";

// Lakes have one flat colour and no light of their own.
constexpr const char* lake_surface = R"glsl(
	if (mt2wavesDrift.w > 0.0)
	{
		vec2 slope = mt2waves_slope(worldPosition.xz, max(length(fwidth(worldPosition.xz)), 0.001));
		vec3 sunward = lightSource[0].position.xyz;
		sunward = length(sunward) > 0.001 ? normalize(sunward) : vec3(0.6, 0.6, 0.5);
		finalColor *= 1.0 + clamp(-dot(slope, sunward.xz) * 2.2, -0.22, 0.35);
	}
)glsl";

inline size_t single(const std::string& text, std::string_view anchor) {
    const auto at = text.find(anchor);
    return at != std::string::npos && text.find(anchor, at + 1) == std::string::npos ? at : std::string::npos;
}
constexpr std::string_view entry = "void main(void)";

// water_f.glsl. False and untouched when the file has another structure.
inline bool sea(std::string& text) {
    constexpr std::string_view normal = "vec3 N = normalize( (worldToView * vec4(nForLighting,0.0)).xyz );", finish = "float opacity = mix(0.8,1.0,distanceAmt);";
    for (const auto anchor : {entry, normal, finish})
        if (single(text, anchor) == std::string::npos) return false;
    if (text.find("float deltaHeight = ") == std::string::npos || text.find("float distanceToLand = ") == std::string::npos) return false;
    text.insert(text.find(finish), sea_glitter);
    text.insert(text.find(normal), sea_surface);
    text.insert(text.find(entry), helpers);
    return true;
}
// lakewater_f.glsl
inline bool lake(std::string& text) {
    constexpr std::string_view finish = "fragColor[0].rgba = vec4(finalColor, 1.0);";
    for (const auto anchor : {entry, finish})
        if (single(text, anchor) == std::string::npos) return false;
    text.insert(text.find(finish), lake_surface);
    text.insert(text.find(entry), helpers);
    return true;
}
}
