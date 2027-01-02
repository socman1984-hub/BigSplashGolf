// How chips and pitches release on a level green (stimp 10), soft, normal, firm and very firm: a chip checks
// and then runs on, farther the firmer the green and the less loft it has, and never stops dead. The strikes
// are part swings as the game's swing meter makes them (otg::clubs::PartSpin). Built and run by
// chip_check.mjs with MSVC; exits 1 when one's off.

#include "Physics/OTGBallPhysics.h"

#include <cmath>
#include <cstdio>

using namespace otg;

struct GreenAhead : Course
{
	double HeightAt(double, double) const override { return 0; }
	V3 NormalAt(double, double) const override { return V3{ 0, 1, 0 }; }
	Surface SurfaceAt(double, double z) const override { return z > 1.5 ? Surface::Green : Surface::Fairway; }
};

int main()
{
	GreenAhead c;
	int bad = 0;
	const double wets[] = { 0.6, 0, -0.5, -1 };
	const struct { const char* name; double mph, vla, rpm; } clubs[] = { { "8 iron", 105, 19, 7800 }, { "pitching wedge", 95, 24, 9300 }, { "sand wedge", 76, 30, 10000 }, { "lob wedge", 64, 34, 10500 } };
	std::printf("feet: carry, then the roll on a        soft  normal    firm  very firm green\n");
	for (const double power : { 1.0, 0.7, 0.5, 0.3, 0.2, 0.1, 0.05 })
	{
		double lower = 1e9;
		for (const auto& k : clubs)
		{
			const double share = std::sqrt(power);
			Shot s;
			s.speedMph = k.mph * share; s.vla = k.vla; s.backSpin = k.rpm * std::pow(share, 0.9);
			double roll[4], carry = 0;
			for (int i = 0; i < 4; i++)
			{
				ShotOptions o;
				o.stimp = 10; o.wet = wets[i];
				const ShotResult r = SimulateShot(c, V3{ 0, 0, 0 }, s, o);
				carry = r.carryPoint.z * 3.2808399;
				roll[i] = (r.rest.z - r.carryPoint.z) * 3.2808399;
			}
			bool ok = roll[0] < roll[1] && roll[1] < roll[2] && roll[2] < roll[3] && roll[1] < lower;
			if (power <= 0.2) ok = ok && roll[1] > 0.06 * carry && roll[3] > 1.6 * roll[1];
			lower = roll[1];
			if (!ok) bad++;
			std::printf("%-15s %4.0f%% %7.1f %15.1f %7.1f %7.1f %7.1f%s\n", k.name, power * 100, carry, roll[0], roll[1], roll[2], roll[3], ok ? "" : "  <-- off");
		}
	}
	std::printf(bad ? "\n%d off\n" : "\nevery chip releases as tuned\n", bad);
	return bad ? 1 : 0;
}
