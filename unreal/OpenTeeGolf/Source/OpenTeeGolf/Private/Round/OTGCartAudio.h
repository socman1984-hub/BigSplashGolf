#pragma once
#include "Round/OTGCartMotion.h"
#include "Round/OTGBallSounds.h"

namespace otg::cart
{
	// One continuous mono stream. Preserve phase and filter history as
	// the cart changes speed and crosses boundaries between surfaces.
	struct FDriveSynth
	{
		FRandomStream Noise{92357};
		float Rotor=0, Tread=0, Air=0, Rubber=0, Grass=0, Crunch=0;
		float Speed=0, Load=0, Hard=0, Sand=0, Rough=0, Skid=0;
		float Beep=0, Switch=0, Squeak=0, Spring=0;

		void Render(TArrayView<int16> Out,const FMotion& M,const FGround& G,bool Reverse)
		{
			constexpr float Dt=1.f/sound::Rate;
			const float Target=FMath::Abs(M.Speed);
			const float Motor=M.Load, Slide=M.Slip, Paved=G.Hard, Loose=G.Sand, Long=G.Rough;
			for (int16& S : Out)
			{
				Speed+=(Target-Speed)*.0008f;
				Load+=(Motor-Load)*.001f;
				Hard+=(Paved-Hard)*.00055f;
				Sand+=(Loose-Sand)*.00055f;
				Rough+=(Long-Rough)*.00055f;
				Skid+=(Slide-Skid)*.001f;
				const float V=FMath::Min(Speed*.125f,1.35f);
				const float Moving=FMath::Min(Speed*1.7f,1.f);
				auto Cycle=[](float& Phase,float Hz)
				{
					Phase+=Hz*(UE_TWO_PI/sound::Rate);
					if (Phase>=UE_TWO_PI) Phase-=UE_TWO_PI;
				};
				Cycle(Rotor,23.f+Speed*12.2f);
				Cycle(Tread,Speed*18.3f);
				const float Hum=.50f*FMath::Sin(Rotor)+.31f*FMath::Sin(2*Rotor)+
					.22f*FMath::Sin(6*Rotor)+(.06f+.12f*Load)*FMath::Sin(12*Rotor);
				float Mix=Moving*(.022f+.071f*Load)*Hum;

				const float N=Noise.FRand()*2.f-1.f;
				Air+=.014f*(N-Air);
				Rubber+=.065f*(N-Rubber);
				Grass+=.29f*(N-Grass);
				if (Noise.FRand()<V*(.009f+.036f*Sand)) Crunch=N;
				Crunch*=.89f;
				const float Purr=.017f*FMath::Sin(Tread)+.13f*Rubber;
				const float Rustle=(.088f+.057f*Rough)*(Grass-Rubber)+.11f*Rubber;
				const float Grind=.21f*Grass+.31f*Crunch;
				Mix+=V*(FMath::Lerp(FMath::Lerp(Rustle,Purr,Hard),Grind,Sand)+
					.29f*Air*V+.12f*Skid*(N-Grass));
				// The buzzer follows reverse selection, not downhill rollback.
				if (Reverse) { Beep+=Dt; if (Beep>.91f) Beep-=.91f; }
				else if (Switch<.0001f) Beep=0.f;
				else Beep+=Dt;
				Switch+=((Reverse && Beep<.245f ? 1.f : 0.f)-Switch)*.004f;
				Mix+=.058f*Switch*FMath::Sin(UE_TWO_PI*928.f*Beep);
				Cycle(Spring,476.f+210.f*Squeak);
				Mix+=.038f*Squeak*FMath::Sin(Spring)*(.8f+.2f*N);
				Squeak*=.99949f;
				S=int16(32767.f*FMath::Clamp(Mix,-.95f,.95f));
			}
		}
	};
}
