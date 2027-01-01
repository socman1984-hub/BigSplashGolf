// How the ball sits in a bunker (ShotResult::plug): full shots, pitches, chips and balls running in, onto level
// sand and into a bunker's face. Holds them to what's wanted: the harder it goes in the deeper it's buried, a
// ball that runs in sits on top, and the deeper it is the less the next shot has. Built and run by
// sand_check.mjs with MSVC; exits 1 when one's off.

#include "Physics/OTGBallPhysics.h"

#include <cmath>
#include <cstdio>

using namespace otg;

// Fairway up to `from`, then sand, rising at `slope` for its first 6 m when it's a face
struct SandAhead : Course
{
	double slope = 0, from = 0;
	double HeightAt(double, double z) const override { return z > from ? slope * std::fmin(z - from, 6) : 0; }
	V3 NormalAt(double, double z) const override
	{
		const double s = z > from && z < from + 6 ? slope : 0, l = std::sqrt(1 + s * s);
		return V3{ 0, 1 / l, -s / l };
	}
	Surface SurfaceAt(double, double z) const override { return z > from ? Surface::Sand : Surface::Fairway; }
};

static ShotResult Into(double mph, double vla, double rpm, double slope, double wet, double runM)
{
	SandAhead c;
	Shot s;
	s.speedMph = mph; s.vla = vla; s.backSpin = rpm;
	ShotOptions o;
	o.wet = wet;
	c.from = 1e6;
	c.from = SimulateShot(c, V3{ 0, 0, 0 }, s, o).carry + runM;   // (runM past where it lands: it runs in)
	c.slope = slope;
	return SimulateShot(c, V3{ 0, 0, 0 }, s, o);
}

int main()
{
	int bad = 0;
	auto check = [&bad](bool ok, const char* what) { if (!ok) { bad++; std::printf("  off: %s\n", what); } };
	const struct { const char* name; double mph, vla, rpm; } shots[] = {
		{ "driver", 160, 11, 2700 }, { "5 iron", 132, 12.1, 5361 }, { "7 iron", 118, 17, 6800 }, { "pitching wedge", 100, 24, 9000 },
		{ "lob wedge", 75, 33, 9500 }, { "half wedge", 55, 32, 7000 }, { "short pitch", 38, 32, 5000 }, { "chip", 22, 22, 3000 } };
	std::printf("plug (rest from its mark, m)   level         wet        30 deg face   running in\n");
	double level[8] = {};
	int i = 0;
	for (const auto& s : shots)
	{
		const ShotResult flat = Into(s.mph, s.vla, s.rpm, 0, 0, -1), wet = Into(s.mph, s.vla, s.rpm, 0, 1, -1),
			face = Into(s.mph, s.vla, s.rpm, 0.577, 0, -2), run = Into(s.mph, s.vla, s.rpm, 0, 0, 1);
		auto off = [](const ShotResult& r) { return std::hypot(r.rest.x - r.carryPoint.x, r.rest.z - r.carryPoint.z); };
		std::printf("%-26s %.2f (%4.2f)  %.2f (%4.2f)  %.2f (%4.2f)  %.2f (%5.2f)\n", s.name, flat.plug, off(flat), wet.plug, off(wet), face.plug, off(face), run.plug, off(run));
		level[i++] = flat.plug;
		check(wet.plug <= flat.plug + 1e-9, "wet sand buries it deeper");
		check(face.plug >= flat.plug, "a face buries it less than level sand");
		check(run.plug < 0.15, "a ball that bounces or runs in is buried");
	}
	check(level[3] > level[6] && level[6] >= level[7], "the harder shot isn't the deeper");
	check(level[7] == 0, "a chip is buried");
	double last = -1;
	for (double into = 0; into <= 40; into += 1) { const double d = SandPlug(into); check(d >= last && d >= 0 && d <= 1, "SandPlug goes down with speed"); last = d; }
	LieEffect was = LieEffectFor(Surface::Sand, 30);
	std::printf("\nnext shot, a wedge: plug, ball speed, spin\n");
	for (double plug : { 0.0, 0.25, 0.5, 0.75, 1.0 })
	{
		const LieEffect fx = LieEffectFor(Surface::Sand, 30, plug);
		std::printf("  %.2f  %.2f  %.2f\n", plug, fx.speed, fx.spin);
		check(plug == 0 ? fx.speed == was.speed && fx.spin == was.spin : fx.speed < was.speed && fx.spin < was.spin, "deeper doesn't cost more");
		was = fx;
	}
	check(LieEffectFor(Surface::Rough, 30, 1).speed == LieEffectFor(Surface::Rough, 30).speed, "plugged in the rough");
	std::printf(bad ? "\n%d off\n" : "\nall as wanted\n", bad);
	return bad ? 1 : 0;
}
