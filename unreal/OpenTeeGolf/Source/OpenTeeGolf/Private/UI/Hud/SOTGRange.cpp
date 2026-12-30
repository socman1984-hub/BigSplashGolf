// See SOTGRange.h.

#include "UI/Hud/SOTGRange.h"
#include "Round/OTGPlayers.h"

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
	FString Offline(double Y) { return Side(Val(Y), *(FString(TEXT(" ")) + otg::units::DistanceUnit())); }
}

void SOTGRangePanel::Construct(const FArguments&)
{
	// (scrolled when taller than the room the HUD gives it, its bar outside the panel so the text
	// keeps its width; the empty room under it lets clicks through to the ground)
	static const FSlateRoundedBoxBrush Card(FLinearColor::White, 10.f);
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
					SNew(SBorder).Padding(FMargin(16, 12)).BorderImage(&Card).BorderBackgroundColor(FLinearColor(.012f, .029f, .023f, .88f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[SAssignNew(Summary, SVerticalBox)]
						+ SVerticalBox::Slot().AutoHeight()[SAssignNew(Body, SVerticalBox)]
						+ SVerticalBox::Slot().AutoHeight()[SAssignNew(Coaching, SVerticalBox)]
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

	void AddStat(SHorizontalBox& Row, const FString& Name, const FString& Value, FLinearColor Colour = Ink)
	{
		if (Row.NumSlots())
			Row.AddSlot().AutoWidth().Padding(0, 4)[SNew(SBox).WidthOverride(1)[Box(SNullWidget::NullWidget, FMargin(0), ScoreRule)]];
		Row.AddSlot().FillWidth(1)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(Name, 12, Soft)]
			+ SVerticalBox::Slot().AutoHeight().Padding(3, 2, 3, 0)
			[
				SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
				.HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(Value, 22, Colour, "Bold")]
			]
		];
	}

	// Solo games share the same three columns. Keep longer distances and fractions inside their column.
	TSharedRef<SWidget> SoloScore(const FOTGTargetScore& G)
	{
		const FOTGTargetGame& R = G.Game;
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		if (R.IsClosest() || R.IsLong())
		{
			int32 Valid = 0;
			for (const auto& Ball : G.Balls) if (Ball.bCounts) ++Valid;
			AddStat(Row.Get(), R.IsLong() ? TEXT("Longest") : TEXT("Closest"), BestBall(G, 0), Gold);
			AddStat(Row.Get(), TEXT("Valid balls"), Whole(Valid));
			AddStat(Row.Get(), G.bNewBest ? TEXT("New best") : TEXT("Record"), G.BestM < 0 ? FString(TEXT("—")) : BallScore(R, G.BestM), G.bNewBest ? Gold : Ink);
		}
		else if (R.UsesTotals())
		{
			const int32 Points = PlayerPoints(G, 0);
			AddStat(Row.Get(), TEXT("Points"), Whole(Points), Gold);
			if (R.IsBocce())
			{
				AddStat(Row.Get(), TEXT("Play to"), Whole(R.PlayTo));
				AddStat(Row.Get(), TEXT("Closest"), BestBall(G, 0));
			}
			else
			{
				AddStat(Row.Get(), TEXT("To go"), Whole(21 - Points));
				AddStat(Row.Get(), TEXT("Shots left"), Whole(G.bOver ? 0 : R.Shots - G.Shot));
			}
		}
		else
		{
			FString Record = TEXT("Best score");
			if (R.IsLadder())
			{
				AddStat(Row.Get(), TEXT("Inside"), Progress(G.AllNear, G.AllBalls), Gold);
				AddStat(Row.Get(), TEXT("Goal"), Progress(R.Need, R.TotalShots()));
				Record = TEXT("Best in");
			}
			else if (R.IsScoring())
			{
				AddStat(Row.Get(), TEXT("Points"), Progress(G.Points, R.Need), Gold);
				AddStat(Row.Get(), TEXT("Passed"), Progress(G.Passed, 3));
				Record = TEXT("Best rounds");
			}
			else
			{
				AddStat(Row.Get(), TEXT("Points"), Whole(G.Points), Gold);
				if (R.IsKnock()) AddStat(Row.Get(), TEXT("Blocks down"), Progress(G.Down, G.Blocks));
				else if (R.UsesTargets()) AddStat(Row.Get(), R.Kind == TEXT("boats") ? FString(TEXT("Boats sunk")) : G.CountLabel(), Whole(G.Down));
				else
				{
					int32 Bullseyes = 0;
					for (int32 Shot : G.Each) if (Shot == otg::range::RingPoints[0]) ++Bullseyes;
					AddStat(Row.Get(), TEXT("Bullseyes"), Whole(Bullseyes));
				}
			}
			AddStat(Row.Get(), G.bNewBest ? FString(TEXT("New best")) : Record, G.Best > 0 ? Whole(G.Best) : FString(TEXT("—")), G.bNewBest ? Gold : Ink);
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

void SOTGRangePanel::ResetCard()
{
	Summary->ClearChildren();
	Body->ClearChildren();
	Coaching->ClearChildren();
	Body->SetVisibility(bShowDetails ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
}

void SOTGRangePanel::AddHeader(const TSharedRef<SWidget>& Content)
{
	Summary->AddSlot().AutoHeight().Padding(0, 2, 0, 12)[Content];
	Summary->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(1)[Box(SNullWidget::NullWidget, FMargin(0), ScoreRule)]];
}

void SOTGRangePanel::AddFooter(const FString& Label, const FString& Value, FLinearColor Colour)
{
	Summary->AddSlot().AutoHeight().Padding(0, 10, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Label, 13, Soft)]
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(10, 0)
		[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)[Text(Value, 14, Colour, "Bold")]]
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
}

// The title, turn and moving target distance already appear by the club.
bool SOTGRangePanel::ShowGameScore(const FOTGTargetScore& G)
{
	const FOTGTargetGame& R = G.Game;
	AddHeader(R.NumPlayers() > 1 ? PlayerScores(G) : SoloScore(G));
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
	AddFooter(TEXT("Last shot"), Result, bSuccess ? Green : Ink);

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
	const TSharedPtr<SWidget>& Coach, bool bHideNumbers, const TSharedPtr<SWidget>& Analysis)
{
	ResetCard();
	if (Game)
	{
		if (!ShowGameScore(*Game) || Shots.IsEmpty()) return;
	}
	else
	{
		// Keep coaching controls independent of Details. A drill can suppress all shot numbers.
		if (Coach) Coaching->AddSlot().AutoHeight()[Coach.ToSharedRef()];
		if (bHideNumbers) return;
		const FOTGRangeShot* Shot = Shots.IsEmpty() ? nullptr : &Shots.Last();
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		const FString Empty = TEXT("—");
		AddStat(Row.Get(), TEXT("Carry"), Shot ? Yd(Shot->CarryYd) : Empty, Gold);
		AddStat(Row.Get(), TEXT("Total"), Shot ? Yd(Shot->TotalYd) : Empty);
		AddStat(Row.Get(), TEXT("Offline"), Shot ? Offline(Shot->OfflineYd) : Empty);
		AddHeader(Row);
		if (!Shot)
		{
			bShowDetails = false;
			if (Analysis)
			{
				Body->SetVisibility(EVisibility::Collapsed);
				AddFooter(TEXT("Ready"), ClubName, Ink);
				Body->AddSlot().AutoHeight()[Analysis.ToSharedRef()];
			}
			else Summary->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 0)
				[Text(TEXT("Space for a test shot  ·  T for controls"), 13, Soft)];
			return;
		}
		AddFooter(TEXT("Last shot"), Shot->ClubName, Ink);
	}
	const FOTGRangeShot& L = Shots.Last();
	if (Game) Body->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(FString::Printf(TEXT("Last shot  ·  %s"), *L.ClubName), 15, Soft, "Bold")];
	TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
	TArray<TPair<FString, FString>> Cells = {
		{ TEXT("Carry"), Yd(L.CarryYd) }, { TEXT("Total"), Yd(L.TotalYd) }, { TEXT("Offline"), Offline(L.OfflineYd) },
		{ TEXT("Ball speed"), otg::units::Speed(L.Mph, 1) }, { TEXT("Launch"), FString::Printf(TEXT("%.1f°"), L.Launch) }, { TEXT("Apex"), otg::units::Height(L.ApexFt / FtPerM) },
		{ TEXT("Spin"), L.EarlySpin >= 0 ? Whole(L.EarlySpin) + TEXT(" first\n") + Whole(L.Spin) + TEXT(" final") : Whole(L.Spin) + TEXT(" rpm") }, { TEXT("Spin axis"), Side(L.Axis, TEXT("°"), 1) }, { TEXT("Direction"), Side(L.Direction, TEXT("°"), 1) },
	};
	if (L.LmCarryYd >= 0) Cells.Add({ TEXT("Monitor's carry"), Yd(L.LmCarryYd) });
	const int32 First = Game ? 0 : 3; // The driving range already shows the first three above.
	for (int32 i = First; i < Cells.Num(); i++)
	{
		Grid->AddSlot(i % 3, (i - First) / 3).Padding(0, 0, 14, 8)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Cells[i].Key, 11, Soft)]
			+ SVerticalBox::Slot().AutoHeight()[Text(Cells[i].Value, i < 3 ? 20 : 16, i < 3 ? Gold : Ink, "Bold")]
		];
	}
	Body->AddSlot().AutoHeight().Padding(0, Game ? 0 : 14, 0, 0)[Grid];

	if (Analysis && !Game) Body->AddSlot().AutoHeight()[Analysis.ToSharedRef()];
	// the club in hand's shots
	TArray<const FOTGRangeShot*> Mine;
	for (int32 i = Shots.Num() - 1; i >= 0; i--) if (Shots[i].Club == Club) Mine.Add(&Shots[i]);
	Body->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Text(TEXT("Current club history"), 12, Soft)];
	Body->AddSlot().AutoHeight().Padding(0, 2, 0, 4)[Text(FString::Printf(TEXT("%s  ·  %d shot%s"), *ClubName, Mine.Num(), Mine.Num() == 1 ? TEXT("") : TEXT("s")), 15, Soft, "Bold")];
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

// Putt-putt uses the round's recorded holes. A live stroke belongs in the total
// only until the side has a final score for this hole.
void SOTGRangePanel::ShowMini(const FOTGGame& Game, int32 Side, int32 Hole, int32 Strokes, int32 Limit,
	const TArray<FOTGStanding>& Rows, const FString& Note)
{
	ResetCard();
	if (!Game.Sides.IsValidIndex(Side) || !Game.Holes.IsValidIndex(Hole)) return;
	const FOTGSide& Active = Game.Sides[Side];
	const bool bFinished = Active.Scores[Hole] > 0;
	const int32 Current = bFinished ? Active.Scores[Hole] : Strokes;
	if (Game.Single())
	{
		int32 Done = 0, Total = bFinished ? 0 : Strokes, ToPar = 0;
		for (int32 H = 0; H < Game.Holes.Num(); ++H)
		{
			if (Active.Scores[H] <= 0) continue;
			++Done;
			Total += Active.Scores[H];
			ToPar += Active.Scores[H] - Game.Holes[H].Par;
		}
		const FString Relative = !Done ? FString(TEXT("—")) : ToPar == 0 ? FString(TEXT("E")) : FString::Printf(TEXT("%+d"), ToPar);
		TSharedRef<SHorizontalBox> Stats = SNew(SHorizontalBox);
		AddStat(Stats.Get(), TEXT("This hole"), Whole(Current), Gold);
		AddStat(Stats.Get(), TEXT("Total"), Whole(Total));
		AddStat(Stats.Get(), TEXT("To par"), Relative, ToPar < 0 ? Green : Ink);
		AddHeader(Stats);
		AddFooter(TEXT("Completed"), Progress(Done, Game.Holes.Num()) + TEXT(" holes"), Ink);
	}
	else
	{
		// Preserve the format's own ranking, including team games, matches and ties.
		TSharedRef<SVerticalBox> Leaders = SNew(SVerticalBox);
		Leaders->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Text(Game.F.Name, 12, Soft)];
		static const FSlateRoundedBoxBrush Dot(FLinearColor::White, 6.f);
		for (const FOTGStanding& Entry : Rows)
		{
			const FText Name = FText::FromString(Entry.Name);
			Leaders->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
				[SNew(SBox).WidthOverride(11).HeightOverride(11)[SNew(SBorder).BorderImage(&Dot).BorderBackgroundColor(Entry.Colour).Padding(0)]]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[SNew(STextBlock).Font(Font(14, "Bold")).ColorAndOpacity(Ink).Text(Name).ToolTipText(Name)
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis).Clipping(EWidgetClipping::ClipToBounds)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)[Text(Entry.Sub, 12, Soft)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Entry.Value, 15, Entry.Sort == Rows[0].Sort ? Gold : Ink, "Bold")]
			];
		}
		if (!Note.IsEmpty()) Leaders->AddSlot().AutoHeight().Padding(0, 5, 0, 0)
			[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Soft).Text(FText::FromString(Note)).AutoWrapText(true)];
		AddHeader(Leaders);
		AddFooter(TEXT("This hole"), FString::Printf(TEXT("%d stroke%s"), Current, Current == 1 ? TEXT("") : TEXT("s")), Ink);
	}

	// Nine holes fit on a single line. Show posted scores only, as on the full scorecard.
	TSharedRef<SGridPanel> Table = SNew(SGridPanel).FillColumn(0, 1.f);
	Table->AddSlot(0, 0)[Text(TEXT("Hole"), 12, Soft)];
	Table->AddSlot(0, 1)[Text(TEXT("Par"), 12, Soft)];
	for (int32 H = 0; H < Game.Holes.Num(); ++H)
	{
		Table->AddSlot(H + 1, 0).Padding(0, 0, 0, 4)
			[SNew(SBox).WidthOverride(25).HAlign(HAlign_Center)[Text(Whole(H + 1), 12, H == Hole ? Gold : Soft, "Bold")]];
		Table->AddSlot(H + 1, 1).HAlign(HAlign_Center)[Text(Whole(Game.Holes[H].Par), 12, Soft)];
	}
	for (int32 I = 0; I < Game.Sides.Num(); ++I)
	{
		const FOTGSide& Player = Game.Sides[I];
		const FText Name = FText::FromString(Game.Single() ? FString(TEXT("Score")) : Player.Name);
		Table->AddSlot(0, I + 2).Padding(0, 6, 4, 0)
			[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(I == Side ? Gold : Ink).Text(Name).ToolTipText(Name)
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis).Clipping(EWidgetClipping::ClipToBounds)];
		for (int32 H = 0; H < Game.Holes.Num(); ++H)
		{
			const int32 Score = Player.Scores[H];
			Table->AddSlot(H + 1, I + 2).HAlign(HAlign_Center).Padding(0, 6, 0, 0)
				[Text(Score > 0 ? Whole(Score) : FString(TEXT("–")), 12, Score <= 0 ? Soft : Score < Game.Holes[H].Par ? Green : Ink, "Bold")];
		}
	}
	Body->AddSlot().AutoHeight().Padding(0, 14, 0, 10)[Table];
	Body->AddSlot().AutoHeight()[Text(FString::Printf(TEXT("Maximum %d strokes per hole"), Limit), 12, Soft)];
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UI/Hud/SOTGCoach.h"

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
	// Driving range: changing clubs keeps the last shot's club and updates the history.
	Shots.Last().CarryYd = 120;
	Shots.Last().OfflineYd = -4;
	Shots.Last().Club = TEXT("GW");
	Card->Show(Shots, TEXT("8i"), TEXT("8 Iron"));
	Toggle.Reset();
	const FString Range = Visible(Card.Get());
	TestTrue(TEXT("Range summary"), Range.Contains(TEXT("Carry")) && Range.Contains(TEXT("Total")) && Range.Contains(TEXT("Offline")) && Range.Contains(TEXT("Gap Wedge")));
	TestFalse(TEXT("No launch data until expanded"), Range.Contains(TEXT("Launch")));
	if (!TestTrue(TEXT("Range Details"), Toggle.IsValid())) return false;
	Press();
	TestTrue(TEXT("Range details show shot and club"), Visible(Card.Get()).Contains(TEXT("Launch")) && Visible(Card.Get()).Contains(TEXT("8 Iron")));
	Card->Show(Shots, TEXT("GW"), TEXT("Gap Wedge"));
	TestTrue(TEXT("Club history updates while open"), Visible(Card.Get()).Contains(TEXT("Avg")));
	const TSharedRef<SWidget> Coach = Text(TEXT("Coach feedback"), 12, Ink);
	Card->Show(Shots, TEXT("GW"), TEXT("Gap Wedge"), nullptr, Coach, true);
	TestEqual(TEXT("Coach withholds numbers"), Visible(Card.Get()), FString(TEXT("Coach feedback")));
	Card->Show(Shots, TEXT("GW"), TEXT("Gap Wedge"), nullptr, Coach);
	Visible(Card.Get());
	Press();
	TestTrue(TEXT("Coach remains visible"), Visible(Card.Get()).Contains(TEXT("Coach feedback")));
	FOTGCoachView View;
	View.Mode = TEXT("coach");
	View.bHasLast = true;
	View.Answer = TEXT("Live answer");
	View.Headline = TEXT("Swing analysis");
	TSharedPtr<SWidget> Analysis;
	const TSharedRef<SWidget> Feedback = otg::coachui::Make(View, Analysis);
	Card->Show(Shots, TEXT("GW"), TEXT("Gap Wedge"), nullptr, Feedback, false, Analysis);
	const FString Closed = Visible(Card.Get());
	TestTrue(TEXT("Direct coach answers remain visible"), Closed.Contains(TEXT("Live answer")));
	TestFalse(TEXT("Swing report starts closed"), Closed.Contains(TEXT("Swing analysis")));
	Press();
	const FString Report = Visible(Card.Get());
	TestTrue(TEXT("Details offers analysis and history"), Report.Contains(TEXT("Swing analysis")) && Report.Contains(TEXT("Avg")));
	Press();
	Card->Show({}, TEXT("GW"), TEXT("Gap Wedge"));
	TestFalse(TEXT("Empty range resets last shot"), Visible(Card.Get()).Contains(TEXT("Last shot")));

	TArray<FOTGHoleInfo> Holes;
	Holes.Init({ 3, 0 }, 9);
	FOTGGamePlayer Alex, Sam;
	Alex.Name = TEXT("Alex");
	Sam.Name = TEXT("Sam");
	Alex.Colour = Gold;
	Sam.Colour = Green;
	FOTGGame Mini({ Alex }, TEXT("stroke"), false, Holes);
	Mini.Sides[0].Scores[0] = 2;
	Card->ShowMini(Mini, 0, 1, 1, 6, {}, {});
	Toggle.Reset();
	const FString Live = Visible(Card.Get());
	TestTrue(TEXT("Live stroke counts only toward total"), Live.Contains(TEXT("This hole1Total3To par-1")) && Live.Contains(TEXT("1/9 holes")));
	TestFalse(TEXT("Hole history starts closed"), Live.Contains(TEXT("Maximum")));
	if (!TestTrue(TEXT("Putt-putt Details"), Toggle.IsValid())) return false;
	Press();
	Mini.Sides[0].Scores[1] = 4;
	Card->ShowMini(Mini, 0, 1, 4, 6, {}, {});
	const FString Posted = Visible(Card.Get());
	TestTrue(TEXT("Posted score replaces live strokes"), Posted.Contains(TEXT("This hole4Total6To parE")) && Posted.Contains(TEXT("2/9 holes")));
	TestTrue(TEXT("Hole history remains open"), Posted.Contains(TEXT("Maximum 6 strokes")) && Posted.Contains(TEXT("Score24")));
	Press();
	FOTGGame Together({ Alex, Sam }, TEXT("stroke"), false, Holes);
	Together.Sides[0].Scores[0] = 3;
	Together.Sides[1].Scores[0] = 2;
	FString Note;
	const TArray<FOTGStanding> Rows = Together.Standings(Note);
	Card->ShowMini(Together, 0, 1, 2, 6, Rows, Note);
	const FString Players = Visible(Card.Get());
	TestTrue(TEXT("Putt-putt preserves standings"), Players.Contains(TEXT("Sam")) && Players.Find(TEXT("Sam")) < Players.Find(TEXT("Alex")));
	TestTrue(TEXT("Putt-putt shows active strokes"), Players.Contains(TEXT("This hole2 strokes")));
	return true;
}
#endif
