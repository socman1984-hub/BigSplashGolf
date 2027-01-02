// The round as the live feed tells it (App/OTGLiveFeed.h; docs/live-feed.md says what each part means).
// Always in yards, feet, mph and degrees, whatever units the game shows; + is right, up and long.

#include "App/OTGConnectorInfo.h"
#include "App/OTGLiveFeed.h"
#include "Round/OTGRound.h"
#include "Course/OTGCourseData.h"

#include "Round/OTGRoundShared.h"

namespace
{
	// A JSON object put together a field at a time (numbers rounded; one not measured is null)
	struct FFeedObj
	{
		FString S;
		FFeedObj& Raw(const TCHAR* K, const FString& V) { S += FString::Printf(TEXT("%s\"%s\":%s"), S.IsEmpty() ? TEXT("") : TEXT(","), K, *V); return *this; }
		static FString N(double V, int32 Places)
		{
			if (!FMath::IsFinite(V)) return TEXT("null");
			const double P = FMath::Pow(10.0, Places), R = FMath::RoundToDouble(V * P) / P;
			FString T = FString::Printf(TEXT("%.*f"), Places, R == 0 ? 0.0 : R);
			if (Places > 0) { while (T.EndsWith(TEXT("0"))) T.LeftChopInline(1); T.RemoveFromEnd(TEXT(".")); }
			return T;
		}
		static FString Q(const FString& V)
		{
			FString T = TEXT("\"");
			for (const TCHAR C : V)
			{
				if (C == '"' || C == '\\') { T += '\\'; T += C; }
				else if (C < 32) T += FString::Printf(TEXT("\\u%04x"), int32(C));
				else T += C;
			}
			return T + TEXT("\"");
		}
		FFeedObj& Num(const TCHAR* K, double V, int32 Places = 0) { return Raw(K, N(V, Places)); }
		FFeedObj& Str(const TCHAR* K, const FString& V) { return Raw(K, Q(V)); }
		FFeedObj& Bool(const TCHAR* K, bool b) { return Raw(K, b ? TEXT("true") : TEXT("false")); }
		FString Done() const { return TEXT("{") + S + TEXT("}"); }
	};
	FString FeedList(const TArray<FString>& L) { return TEXT("[") + FString::Join(L, TEXT(",")) + TEXT("]"); }

	FString FeedLie(otg::Surface S) { return UTF8_TO_TCHAR(otg::SurfaceName(S)); }

	// A player's id (their profile's, the same every round; one playing without a profile: their place in the
	// order), a side's (its player's, or a team's that plays one ball) and the tees they play
	FString FeedId(const FOTGGame& G, int32 P)
	{
		return !G.Players.IsValidIndex(P) ? FString() : G.Players[P].Id.IsEmpty() ? FString::FromInt(P + 1) : G.Players[P].Id;
	}
	FString FeedSideId(const FOTGGame& G, int32 S)
	{
		const FOTGSide& Sd = G.Sides[S];
		return Sd.Members.Num() == 1 ? FeedId(G, Sd.Members[0]) : TEXT("team-") + (Sd.Team.IsEmpty() ? FString::FromInt(S + 1) : Sd.Team);
	}
	FString FeedTee(const FOTGGame& G, int32 S, const FString& Rounds)
	{
		const FOTGSide& Sd = G.Sides[S];
		return Sd.Members.Num() == 1 && !G.Players[Sd.Members[0]].Tee.IsEmpty() ? G.Players[Sd.Members[0]].Tee : Rounds;
	}

	FString FeedBall(const FOTGShot& S)
	{
		return FFeedObj().Num(TEXT("speedMph"), S.SpeedMph, 1).Num(TEXT("launchDeg"), S.VLA, 1).Num(TEXT("directionDeg"), S.HLA, 1)
			.Num(TEXT("spinRpm"), S.TotalSpin).Num(TEXT("backSpinRpm"), S.BackSpin).Num(TEXT("sideSpinRpm"), S.SideSpin).Num(TEXT("spinAxisDeg"), S.SpinAxis, 1).Done();
	}
	FString FeedClub(const FOTGShot& S)
	{
		const FOTGClubData& C = S.Club;
		if (!C.bValid) return TEXT("null");
		const double Smash = FMath::IsFinite(C.SmashFactor) ? C.SmashFactor : FMath::IsFinite(C.SpeedMph) && C.SpeedMph > 1 ? S.SpeedMph / C.SpeedMph : NAN;
		return FFeedObj().Num(TEXT("speedMph"), C.SpeedMph, 1).Num(TEXT("attackDeg"), C.AngleOfAttack, 1).Num(TEXT("pathDeg"), C.Path, 1)
			.Num(TEXT("faceToTargetDeg"), C.FaceToTarget, 1).Num(TEXT("loftDeg"), C.Loft, 1).Num(TEXT("smash"), Smash, 2)
			.Num(TEXT("dynamicLieDeg"), C.DynamicLie, 1).Num(TEXT("impactHorizontalMm"), C.ImpactHorizontalMm, 1).Num(TEXT("impactVerticalMm"), C.ImpactVerticalMm, 1).Done();
	}
}

void FOTGRoundFeed::Watch(const AOTGRound* R, TArray<FString>& Events)
{
	const bool bPlays = R && R->Data && !R->IsHeld() && !R->IsDriving() && !R->Replay.bWatch;
	const FOTGGame* G = bPlays && !R->bRange ? R->Turns.Game.Get() : nullptr;
	if (R != Seen.Get() || Seen.IsStale())
	{
		// (left before the end)
		if (bRound && !bEnded) Events.Add(FFeedObj().Str(TEXT("type"), TEXT("roundEnd")).Str(TEXT("course"), Course).Bool(TEXT("finished"), false).Raw(TEXT("players"), TEXT("[]")).Done());
		*this = FOTGRoundFeed();
		Seen = R;
	}
	if (bPlays && R->Replay.bOn != bReplay)
	{
		bReplay = R->Replay.bOn;
		Events.Add(FFeedObj().Str(TEXT("type"), TEXT("replay")).Bool(TEXT("on"), bReplay).Done());
	}
	// (a replay flies the ball as a shot does: the round's own shot is as it was once it's over)
	if (!bPlays || R->Replay.bOn) return;

	const bool bNow = R->Phase == AOTGRound::EPhase::Flying;
	if (bNow && !bFlying)
	{
		Shot++;
		Who.Reset();
		WhoId.Reset();
		OutSide = R->Turns.SideIdx;
		if (G && G->Sides.IsValidIndex(R->Turns.SideIdx))
		{
			const int32 P = G->Hitter(G->Sides[R->Turns.SideIdx]);
			Who = G->Players.IsValidIndex(P) ? G->Players[P].Name : G->SideLabel(R->Turns.SideIdx);
			WhoId = FeedId(*G, P);
		}
		Club = R->Club;
		From = FeedLie(R->Lie);
		Hole = R->bRange || !R->Data->Holes.IsValidIndex(R->HoleIndex) ? 0 : R->Hole().Number;
		Stroke = R->bRange ? 0 : R->Strokes;
		bTheirs = R->Online.bRemoteShot;
	}
	auto Head = [&](const TCHAR* Type) {
		FFeedObj O;
		O.Str(TEXT("type"), Type).Num(TEXT("shot"), Shot).Str(TEXT("playerId"), WhoId).Str(TEXT("player"), Who).Raw(TEXT("hole"), Hole ? FFeedObj::N(Hole, 0) : TEXT("null"))
			.Raw(TEXT("stroke"), Stroke ? FFeedObj::N(Stroke, 0) : TEXT("null")).Str(TEXT("club"), Club).Str(TEXT("from"), From)
			.Bool(TEXT("putt"), From == TEXT("green")).Bool(TEXT("remote"), bTheirs)
			// (another computer's: its launch monitor's numbers aren't here)
			.Raw(TEXT("ball"), bTheirs ? FString(TEXT("null")) : FeedBall(R->LastShot)).Raw(TEXT("clubData"), bTheirs ? FString(TEXT("null")) : FeedClub(R->LastShot));
		return O;
	};
	if (bNow && !bFlying) Events.Add(Head(TEXT("shot")).Done());
	if (!bNow && bFlying && R->bHasRes)
	{
		const otg::ShotResult& Res = R->Res;
		const otg::Surface At = R->Course.SurfaceAt(Res.rest.x, Res.rest.z);
		Out = Res.result == "holed" ? TEXT("holed") : Res.result == "water" || (!R->bRange && At == otg::Surface::Water) ? TEXT("water")
			: !R->bRange && (Res.result == "oob" || At == otg::Surface::Oob || At == otg::Surface::None) ? TEXT("out") : TEXT("rest");
		FFeedObj O = Head(TEXT("result"));
		O.Str(TEXT("outcome"), Out).Num(TEXT("carryYd"), Res.carry * M_TO_YD, 1).Num(TEXT("totalYd"), Res.total * M_TO_YD, 1)
			.Num(TEXT("offlineYd"), Res.offline * M_TO_YD, 1).Num(TEXT("apexFt"), Res.apex * M_TO_FT, 1).Num(TEXT("flightSec"), Res.flightTime, 1)
			.Raw(TEXT("lie"), Out == TEXT("holed") || At == otg::Surface::None ? FString(TEXT("null")) : FFeedObj::Q(FeedLie(At)))
			.Raw(TEXT("toPinYd"), R->bRange || Out == TEXT("out") || Out == TEXT("water") ? FString(TEXT("null")) : FFeedObj::N(Out == TEXT("holed") ? 0 : Dist(Res.rest, R->Pin()) * M_TO_YD, 2));
		Events.Add(O.Done());
	}
	if (bNow && !bFlying) Out.Reset();
	bFlying = bNow;
	if (G && !R->RangeMode.Game.IsSet() && R->Data->Holes.IsValidIndex(R->HoleIndex)) WatchPlay(R, Events);
}

void FOTGRoundFeed::WatchPlay(const AOTGRound* R, TArray<FString>& Events)
{
	const FOTGGame* G = R->Turns.Game.Get();
	const FOTGHole& Now = R->Hole();
	auto Everyone = [&]() {
		TArray<FString> L;
		for (int32 s = 0; s < G->Sides.Num(); s++)
		{
			FFeedObj P;
			P.Str(TEXT("id"), FeedSideId(*G, s)).Str(TEXT("name"), G->SideLabel(s)).Str(TEXT("tee"), FeedTee(*G, s, R->TeeName));
			int32 Total = 0, ToPar = 0, Played = 0;
			for (int32 h = 0; h < G->Sides[s].Scores.Num() && h < R->Data->Holes.Num(); h++)
				if (const int32 X = G->Sides[s].Scores[h]; X > 0) { Total += X; ToPar += X - R->Data->Holes[h].Par; Played++; }
			L.Add(P.Num(TEXT("holesPlayed"), Played).Num(TEXT("total"), Total).Num(TEXT("toPar"), ToPar).Done());
		}
		return FeedList(L);
	};
	if (!bRound && !R->bPractice)
	{
		bRound = true;
		Course = R->Data->CourseName;
		Events.Add(FFeedObj().Str(TEXT("type"), TEXT("roundStart")).Str(TEXT("course"), Course).Str(TEXT("format"), G->F.Name).Str(TEXT("tee"), R->TeeName)
			.Num(TEXT("holes"), FMath::Max(0, FMath::Min(R->LastHole, R->Data->Holes.Num()) - R->FirstHole)).Bool(TEXT("resumed"), R->Setup_.bResume).Raw(TEXT("players"), Everyone()).Done());
	}

	// (a mulligan: always the last shot hit)
	const bool bFirstM = Mulligans.Num() != G->Sides.Num();
	if (bFirstM) Mulligans.SetNum(G->Sides.Num());
	for (int32 s = 0; s < G->Sides.Num(); s++)
	{
		const TArray<int32>& Is = G->Sides[s].Mulligans;
		if (Is == Mulligans[s]) continue;
		const int32 Were = Mulligans[s].IsValidIndex(R->HoleIndex) ? Mulligans[s][R->HoleIndex] : 0;
		if (!bFirstM && Is.IsValidIndex(R->HoleIndex) && Is[R->HoleIndex] > Were)
		{
			Events.Add(FFeedObj().Str(TEXT("type"), TEXT("mulligan")).Num(TEXT("shot"), Shot).Str(TEXT("playerId"), WhoId).Str(TEXT("player"), Who)
				.Num(TEXT("hole"), Now.Number).Num(TEXT("stroke"), R->Strokes + 1).Done());
			Turn.Reset();
		}
		Mulligans[s] = Is;
	}

	// (a score that wasn't there: that side's done with the hole. The first look at a round only notes them,
	// so one carried on with doesn't tell its old holes again)
	if (!R->bPractice)
	{
		const bool bFirst = Scores.Num() != G->Sides.Num();
		if (bFirst) Scores.SetNum(G->Sides.Num());
		for (int32 s = 0; s < G->Sides.Num(); s++)
		{
			const TArray<int32>& Is = G->Sides[s].Scores;
			if (Is == Scores[s]) continue;
			if (!bFirst)
				for (int32 h = 0; h < Is.Num(); h++)
					if (Is[h] > 0 && !(Scores[s].IsValidIndex(h) && Scores[s][h] > 0) && R->Data->Holes.IsValidIndex(h))
					{
						const FOTGHole& H = R->Data->Holes[h];
						// (how: the putts counted for them, holed, or finished from the menu. Another computer's
						// player: only that they're in)
						const bool bPicked = G->Sides[s].bPicked, bMine = s == OutSide, bGiven = DueStrokes >= 0 && bMine && !bPicked;
						const FString How = bPicked ? TEXT("pickedUp") : bGiven ? (R->AutoPutting() ? TEXT("autoPutt") : TEXT("gimme"))
							: bMine && Out == TEXT("holed") ? TEXT("holed") : R->Online.bOn && !R->Online.IsLocalSide(s) ? TEXT("other") : TEXT("finished");
						Events.Add(FFeedObj().Str(TEXT("type"), TEXT("hole")).Str(TEXT("playerId"), FeedSideId(*G, s)).Str(TEXT("player"), G->SideLabel(s)).Num(TEXT("hole"), H.Number).Num(TEXT("par"), H.Par)
							.Num(TEXT("strokes"), Is[h]).Num(TEXT("toPar"), Is[h] - H.Par).Str(TEXT("how"), How).Num(TEXT("puttsAdded"), bGiven ? Is[h] - DueStrokes : 0).Bool(TEXT("pickedUp"), bPicked).Done());
					}
			Scores[s] = Is;
		}
	}
	DueStrokes = R->bAutoPuttDue ? R->Strokes : -1;

	if (R->HoleIndex != HoleAt)
	{
		HoleAt = R->HoleIndex;
		Turn.Reset();
		Out.Reset();
		Events.Add(FFeedObj().Str(TEXT("type"), TEXT("holeStart")).Num(TEXT("hole"), Now.Number).Num(TEXT("par"), Now.Par).Num(TEXT("index"), Now.Index)
			.Num(TEXT("lengthYd"), Dist(R->TeeOf(Now, R->TeeName), R->Pin()) * M_TO_YD).Done());
	}
	if (R->Phase == AOTGRound::EPhase::Ready && !R->Ghost.Waiting() && G->Sides.IsValidIndex(R->Turns.SideIdx))
	{
		const int32 S = R->Turns.SideIdx, P = G->Hitter(G->Sides[S]);
		const FString T = FString::Printf(TEXT("%d|%d|%d|%d|%d"), HoleAt, S, P, R->Strokes, Shot);
		if (T != Turn)
		{
			Turn = T;
			Events.Add(FFeedObj().Str(TEXT("type"), TEXT("turn")).Str(TEXT("playerId"), FeedId(*G, P)).Str(TEXT("player"), G->Players.IsValidIndex(P) ? G->Players[P].Name : G->SideLabel(S))
				.Num(TEXT("hole"), Now.Number).Num(TEXT("stroke"), R->Strokes + 1).Done());
		}
	}
	if (bRound && !bEnded && R->Phase == AOTGRound::EPhase::Done)
	{
		bEnded = true;
		Events.Add(FFeedObj().Str(TEXT("type"), TEXT("roundEnd")).Str(TEXT("course"), Course).Bool(TEXT("finished"), true).Raw(TEXT("players"), Everyone()).Done());
	}
}

FString FOTGRoundFeed::State(AOTGRound* R)
{
	FFeedObj O;
	O.Str(TEXT("type"), TEXT("state"));
	if (!R || !R->Data) return O.Str(TEXT("screen"), TEXT("menu")).Done();
	if (R->IsHeld()) return O.Str(TEXT("screen"), TEXT("loading")).Done();
	if (R->Replay.bWatch) return O.Str(TEXT("screen"), TEXT("replay")).Done();
	const bool bGame = R->RangeMode.Game.IsSet(), bReady = R->Phase == AOTGRound::EPhase::Ready && !R->IsDriving() && !R->Ghost.Waiting() && !R->bPaused && !R->Replay.bOn;
	O.Str(TEXT("screen"), bGame ? TEXT("rangeGame") : R->bRange ? TEXT("range") : R->bMini ? TEXT("puttPutt") : R->bPractice ? TEXT("practice") : TEXT("round"));
	static const TCHAR* Phases[] = { TEXT("ready"), TEXT("flying"), TEXT("stopped"), TEXT("between"), TEXT("holeDone"), TEXT("roundDone") };
	O.Str(TEXT("phase"), R->Replay.bOn ? TEXT("replay") : Phases[int32(R->Phase)]);
	O.Bool(TEXT("ready"), bReady && R->Online.MayHit());
	O.Str(TEXT("course"), R->Data->CourseName).Str(TEXT("tee"), R->TeeName);

	const FString Name = Clubs[ClubIndex(R->Club)].Name;
	O.Raw(TEXT("club"), FFeedObj().Str(TEXT("code"), R->Club).Str(TEXT("name"), Name).Done());
	O.Str(TEXT("hand"), R->HitterLeftHanded() ? TEXT("left") : TEXT("right"));
	// (the lie of the ball waiting to be hit, or that's just stopped)
	const bool bLie = !R->bRange && !bGame && !R->bMini && (R->Phase == AOTGRound::EPhase::Ready || R->Phase == AOTGRound::EPhase::Resting);
	O.Raw(TEXT("lie"), bLie ? FFeedObj().Str(TEXT("code"), FeedLie(R->Lie)).Str(TEXT("name"), SurfaceDisplay(R->Lie)).Done() : FString(TEXT("null")));

	const bool bHole = !R->bRange && !bGame && R->Data->Holes.IsValidIndex(R->HoleIndex);
	double PinOff = NAN;
	if (bHole)
	{
		const FOTGHole& H = R->Hole();
		const otg::V3 P = R->Pin();
		O.Raw(TEXT("hole"), FFeedObj().Num(TEXT("number"), H.Number).Num(TEXT("par"), H.Par).Num(TEXT("index"), H.Index)
			.Num(TEXT("lengthYd"), Dist(R->TeeOf(H, R->TeeName), P) * M_TO_YD).Done());
		const bool bNext = R->Phase == AOTGRound::EPhase::Ready || R->Phase == AOTGRound::EPhase::Resting;
		O.Num(TEXT("stroke"), R->Strokes + (bNext ? 1 : 0));
		// (from where the ball was, while it's in the air)
		FFeedObj Pin;
		Pin.Num(TEXT("distanceYd"), R->DistToPin() * M_TO_YD, 2).Num(TEXT("elevationFt"), (P.y - R->Ball.y) * M_TO_FT, 1);
		double Plays = NAN;
		if (bReady && !R->bMini && !R->OnGreen())
			if (const FOTGCaddieAdvice& A = R->Caddie.Advise(); A.bOn && A.Kind == FOTGCaddieAdvice::EKind::Approach && A.PlaysM > 0) Plays = A.PlaysM * M_TO_YD;
		O.Raw(TEXT("pin"), Pin.Num(TEXT("playsLikeYd"), Plays).Done());
		PinOff = FMath::RadiansToDegrees(FMath::UnwindRadians(R->Heading - HeadingTo(R->Ball, P.x, P.z)));
	}
	// (the ground the ball's on, along the aim: as it is, whether or not sloped lies are on, and on the green too)
	FFeedObj Slope;
	if (bHole && !R->bMini && (R->Phase == AOTGRound::EPhase::Ready || R->Phase == AOTGRound::EPhase::Resting))
	{
		const otg::StanceSlope Sl = otg::StanceSlopeAt(R->Course, R->Ball.x, R->Ball.z, R->Heading, false);
		Slope.Num(TEXT("alongDeg"), Sl.uphillDeg, 1).Num(TEXT("acrossDeg"), Sl.aboveDeg, 1);
	}
	O.Raw(TEXT("slope"), Slope.S.IsEmpty() ? FString(TEXT("null")) : Slope.Done());
	if (!bHole) O.Raw(TEXT("hole"), TEXT("null")).Raw(TEXT("stroke"), TEXT("null")).Raw(TEXT("pin"), TEXT("null"));
	O.Raw(TEXT("aim"), FFeedObj().Num(TEXT("distanceYd"), R->AimDist * M_TO_YD, 1).Num(TEXT("offPinDeg"), PinOff, 1).Done());

	double Mps = 0, FromDeg = 0;
	R->HoleWind(Mps, FromDeg);
	const double Rel = Mps > 0 ? FMath::UnwindDegrees(FromDeg - FMath::RadiansToDegrees(R->Heading)) : 0;
	O.Raw(TEXT("wind"), FFeedObj().Num(TEXT("mph"), Mps * 2.23694).Num(TEXT("fromDeg"), Rel).Done());
	O.Raw(TEXT("weather"), FFeedObj().Str(TEXT("name"), R->Weather.Label).Num(TEXT("tempF"), R->Weather.TempC * 1.8 + 32).Num(TEXT("rainMm"), R->Weather.RainMm, 1).Done());

	// everyone's score (a team that plays one ball is one of them)
	const FOTGGame* G = bHole && !R->bPractice ? R->Turns.Game.Get() : nullptr;
	if (!G) return O.Raw(TEXT("format"), TEXT("null")).Raw(TEXT("holes"), TEXT("[]")).Raw(TEXT("players"), TEXT("[]")).Done();
	O.Str(TEXT("format"), G->F.Name);
	TArray<FString> Holes, Players;
	const int32 First = FMath::Max(0, R->FirstHole), End = FMath::Min(R->LastHole, R->Data->Holes.Num());
	for (int32 h = First; h < End; h++) Holes.Add(FFeedObj().Num(TEXT("number"), R->Data->Holes[h].Number).Num(TEXT("par"), R->Data->Holes[h].Par).Done());
	for (int32 s = 0; s < G->Sides.Num(); s++)
	{
		const FOTGSide& S = G->Sides[s];
		const bool bUp = s == R->Turns.SideIdx && R->Phase != AOTGRound::EPhase::Done;
		int32 Total = 0, ToPar = 0;
		TArray<FString> Card;
		for (int32 h = First; h < End; h++)
		{
			const int32 X = S.Scores.IsValidIndex(h) ? S.Scores[h] : -1;
			if (X > 0) { Total += X; ToPar += X - R->Data->Holes[h].Par; }
			Card.Add(X > 0 ? FString::FromInt(X) : FString(TEXT("null")));
		}
		Players.Add(FFeedObj().Str(TEXT("id"), FeedSideId(*G, s)).Str(TEXT("name"), G->SideLabel(s)).Str(TEXT("tee"), FeedTee(*G, s, R->TeeName))
			.Str(TEXT("hitterId"), FeedId(*G, G->Hitter(S))).Str(TEXT("hitter"), G->Players.IsValidIndex(G->Hitter(S)) ? G->Players[G->Hitter(S)].Name : FString())
			.Bool(TEXT("up"), bUp).Num(TEXT("strokesThisHole"), bUp ? R->Strokes : S.Strokes).Num(TEXT("total"), Total).Num(TEXT("toPar"), ToPar).Raw(TEXT("scores"), FeedList(Card)).Done());
	}
	return O.Raw(TEXT("holes"), FeedList(Holes)).Raw(TEXT("players"), FeedList(Players)).Done();
}

// ------------------------------------------------------------------ the connectors' (docs/connectors.md)

namespace
{
	const FString Null = TEXT("null");

	// Metres on the course to where that is on the earth: play.json's latitude and longitude are the middle of
	// its bounds, and a degree is as long as the course builder has it (lib/realdata.js localFrame). null: a
	// place the game made up
	FString ConnectorPlace(const UOTGCourseData* D, bool bReal, const otg::V3& P)
	{
		if (!bReal || (D->Latitude == 0 && D->Longitude == 0)) return Null;
		const double Rad = FMath::DegreesToRadians(D->Latitude);
		const double LatM = 111132.92 - 559.82 * FMath::Cos(2 * Rad), LonM = 111412.84 * FMath::Cos(Rad);
		return FFeedObj().Num(TEXT("Latitude"), D->Latitude + (P.z - (D->MinZ + D->MaxZ) / 2) / LatM, 8)
			.Num(TEXT("Longitude"), D->Longitude + (P.x - (D->MinX + D->MaxX) / 2) / LonM, 8)
			.Num(TEXT("ElevationMeters"), D->AltitudeM + P.y, 2).Done();
	}
	FString ConnectorSurface(otg::Surface S)
	{
		switch (S)
		{
		case otg::Surface::Tee: return TEXT("Tee");
		case otg::Surface::Fairway: return TEXT("Fairway");
		case otg::Surface::FirstCut: return TEXT("FirstCut");
		case otg::Surface::Rough: return TEXT("Rough");
		case otg::Surface::DeepRough: return TEXT("DeepRough");
		case otg::Surface::Native: return TEXT("Native");
		case otg::Surface::Fringe: return TEXT("Fringe");
		case otg::Surface::Green: return TEXT("Green");
		case otg::Surface::Sand: return TEXT("Sand");
		case otg::Surface::Path: return TEXT("Path");
		case otg::Surface::Water: return TEXT("Water");
		default: return TEXT("OutOfBounds");
		}
	}
	FString ConnectorText(const FString& S) { return S.IsEmpty() ? Null : FFeedObj::Q(S); }
}

void FOTGRoundConnector::Info(const AOTGRound* R, FString& Player, FString& Rest)
{
	const bool bGame = R->RangeMode.Game.IsSet(), bHole = !R->bRange && !bGame && R->Data->Holes.IsValidIndex(R->HoleIndex);
	const bool bReal = !R->bRange && !R->bMini;
	const FOTGGame* G = bHole ? R->Turns.Game.Get() : nullptr;
	FString Id, Name, Tee;
	if (G && G->Sides.IsValidIndex(R->Turns.SideIdx))
	{
		const int32 P = G->Hitter(G->Sides[R->Turns.SideIdx]);
		Id = FeedId(*G, P);
		if (G->Players.IsValidIndex(P)) { Name = G->Players[P].Name; Tee = G->Players[P].Tee; }
	}
	if (bHole && Tee.IsEmpty()) Tee = R->TeeName;
	auto At = [&](const otg::V3& P) { return ConnectorPlace(R->Data, bReal, P); };
	Player = TEXT(",") + FFeedObj().Str(TEXT("Surface"), ConnectorSurface(R->Lie)).Raw(TEXT("PlayerId"), ConnectorText(Id)).Raw(TEXT("DisplayName"), ConnectorText(Name)).S;
	double Up = NAN, Across = NAN;
	if (bHole && !R->bMini)
	{
		const otg::StanceSlope Sl = otg::StanceSlopeAt(R->Course, R->Ball.x, R->Ball.z, R->Heading, false);
		Up = Sl.uphillDeg;
		Across = Sl.aboveDeg;
	}
	Rest = TEXT(",") + FFeedObj().Raw(TEXT("RoundId"), ConnectorText(RoundId(R))).Raw(TEXT("CourseId"), ConnectorText(R->Data->CourseId))
		.Num(TEXT("HoleNumber"), bHole ? R->Hole().Number : NAN).Raw(TEXT("TeeId"), ConnectorText(Tee))
		.Raw(TEXT("PinPosition"), bHole ? At(R->Pin()) : Null).Raw(TEXT("BallPosition"), At(R->Ball)).Raw(TEXT("TargetPosition"), At(R->AimPoint()))
		.Num(TEXT("LieUpDownDeg"), Up, 1).Num(TEXT("LieLeftRightDeg"), Across, 1).Num(TEXT("StrokeNumber"), bHole ? R->Strokes + 1 : NAN).S;
}

FString FOTGRoundConnector::RoundId(const AOTGRound* R)
{
	// (when it began: kept with a round saved to finish later. Practice and the range have none)
	return R->History.bOn && !R->bRange && !R->bPractice ? R->History.Rec.Start.ToString(TEXT("%Y%m%d-%H%M%S")) : FString();
}

void FOTGRoundConnector::Watch(const AOTGRound* R, TArray<FString>& Results)
{
	if (R != Seen.Get() || Seen.IsStale())
	{
		*this = FOTGRoundConnector();
		Seen = R;
	}
	// (a replay flies the ball as a shot does: see FOTGRoundFeed)
	if (!R || !R->Data || R->IsHeld() || R->IsDriving() || R->Replay.bWatch || R->Replay.bOn) return;
	const FOTGGame* G = !R->bRange && !R->RangeMode.Game.IsSet() && R->Data->Holes.IsValidIndex(R->HoleIndex) ? R->Turns.Game.Get() : nullptr;
	const bool bNow = R->Phase == AOTGRound::EPhase::Flying;
	if (bNow && !bFlying)
	{
		Side = R->Turns.SideIdx;
		Hole = R->HoleIndex;
		Stroke = R->Strokes;
		bTheirs = R->Online.bRemoteShot;
		PlayerId = G && G->Sides.IsValidIndex(Side) ? FeedId(*G, G->Hitter(G->Sides[Side])) : FString();
	}
	// (back to Ready at once: taken back while it flew)
	if (!bNow && bFlying && R->bHasRes && !bTheirs && R->Phase != AOTGRound::EPhase::Ready)
	{
		const otg::ShotResult& Res = R->Res;
		const bool bHoled = Res.result == "holed", bMon = R->LastShot.Source == TEXT("launch-monitor") && R->LastShot.ShotNumber >= 0;
		const otg::Surface On = Res.result == "water" ? otg::Surface::Water : Res.result == "oob" ? otg::Surface::Oob : R->Course.SurfaceAt(Res.rest.x, Res.rest.z);
		FFeedObj O;
		O.Num(TEXT("Code"), 203).Str(TEXT("Message"), TEXT("Shot Result")).Num(TEXT("ShotNumber"), bMon ? R->LastShot.ShotNumber : NAN)
			.Raw(TEXT("RoundId"), ConnectorText(RoundId(R))).Raw(TEXT("PlayerId"), ConnectorText(PlayerId)).Num(TEXT("HoleNumber"), G ? R->Data->Holes[Hole].Number : NAN)
			.Raw(TEXT("EndPosition"), ConnectorPlace(R->Data, !R->bRange && !R->bMini, Res.rest)).Str(TEXT("EndSurface"), ConnectorSurface(bHoled ? otg::Surface::Green : On)).Bool(TEXT("Holed"), bHoled);
		if (G)
		{
			// (the putts auto-putt or a gimme is about to count - AOTGRound::AutoPutt - told now, so the hole's score is right)
			const int32 Left = R->bAutoPuttDue ? (R->AutoPutting() ? R->AutoPuttsFrom(Dist(R->Ball, R->Pin())) : 1) : 0;
			const int32 Total = Left ? FMath::Min(R->Strokes + Left, R->MaxStrokes()) : R->Strokes;
			const bool bIn = G->Sides.IsValidIndex(Side) && G->Sides[Side].Scores.IsValidIndex(Hole) && G->Sides[Side].Scores[Hole] > 0;
			O.Num(TEXT("PenaltyStrokes"), FMath::Clamp(R->Strokes - Stroke, 0, 2)).Num(TEXT("PuttsAdded"), Total - R->Strokes).Num(TEXT("HoleStrokes"), Total)
				.Bool(TEXT("HoleComplete"), Left > 0 || bIn || (R->bPractice && bHoled));
		}
		else O.Num(TEXT("PenaltyStrokes"), 0).Num(TEXT("PuttsAdded"), 0).Raw(TEXT("HoleStrokes"), Null).Bool(TEXT("HoleComplete"), false);
		Results.Add(O.Done());
	}
	bFlying = bNow;
}

bool FOTGRoundConnector::Ready(const AOTGRound* R)
{
	return R && R->Data && !R->IsHeld() && !R->IsDriving() && !R->Replay.bWatch && !R->Replay.bOn && R->Phase == AOTGRound::EPhase::Ready && !R->Ghost.Waiting() && R->Online.MayHit();
}
