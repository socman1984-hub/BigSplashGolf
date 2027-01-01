#pragma once
#include "CoreMinimal.h"

namespace otg::cart
{
	// Metres, seconds, radians. X east and Y south as in the level.
	struct FMotion
	{
		FVector2D P = FVector2D::ZeroVector;
		double Yaw = 0, Speed = 0, Steer = 0, Wheel = 0;
		FVector2D Forward() const { return {FMath::Cos(Yaw), FMath::Sin(Yaw)}; }

		void Step(double Dt, double Throttle, double Turn, bool Brake, double Limit,
			TFunctionRef<bool(const FMotion&)> Clear, double Power=1.)
		{
			// Keep each footprint check under 18 cm even on a slow frame.
			const double Time = FMath::Clamp(Dt, 0., .25);
			const int32 N = FMath::Max(1, FMath::CeilToInt(Time * 50.));
			const double H = Time / N;
			for (int32 i = 0; i < N; ++i)
			{
				Steer = FMath::FInterpConstantTo(Steer, Turn * (.55 - .035 * FMath::Abs(Speed)), H, 1.85);
				const double Goal = Brake ? 0. : Throttle * (Throttle < 0 ? 3.6 : Limit) * Power;
				const double Rate = Brake ? 10. : Speed * Goal < 0 ? 6. : Goal == 0 ? 1.45 : 3.25 * Power;
				Speed = FMath::FInterpConstantTo(Speed, Goal, H, Rate);
				if (!Speed) continue;
				FMotion Next = *this;
				const double Travel = Speed * H;
				const double Angle = Travel * FMath::Tan(Steer) / 1.66;
				Next.Yaw += Angle * .5;
				// The rear axle follows the heading. Rotate the body about
				// that axle so rear tires cut inside the fronts on a bend.
				const auto Rear = P - Forward() * .84 + Next.Forward() * Travel;
				Next.Yaw = FMath::UnwindRadians(Next.Yaw + Angle * .5);
				Next.P = Rear + Next.Forward() * .84;
				Next.Wheel = FMath::UnwindRadians(Wheel + Travel / .23);
				if (Clear(Next)) *this = Next;
				else { Speed = 0; break; }
			}
		}
	};
}
