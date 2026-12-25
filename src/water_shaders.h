// Changes to the two water files of the game. All new lines read uniforms that are zero until the mod sets them,
// and with zeros the water looks as without the mod.
//
// The waves are a sum of directed waves with sharp crests and wide troughs. Each one pulls the ones after it towards
// its crest, so crests bunch up and break the pattern. On top run small ripples from the normal map of the game.
#pragma once
#include <string>
#include <string_view>

namespace waves::shaders {
constexpr const char* drift_uniform = "mt2wavesDrift";  // xy: distance the foam has travelled, z: seconds, w: height
constexpr const char* look_uniform = "mt2wavesLook";    // x: sparkles, y: foam at the shore, z: rain, w: storm
constexpr const char* wind_uniform = "mt2wavesWind";    // xy: direction of the wind, z: its speed, w: time of the waves

constexpr const char* helpers = R"glsl(
uniform vec4 mt2wavesDrift;
uniform vec4 mt2wavesLook;
uniform vec4 mt2wavesWind;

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
// Slope of the waves at a place. crest is about -1 in a trough and 1 on a high crest. pixel is the size of one pixel
// in the world: waves of only a few pixels fade out, and far water lies calmer, because the long waves would show as
// regular stripes there. bend and group are slow values from -0.5 to 0.5 over the map:
// they bend the crests and gather the waves. Without them the sum of the waves repeats as a grid.
vec2 mt2waves_slope(vec2 at, vec2 bend, vec2 group, float pixel, out float crest)
{
	vec2 slope = vec2(0.0);
	float high = 0.0, most = 0.001;
	at += bend * 56.0 + group * 14.0;
	vec2 swell = clamp(1.0 + group * 3.2, 0.15, 1.9), chop = clamp(1.0 + bend * 3.2, 0.15, 1.9);
	float size = 104.0;
	for (int i = 0; i < 11; i++)
	{
		float seen = clamp(size / (pixel * 5.0) - 0.8, 0.0, 1.0);
		if (seen <= 0.0) break;
		// The directions go round the circle. The wind picks which of them are strong, so a turn of the wind
		// changes the sea without a jump.
		float turn = 0.7 + 2.39996 * float(i);
		vec2 way = vec2(cos(turn), sin(turn));
		float along = 0.5 + 0.5 * dot(way, mt2wavesWind.xy);
		vec2 gathered = i < 6 ? swell : chop;
		float weight = (0.08 + along * along * along) * ((i & 1) == 0 ? gathered.x : gathered.y) * sqrt(size / 40.0) * seen;
		float k = 6.2831853 / size;
		// Whole turns per hour, so the time of the waves can start again after one.
		float omega = floor(sqrt(9.8 * k) * 630.0) * 0.00174532925;
		float phase = dot(way, at) * k - omega * mt2wavesWind.w + 1.7 * float(i * i);
		float wave = exp(sin(phase) - 1.0), rise = wave * cos(phase);
		slope += way * rise * weight;
		at -= way * rise * weight * size * 0.075;
		high += (wave - 0.466) * weight;
		most += 0.534 * weight;
		size *= 0.78;
	}
	float calm = clamp((18.0 - pixel) / 12.0, 0.0, 1.0) / (1.0 + max(pixel - 0.9, 0.0) * 0.45);
	crest = high / most * calm;
	return slope * (0.56 / (most * 1.5 + 0.35)) * mt2wavesDrift.w * calm;
}
// Rings of rain drops, one drop at a time in each cell.
vec2 mt2waves_ring(vec2 p, float seconds)
{
	vec2 cell = floor(p);
	vec2 away = fract(p) - 0.3 - 0.4 * vec2(mt2waves_hash(cell), mt2waves_hash(cell + 17.0));
	float age = fract(seconds * 1.3 + mt2waves_hash(cell + 31.0));
	float falls = step(mt2waves_hash(cell + 53.0), 0.55);  // not every cell has a drop
	float r = length(away), edge = r - age * 0.42;
	return away / max(r, 0.001) * sin(edge * 42.0) * smoothstep(0.11, 0.0, abs(edge)) * (1.0 - age) * falls;
}
)glsl";

// Before the normal of the water goes to the light.
constexpr const char* sea_surface = R"glsl(
	float mt2waves_crest = 0.0, mt2waves_foam = 0.0;
	if (mt2wavesDrift.w > 0.0)
	{
		vec2 place = worldPosition.xz;
		float pixel = max(length(fwidth(place)), 0.001), depth = -deltaHeight;
		// Waves get lower where they run up the beach.
		float open = 0.3 + 0.7 * smoothstep(0.6, 9.0, depth);
		// The normal map of the game, very large, gives the slow values.
		vec2 bend = textureLod(base, place / 610.0, 1.0).rg - 0.5, group = textureLod(base, place.yx / 290.0 + 0.53, 1.0).rg - 0.5;
		vec2 slope = mt2waves_slope(place, bend, group, pixel, mt2waves_crest) * open;
		mt2waves_crest *= open * min(mt2wavesDrift.w, 1.3);
		// Two layers of small ripples run with the wind across each other.
		vec2 run = mt2wavesDrift.xy;
		vec2 ripple = texture(base, (place - run * 1.1) / 67.0).rg + texture(base, (place.yx - run.yx * 0.7) / 29.0 + 0.37).rg - 1.0;
		slope += ripple * (0.075 + 0.006 * mt2wavesWind.z) * min(mt2wavesDrift.w, 1.5);
		float rings = mt2wavesLook.z * clamp(2.0 - pixel * 2.5, 0.0, 1.0);
		if (rings > 0.0)
			slope += (mt2waves_ring(place * 0.36, mt2wavesDrift.z) + mt2waves_ring(place * 0.55 + 9.4, mt2wavesDrift.z + 0.37)) * rings * 0.55;
		nForLighting = normalize(normalize(nForLighting) - vec3(slope.x, 0.0, slope.y));

		// Clear and light over the sand, deep and dark in the troughs, green light through the crests.
		float shallow = 1.0 - smoothstep(0.8, 11.0, depth);
		color.rgb = mix(color.rgb, vec3(0.13, 0.68, 0.66), shallow * 0.5);
		color.rgb *= mix(vec3(1.0), vec3(0.58, 0.72, 0.85), smoothstep(0.0, 0.5, -mt2waves_crest));
		color.rgb = mix(color.rgb, color.rgb * vec3(1.25, 1.42, 1.28) + vec3(0.0, 0.035, 0.02), smoothstep(0.0, 0.6, mt2waves_crest));
		// The side of a wave that faces the sun is lighter.
		vec3 sunward = lightSource[0].position.xyz / max(length(lightSource[0].position.xyz), 0.001);
		color.rgb *= 1.0 + clamp(-dot(slope, sunward.xz) * 1.5, -0.24, 0.34);

		// Foam: on the highest crests when the wind is strong, and where waves roll onto the shore. Most of the sea
		// has none, and there its pattern is not worked out.
		float wild = clamp(mt2wavesWind.z / 10.0 + mt2wavesLook.w, 0.0, 1.0);
		float top = mix(0.62, 0.24, wild);
		// No crest foam far away: single caps are too small to see there and would add up to white rows.
		float caps = smoothstep(top, top + 0.22, mt2waves_crest) * smoothstep(3.0, 9.0, depth) * clamp(1.8 - pixel * 0.6, 0.0, 1.0);
		float fine = 1.0 - smoothstep(0.12, 0.35, fwidth(depth) * 0.7);
		float shore = smoothstep(0.95, 1.2, depth) * (1.0 - smoothstep(2.2, 7.0, depth)) * (1.0 - smoothstep(40.0, 90.0, distanceToLand))
			* fine * mt2wavesLook.y;
		if (caps > 0.0 || shore > 0.0)
		{
			float lace = mt2waves_noise((place - mt2wavesDrift.xy * 0.6) * 0.45) * 0.6 + mt2waves_noise((place - mt2wavesDrift.xy) * 1.15 + 7.0) * 0.4;
			lace = mix(0.55, lace, clamp(2.2 - pixel * 2.0, 0.0, 1.0));
			mt2waves_foam = caps * smoothstep(0.38, 0.68, lace) * mix(0.55, 0.95, wild);
			if (shore > 0.0)
			{
				float band = fract(depth * 0.42 + mt2waves_noise(place * 0.11) * 0.9 + mt2wavesDrift.z * 0.32);
				float line = smoothstep(0.55, 0.85, band) * (1.0 - smoothstep(0.9, 0.99, band));
				line *= smoothstep(0.18, 0.55, lace);
				// The water at the sand is always a little churned.
				line = max(line, (1.0 - smoothstep(1.1, 2.4, depth)) * smoothstep(0.35, 0.7, lace) * 0.8);
				mt2waves_foam = max(mt2waves_foam, line * shore);
			}
		}
		color.rgb = mix(color.rgb, vec3(0.93, 0.98, 1.0), mt2waves_foam * 0.92);
	}
)glsl";

// Over the finished colour of the sea.
constexpr const char* sea_glitter = R"glsl(
	if (mt2wavesDrift.w > 0.0)
	{
		float daylight = smoothstep(0.02, 0.2, dot(directionalColor, vec3(0.333)));
		// Water mirrors the sky where the eye looks along it.
		float along = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), 4.0);
		// The mirrored sky stays near the colour of the water, so strong light does not turn the far sea white.
		vec3 sky = min(ambientColor * vec3(1.05, 1.35, 1.75) + directionalColor * 0.12, finalColor * vec3(1.12, 1.2, 1.3) + vec3(0.02, 0.05, 0.1));
		finalColor = mix(finalColor, sky, clamp(0.02 + along * 1.2, 0.0, 0.45) * (1.0 - mt2waves_foam) * fogFactor);
		if (mt2wavesLook.x > 0.0)
		{
			// The sun glitters where a wave turns its image to the eye.
			float turned = max(dot(N, H), 0.0);
			float glint = pow(turned, 380.0) * 1.1 + pow(turned, 60.0) * 0.07;
			finalColor += vec3(1.0, 0.95, 0.84) * glint * daylight * illuminated * fogFactor * mt2wavesLook.x * (1.0 - mt2waves_foam);
		}
	}
)glsl";

// Lakes have one flat colour and no light of their own.
constexpr const char* lake_surface = R"glsl(
	if (mt2wavesDrift.w > 0.0)
	{
		float crest;
		vec2 place = worldPosition.xz;
		// A lake is small, so noise is enough for the slow values.
		vec2 bend = vec2(mt2waves_noise(place / 83.0), mt2waves_noise(place / 83.0 + 31.7)) - 0.5;
		vec2 slope = mt2waves_slope(place, bend * 0.6, bend.yx * 0.6, max(length(fwidth(place)), 0.001), crest);
		vec3 sunward = lightSource[0].position.xyz;
		sunward = length(sunward) > 0.001 ? normalize(sunward) : vec3(0.6, 0.6, 0.5);
		finalColor *= 1.0 + clamp(-dot(slope, sunward.xz) * 1.6, -0.18, 0.3) + crest * 0.12;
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
    if (text.find("uniform sampler2D base;") == std::string::npos) return false;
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
