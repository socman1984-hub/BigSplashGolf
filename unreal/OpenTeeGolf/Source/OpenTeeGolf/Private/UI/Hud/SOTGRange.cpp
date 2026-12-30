// See SOTGRange.h.

#include "UI/Hud/SOTGRange.h"

#include "UI/OTGUi.h"
#include "UI/OTGUnits.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SScrollBar.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/SBoxPanel.h"

using namespace otg::ui;

namespace
{
	constexpr int32 RowsShown = 8;
	FString Side(double V, const TCHAR* Unit, int32 Places = 0)
	{
		const double R = Places ? FMath::RoundToDouble(FMath::Abs(V) * 10) / 10 : FMath::RoundToDouble(FMath::Abs(V));
		if (R == 0) return FString::Printf(TEXT("0%s"), Unit);
		const TCHAR* Way = V > 0 ? TEXT("R") : TEXT("L");
		return Places ? FString::Printf(TEXT("%.1f%s %s"), R, Unit, Way) : FString::Printf(TEXT("%.0f%s %s"), R, Unit, Way);
	}
	FString Whole(double V) { return FText::AsNumber(FMath::RoundToInt(V)).ToString(); }
	// (the shots are kept in yards, feet and mph: shown in the player's units)
	constexpr double FtPerM = 3.2808399, YdPerM = 1.0936133;
	double Val(double Yards) { return otg::units::DistanceValue(Yards / YdPerM); }
	FString Yd(double Y) { return Whole(Val(Y)) + TEXT(" ") + otg::units::DistanceUnit(); }
}

void SOTGRangePanel::Construct(const FArguments&)
{
	// (scrolled when taller than the room the HUD gives it, its bar outside the panel so the text
	// keeps its width; the empty room under it lets clicks through to the ground)
	TSharedRef<SScrollBar> Bar = SNew(SScrollBar).Thickness(FVector2D(6, 6));
	ChildSlot
	[
		SNew(SHorizontalBox).Visibility(EVisibility::SelfHitTestInvisible)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(360)
			[
				SNew(SScrollBox).Visibility(EVisibility::SelfHitTestInvisible).ExternalScrollbar(Bar)
				+ SScrollBox::Slot()
				[
					SAssignNew(Frame, SBorder).Padding(FMargin(16, 12))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[SAssignNew(Summary, SVerticalBox)]
						+ SVerticalBox::Slot().AutoHeight()[SAssignNew(Body, SVerticalBox)]
					]
				]
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0, 0, 0)[Bar]
	];
	Show({}, FString(), FString());
}

FReply SOTGRangePanel::ToggleDetails()
{
	bShowDetails = !bShowDetails;
	Body->SetVisibility(bShowDetails ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
	return FReply::Handled();
}

namespace
{
	const FLinearColor ScoreRule(1, 1, 1, .16f);

	FString Progress(int32 Count, int32 Goal)
	{
		return FString::Printf(TEXT("%d/%d"), Count, Goal);
	}

	int32 PlayerPoints(const FOTGTargetScore& G, int32 Player)
	{
		return G.Totals.IsValidIndex(Player) ? G.Totals[Player] : 0;
	}

	FString BallScore(const FOTGTargetGame& R, double M)
	{
		if (!R.IsLong() && M <= 0) return TEXT("Holed");
		return !R.IsLong() && M < 20 ? otg::units::Short(M) : otg::units::Distance(M);
	}

	FString BestBall(const FOTGTargetScore& G, int32 Player)
	{
		const int32 Best = G.BestOf(Player);
		return Best < 0 ? FString(TEXT("—")) : BallScore(G.Game, G.Balls[Best].DistM);
	}

	// Solo games share the same three columns. Keep longer distances and fractions inside their column.
	TSharedRef<SWidget> SoloScore(const FOTGTargetScore& G)
	{
		const FOTGTargetGame& R = G.Game;
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		auto Stat = [&Row](const FString& Name, const FString& Value, FLinearColor Colour = Ink)
		{
			if (Row->NumSlots())
				Row->AddSlot().AutoWidth().Padding(0, 4)[SNew(SBox).WidthOverride(1)[Box(SNullWidget::NullWidget, FMargin(0), ScoreRule)]];
			Row->AddSlot().FillWidth(1)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Name, 12, Soft)]
				+ SVerticalBox::Slot().AutoHeight().Padding(3, 2, 3, 0)
				[
					SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
					.HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(Value, 22, Colour, "Bold")]
				]
			];
		};
		if (R.IsClosest() || R.IsLong())
		{
			int32 Valid = 0;
			for (const auto& Ball : G.Balls) if (Ball.bCounts) ++Valid;
			Stat(R.IsLong() ? TEXT("Longest") : TEXT("Closest"), BestBall(G, 0), Gold);
			Stat(TEXT("Valid balls"), Whole(Valid));
			Stat(G.bNewBest ? TEXT("New best") : TEXT("Record"), G.BestM < 0 ? FString(TEXT("—")) : BallScore(R, G.BestM), G.bNewBest ? Gold : Ink);
		}
		else if (R.UsesTotals())
		{
			const int32 Points = PlayerPoints(G, 0);
			Stat(TEXT("Points"), Whole(Points), Gold);
			if (R.IsBocce())
			{
				Stat(TEXT("Play to"), Whole(R.PlayTo));
				Stat(TEXT("Closest"), BestBall(G, 0));
			}
			else
			{
				Stat(TEXT("To go"), Whole(21 - Points));
				Stat(TEXT("Shots left"), Whole(G.bOver ? 0 : R.Shots - G.Shot));
			}
		}
		else
		{
			FString Record = TEXT("Best score");
			if (R.IsLadder())
			{
				Stat(TEXT("Inside"), Progress(G.AllNear, G.AllBalls), Gold);
				Stat(TEXT("Goal"), Progress(R.Need, R.TotalShots()));
				Record = TEXT("Best in");
			}
			else if (R.IsScoring())
			{
				Stat(TEXT("Points"), Progress(G.Points, R.Need), Gold);
				Stat(TEXT("Passed"), Progress(G.Passed, 3));
				Record = TEXT("Best rounds");
			}
			else
			{
				Stat(TEXT("Points"), Whole(G.Points), Gold);
				if (R.IsKnock()) Stat(TEXT("Blocks down"), Progress(G.Down, G.Blocks));
				else if (R.UsesTargets()) Stat(R.Kind == TEXT("boats") ? FString(TEXT("Boats sunk")) : G.CountLabel(), Whole(G.Down));
				else
				{
					int32 Bullseyes = 0;
					for (int32 Shot : G.Each) if (Shot == otg::range::RingPoints[0]) ++Bullseyes;
					Stat(TEXT("Bullseyes"), Whole(Bullseyes));
				}
			}
			Stat(G.bNewBest ? FString(TEXT("New best")) : Record, G.Best > 0 ? Whole(G.Best) : FString(TEXT("—")), G.bNewBest ? Gold : Ink);
		}
		return Row;
	}

	// Keep the standings on screen, even with the shot data folded away.
	TSharedRef<SWidget> PlayerScores(const FOTGTargetScore& G)
	{
		const FOTGTargetGame& R = G.Game;
		TArray<int32> Order;
		for (int32 P = 0; P < R.NumPlayers(); ++P) Order.Add(P);
		Order.StableSort([&G, &R](int32 A, int32 B)
		{
			if (R.UsesTotals() && PlayerPoints(G, A) != PlayerPoints(G, B)) return PlayerPoints(G, A) > PlayerPoints(G, B);
			if (R.IsTwentyOne()) return false;
			const int32 First = G.BestOf(A), Second = G.BestOf(B);
			return First >= 0 && (Second < 0 || G.Beats(G.Balls[First].DistM, G.Balls[Second].DistM));
		});
		TSharedRef<SGridPanel> Table = SNew(SGridPanel).FillColumn(1, 1.f);
		auto Cell = [&Table](int32 Column, int32 Row, const FString& Value, FLinearColor Colour = Soft, int32 Size = 12)
		{
			Table->AddSlot(Column, Row).Padding(12, 2, 0, 2).HAlign(HAlign_Right).VAlign(VAlign_Center)
				[Text(Value, Size, Colour, Size > 12 ? "Bold" : "Regular")];
		};
		Table->AddSlot(0, 0).ColumnSpan(2)[Text(TEXT("Player"), 12, Soft)];
		Cell(2, 0, R.IsTwentyOne() ? TEXT("To go") : TEXT("Balls"));
		Cell(3, 0, R.IsTwentyOne() ? TEXT("Points") : R.IsLong() ? TEXT("Longest") : TEXT("Closest"));
		if (R.IsBocce()) Cell(4, 0, FString::Printf(TEXT("Pts / %d"), R.PlayTo));
		static const FSlateRoundedBoxBrush Dot(FLinearColor::White, 6.f);
		const int32 Lead = G.Leader();
		for (int32 Index = 0; Index < Order.Num(); ++Index)
		{
			const int32 P = Order[Index], Row = Index + 1;
			const int32 Points = PlayerPoints(G, P);
			const bool bLeads = R.UsesTotals() ? Points > 0 && Points == PlayerPoints(G, Order[0]) : Lead >= 0 && G.BestOf(P) == Lead;
			const FLinearColor Colour = bLeads ? Gold : Ink;
			Table->AddSlot(0, Row).Padding(0, 0, 8, 0).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(11).HeightOverride(11)[SNew(SBorder).BorderImage(&Dot).BorderBackgroundColor(R.PlayerColour(P)).Padding(0)]
			];
			const FText Name = FText::FromString(R.PlayerName(P));
			Table->AddSlot(1, Row).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Font(14, "Bold")).ColorAndOpacity(Colour).Text(Name).ToolTipText(Name)
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis).Clipping(EWidgetClipping::ClipToBounds)
			];
			if (R.IsTwentyOne()) Cell(2, Row, Whole(21 - Points));
			else
			{
				int32 Hit = 0;
				for (const auto& Ball : G.Balls) if (Ball.Player == P) ++Hit;
				Cell(2, Row, Progress(Hit, R.Shots));
				Cell(3, Row, BestBall(G, P), Colour, R.IsBocce() ? 13 : 15);
			}
			if (R.UsesTotals()) Cell(R.IsBocce() ? 4 : 3, Row, Whole(Points), Colour, 16);
		}
		return Table;
	}

	FString FirstShotTip(const FOTGTargetGame& R)
	{
		if (R.Kind == TEXT("boats")) return TEXT("Smaller boats are worth more points.");
		if (R.Kind == TEXT("balloons")) return TEXT("Gold balloons score double.");
		if (R.Kind == TEXT("hoops")) return TEXT("Smaller hoops are worth more points.");
		if (R.IsKnock()) return TEXT("Hit the blocks on the fly for double points.");
		if (R.IsTwentyOne()) return TEXT("Go over 21 and you’re back to 11.");
		if (R.IsBocce() || (R.IsClosest() && R.bGreenOnly)) return TEXT("Only balls on the green count.");
		if (R.IsClosest()) return TEXT("Closest to the pin wins.");
		if (R.IsLong()) return R.GridYd > 0 ? TEXT("Finish inside the grid to score.") : TEXT("Longest drive wins.");
		if (R.IsLadder()) return R.bWhereStops ? TEXT("Finish inside the gold ring.") : TEXT("Land inside the gold ring.");
		if (R.IsScoring()) return FString::Printf(TEXT("Pass 3 rounds in %d tries or fewer."), R.GoalTries);
		return R.bWhereStops ? TEXT("Score where the ball stops.") : TEXT("Score where the ball lands.");
	}

	FString LastResult(const FOTGTargetScore& G, bool& bSuccess)
	{
		bSuccess = false;
		if (G.bCounting) return TEXT("Counting…");
		if (G.Game.TakesTurns())
		{
			const auto& Ball = G.Balls.Last();
			bSuccess = Ball.bCounts;
			if (G.Game.IsTwentyOne())
			{
				// Exactly 21 stores the ring's value as a distance from the ten-point centre.
				const int32 Ring = otg::range::RingPoints[0] - FMath::RoundToInt(Ball.DistM);
				return bSuccess ? FString::Printf(TEXT("%d-pt ring"), Ring) : FString(TEXT("Miss"));
			}
			return bSuccess ? BallScore(G.Game, Ball.DistM) : FString(TEXT("No score"));
		}
		const int32 Last = G.Each.Last();
		bSuccess = Last > 0;
		if (G.Game.IsLadder()) return bSuccess ? TEXT("Inside") : TEXT("Outside");
		if (!Last) return TEXT("Miss");
		return FString::Printf(TEXT("+%d pt%s"), Last, Last == 1 ? TEXT("") : TEXT("s"));
	}
}

// The title, turn and moving target distance already appear by the club.
bool SOTGRangePanel::ShowGameScore(const FOTGTargetScore& G)
{
	const FOTGTargetGame& R = G.Game;
	static const FSlateRoundedBoxBrush Card(FLinearColor::White, 10.f);
	Frame->SetBorderImage(&Card);
	Frame->SetBorderBackgroundColor(FLinearColor(.012f, .029f, .023f, .88f));
	Summary->AddSlot().AutoHeight().Padding(0, 2, 0, 12)[R.NumPlayers() > 1 ? PlayerScores(G) : SoloScore(G)];
	Summary->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(1)[Box(SNullWidget::NullWidget, FMargin(0), ScoreRule)]];
	// Range shots may belong to an earlier game. Don't show them before the first result.
	if (R.TakesTurns() ? G.Balls.IsEmpty() : G.Each.IsEmpty())
	{
		if (G.End == 1 && G.AllBalls == 0) bShowDetails = false;
		Summary->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 0)
		[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Soft).Text(FText::FromString(FirstShotTip(R))).WrapTextAt(325).Justification(ETextJustify::Center)];
		return false;
	}
	bool bSuccess;
	const FString Result = LastResult(G, bSuccess);
	Summary->AddSlot().AutoHeight().Padding(0, 10, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("Last shot"), 13, Soft)]
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(10, 0)
		[Text(Result, 14, bSuccess ? Green : Ink, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SButton).ButtonStyle(&ButtonStyle(false)).ContentPadding(FMargin(12, 6))
			.IsFocusable(false).OnClicked(this, &SOTGRangePanel::ToggleDetails)
			[
				SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink)
				.Text_Lambda([this]() { return FText::FromString(bShowDetails ? TEXT("Hide details") : TEXT("Details  +")); })
			]
		]
	];

	if (!G.Each.IsEmpty())
	{
		Body->AddSlot().AutoHeight().Padding(0, 14, 0, 5)[Text(R.IsLadder() ? TEXT("This set") : TEXT("Points per shot"), 12, Soft)];
		TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
		for (int32 I = 0; I < G.Each.Num(); ++I)
		{
			const int32 Points = G.Each[I];
			const FString Value = G.bCounting && I == G.Each.Num() - 1 ? FString(TEXT("…"))
				: R.IsLadder() ? FString(Points ? TEXT("In") : TEXT("Out")) : Whole(Points);
			Row->AddSlot()[Box(Text(Value, 12, Points ? Gold : Soft, "Bold"), FMargin(7, 3), FLinearColor(1, 1, 1, .08f))];
		}
		Body->AddSlot().AutoHeight()[Row];
	}
	FString Rules;
	if (R.IsScoring())
	{
		Rules = FString::Printf(TEXT("%s within %s for %d points or %s for %d. Pass 3 rounds in %d tries or fewer."),
			R.bWhereStops ? TEXT("Finish") : TEXT("Land"), *otg::units::Short(R.NearFt * .3048), R.NearPts,
			*otg::units::Short(R.WideFt * .3048), R.WidePts, R.GoalTries);
	}
	else if (R.IsTwentyOne()) Rules = TEXT("Rings score 10, 5, 3 or 1. Go over 21 and you’re back to 11.");
	else if (R.IsKnock()) Rules = TEXT("Each block scores 10, double on the fly. Clear the structure for 50 more.");
	else if (R.Kind == TEXT("balloons")) Rules = TEXT("Higher and farther balloons score more. Gold scores double.");
	else if (R.Kind == TEXT("hoops")) Rules = TEXT("Smaller and farther hoops score more.");
	else if (R.IsBocce()) Rules = TEXT("Only balls on the green count. Each ball closer than your opponent’s best scores a point.");
	else if (!R.UsesTargets()) Rules = R.Describe();
	if (R.NumPlayers() > 1 && !R.UsesTotals() && G.BestM >= 0)
		Rules += TEXT("  ·  Record ") + BallScore(R, G.BestM);
	if (!Rules.IsEmpty())
		Body->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Soft).AutoWrapText(true).Text(FText::FromString(Rules))];
	Body->AddSlot().AutoHeight().Padding(0, 12, 0, 12)[SNew(SBox).HeightOverride(1)[Box(SNullWidget::NullWidget, FMargin(0), ScoreRule)]];
	return true;
}

void SOTGRangePanel::Show(const TArray<FOTGRangeShot>& Shots, const FString& Club, const FString& ClubName, const FOTGTargetScore* Game,
	const TSharedPtr<SWidget>& Coach, bool bHideNumbers)
{
	Summary->ClearChildren();
	Body->ClearChildren();
	if (Game)
	{
		const bool bHasResult = ShowGameScore(*Game);
		Body->SetVisibility(bShowDetails ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
		if (!bHasResult || Shots.IsEmpty()) return;
	}
	else
	{
		Frame->SetBorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"));
		Frame->SetBorderBackgroundColor(Panel);
		Body->SetVisibility(EVisibility::SelfHitTestInvisible);
		if (Coach && bHideNumbers && Shots.Num())
		{
			Body->AddSlot().AutoHeight()[Coach.ToSharedRef()];
			return;
		}
		if (Shots.IsEmpty())
		{
			Body->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("Driving range"), 15, Soft, "Bold")];
			Body->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("Hit a ball with your launch monitor, or press T for the test shot panel (Space for a quick one). Each shot's numbers show here, with your recent shots and averages for the club in hand.")))
				.Font(Font(13)).ColorAndOpacity(Ink).AutoWrapText(true)];
			if (Coach) Body->AddSlot().AutoHeight()[Coach.ToSharedRef()];
			return;
		}
	}
	Body->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(FString::Printf(TEXT("Last shot  ·  %s"), *Shots.Last().ClubName), 15, Soft, "Bold")];
	const FOTGRangeShot& L = Shots.Last();
	TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
	TArray<TPair<FString, FString>> Cells = {
		{ TEXT("Carry"), Yd(L.CarryYd) }, { TEXT("Total"), Yd(L.TotalYd) }, { TEXT("Offline"), Side(Val(L.OfflineYd), *(FString(TEXT(" ")) + otg::units::DistanceUnit())) },
		{ TEXT("Ball speed"), otg::units::Speed(L.Mph, 1) }, { TEXT("Launch"), FString::Printf(TEXT("%.1f°"), L.Launch) }, { TEXT("Apex"), otg::units::Height(L.ApexFt / FtPerM) },
		{ TEXT("Spin"), L.EarlySpin >= 0 ? Whole(L.EarlySpin) + TEXT(" first\n") + Whole(L.Spin) + TEXT(" final") : Whole(L.Spin) + TEXT(" rpm") }, { TEXT("Spin axis"), Side(L.Axis, TEXT("°"), 1) }, { TEXT("Direction"), Side(L.Direction, TEXT("°"), 1) },
	};
	if (L.LmCarryYd >= 0) Cells.Add({ TEXT("Monitor's carry"), Yd(L.LmCarryYd) });
	for (int32 i = 0; i < Cells.Num(); i++)
	{
		Grid->AddSlot(i % 3, i / 3).Padding(0, 0, 14, 8)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Cells[i].Key, 11, Soft)]
			+ SVerticalBox::Slot().AutoHeight()[Text(Cells[i].Value, i < 3 ? 20 : 16, i < 3 ? Gold : Ink, "Bold")]
		];
	}
	Body->AddSlot().AutoHeight()[Grid];

	// the coach's part, in place of the club's shots
	if (Coach && !Game)
	{
		Body->AddSlot().AutoHeight()[Coach.ToSharedRef()];
		return;
	}
	// the club in hand's shots
	TArray<const FOTGRangeShot*> Mine;
	for (int32 i = Shots.Num() - 1; i >= 0; i--) if (Shots[i].Club == Club) Mine.Add(&Shots[i]);
	if (Game) Body->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Text(TEXT("Current club history"), 12, Soft)];
	Body->AddSlot().AutoHeight().Padding(0, Game ? 2 : 8, 0, 4)[Text(FString::Printf(TEXT("%s  ·  %d shot%s"), *ClubName, Mine.Num(), Mine.Num() == 1 ? TEXT("") : TEXT("s")), 15, Soft, "Bold")];
	if (!Mine.Num())
	{
		Body->AddSlot().AutoHeight()[Text(TEXT("No shots with this club yet"), 13, Soft)];
		return;
	}
	TSharedRef<SGridPanel> Table = SNew(SGridPanel).FillColumn(0, 0.6f);
	const TCHAR* Head[] = { TEXT("#"), TEXT("Carry"), TEXT("Total"), TEXT("Offline"), TEXT("Speed"), TEXT("Spin") };
	for (int32 c = 0; c < UE_ARRAY_COUNT(Head); c++) Table->AddSlot(c, 0).Padding(0, 0, 10, 3)[Text(Head[c], 11, Soft)];
	auto Row = [&](int32 R, const FString& Label, const FOTGRangeShot& S, const FLinearColor& Colour, const char* Weight) {
		const FString V[] = { Label, Whole(Val(S.CarryYd)), Whole(Val(S.TotalYd)), Side(Val(S.OfflineYd), TEXT("")), Whole(otg::units::SpeedValue(S.Mph)), Whole(S.Spin) };
		for (int32 c = 0; c < UE_ARRAY_COUNT(V); c++) Table->AddSlot(c, R).Padding(0, 1, 10, 1)[Text(V[c], 13, Colour, Weight)];
	};
	for (int32 i = 0; i < FMath::Min(RowsShown, Mine.Num()); i++) Row(i + 1, FString::FromInt(Mine.Num() - i), *Mine[i], i == 0 ? Ink : Soft, "Regular");
	// the averages (all of this club's shots), and how wide they spread
	FOTGRangeShot A;
	double Lo = 1e9, Hi = -1e9;
	for (const FOTGRangeShot* S : Mine)
	{
		A.CarryYd += S->CarryYd; A.TotalYd += S->TotalYd; A.OfflineYd += S->OfflineYd; A.Mph += S->Mph; A.Spin += S->Spin;
		A.Launch += S->Launch; A.ApexFt += S->ApexFt;
		Lo = FMath::Min(Lo, S->OfflineYd); Hi = FMath::Max(Hi, S->OfflineYd);
	}
	const double K = 1.0 / Mine.Num();
	A.CarryYd *= K; A.TotalYd *= K; A.OfflineYd *= K; A.Mph *= K; A.Spin *= K; A.Launch *= K; A.ApexFt *= K;
	Row(FMath::Min(RowsShown, Mine.Num()) + 1, TEXT("Avg"), A, Gold, "Bold");
	Body->AddSlot().AutoHeight()[Table];
	if (Mine.Num() > 1)
		Body->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
		[
			Text(FString::Printf(TEXT("Launch %.1f°  ·  apex %s  ·  spread %s"), A.Launch, *otg::units::Height(A.ApexFt / FtPerM), *Yd(Hi - Lo)), 12, Soft)
		];
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGBoatScoreTest, "OpenTeeGolf.UI.BoatScore",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGBoatScoreTest::RunTest(const FString&)
{
	TSharedRef<SOTGRangePanel> Card = SNew(SOTGRangePanel);
	FOTGTargetScore Game;
	Game.Game.Kind = TEXT("boats");
	Game.Each = { 0, 0, 20, 0 };
	Game.Shot = 4;
	Game.Down = 1;
	Game.Points = 20;
	TArray<FOTGRangeShot> Shots;
	Shots.AddDefaulted(4);
	Shots.Last().ClubName = TEXT("Gap Wedge");
	auto Refresh = [&]() { Card->Show(Shots, TEXT("8i"), TEXT("8 Iron"), &Game); };
	TSharedPtr<SWidget> Toggle;
	TFunction<FString(SWidget&)> Visible = [&](SWidget& Widget) -> FString
	{
		if (!Widget.GetVisibility().IsVisible()) return {};
		if (Widget.GetType() == TEXT("SButton")) Toggle = Widget.AsShared();
		if (Widget.GetType() == TEXT("STextBlock")) return static_cast<STextBlock&>(Widget).GetText().ToString();
		FString Words;
		Widget.GetChildren()->ForEachWidget([&](SWidget& Child) { Words += Visible(Child); });
		return Words;
	};
	auto Press = [&]()
	{
		const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
		Toggle->OnKeyDown(Toggle->GetCachedGeometry(), Enter);
		Toggle->OnKeyUp(Toggle->GetCachedGeometry(), Enter);
	};
	Refresh();
	const FString Compact = Visible(Card.Get());
	TestTrue(TEXT("Last shot shows a miss"), Compact.Contains(TEXT("Miss")));
	TestFalse(TEXT("Numbers start hidden"), Compact.Contains(TEXT("Carry")));
	if (!TestTrue(TEXT("Details button"), Toggle.IsValid())) return false;
	Press();
	TestTrue(TEXT("Expands the last shot"), Visible(Card.Get()).Contains(TEXT("Gap Wedge")));
	Game.TargetYards++;
	Refresh();
	TestTrue(TEXT("Stays expanded when the boat moves"), Visible(Card.Get()).Contains(TEXT("8 Iron")));
	Press();
	TestEqual(TEXT("Collapses back to the score"), Visible(Card.Get()), Compact);
	Game.Each.Reset();
	Refresh();
	TestFalse(TEXT("No result from the previous game"), Visible(Card.Get()).Contains(TEXT("Last shot")));
	for (const FString& Kind : TArray<FString>{ TEXT("targets"), TEXT("knock"), TEXT("balloons"), TEXT("hoops"),
		TEXT("approach"), TEXT("scoring"), TEXT("closest"), TEXT("long"), TEXT("bocce"), TEXT("twentyone") })
	{
		Game = FOTGTargetScore();
		Game.Game.Kind = Kind;
		Refresh();
		TestFalse(Kind + TEXT(" starts fresh"), Visible(Card.Get()).Contains(TEXT("Gap Wedge")));
		Game.Shot = 1;
		if (Game.Game.TakesTurns())
		{
			Game.Balls.AddDefaulted();
			Game.Balls.Last().DistM = 5;
			Game.Totals = { 5, 9 };
		}
		else Game.Each.Add(1);
		Toggle.Reset();
		Refresh();
		const FString SummaryText = Visible(Card.Get());
		TestFalse(Kind + TEXT(" hides shot data"), SummaryText.Contains(TEXT("Carry")));
		if (!TestTrue(Kind + TEXT(" has Details"), Toggle.IsValid())) return false;
		Press();
		TestTrue(Kind + TEXT(" opens history"), Visible(Card.Get()).Contains(TEXT("Current club history")));
		Refresh();
		TestTrue(Kind + TEXT(" stays open"), Visible(Card.Get()).Contains(TEXT("Carry")));
		Press();
		TestEqual(Kind + TEXT(" collapses"), Visible(Card.Get()), SummaryText);
		if (Game.Game.IsKnock())
		{
			Game.bCounting = true;
			Refresh();
			TestTrue(TEXT("Blocks still falling"), Visible(Card.Get()).Contains(TEXT("Counting")));
		}
		if (Game.Game.IsLadder()) TestTrue(TEXT("Ladder result"), SummaryText.Contains(TEXT("Last shotInside")));
		if (Game.Game.IsTwentyOne()) TestTrue(TEXT("Ring value"), SummaryText.Contains(TEXT("5-pt ring")));
		if (!Game.Game.TakesTurns()) continue;
		Game.Game.Players.Add({ TEXT("Alex") });
		Game.Game.Players.Add({ TEXT("Sam") });
		Refresh();
		const FString Standings = Visible(Card.Get());
		TestTrue(Kind + TEXT(" shows both players"), Standings.Contains(TEXT("Alex")) && Standings.Contains(TEXT("Sam")));
		TestTrue(Kind + TEXT(" leader first"), (Standings.Find(TEXT("Sam")) < Standings.Find(TEXT("Alex"))) == Game.Game.UsesTotals());
		Game.Balls.Last().bCounts = false;
		Refresh();
		TestTrue(Kind + TEXT(" invalid shot"), Visible(Card.Get()).Contains(Game.Game.IsTwentyOne() ? TEXT("Miss") : TEXT("No score")));
	}
	return true;
}
#endif
