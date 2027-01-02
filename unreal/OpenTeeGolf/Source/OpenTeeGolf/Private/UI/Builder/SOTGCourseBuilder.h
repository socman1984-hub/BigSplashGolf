// Making a course in the game (the menu's "Course builder" page), as the web version's course builder
// does it, through the course helper (UOTGHelperSubsystem):
//
//  - SOTGWorldMap: a map of the world to find a course on - OpenStreetMap's map or the aerial
//    photos (tiles fetched and kept by the helper), dragged and zoomed with the mouse, every golf
//    course mapped in OpenStreetMap a dot (gold: built already), a click picks one
//  - SOTGCourseBuilder: the map, a search, and the course picked: what's mapped there (holes, greens,
//    fairways ...; which set of holes on a club with more than one), its name, then Build - the map
//    data, heights and aerial photos downloaded and the course built, then exported to the game's
//    courses folder - with how far it is; then Play. A course already in the game is edited or
//    brought up to date from the Play page (SOTGMainMenu::EditLink), not here.
//  - Other players' versions of the course picked, to get one instead of building it (SOTGCourseBuilderShared.cpp;
//    not out yet: App/OTGSharedCourses.h)
//  - Shared courses: all of those in the library in one list (SOTGCourseBuilderBrowse.cpp)
//  - Two views of the same page: numbered steps, one at a time (SOTGCourseBuilderSteps.cpp), and Classic, everything
//    in one column as it was before them. Both are made of the same parts, so a change to one reaches the other
//
#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"
#include "App/OTGBlockedNames.h"
#include "App/OTGSharedCourses.h"
#include "UI/Builder/SOTGWorldMap.h"

class SBox;
class SVerticalBox;
class STextBlock;
class SEditableTextBox;
class UOTGHelperSubsystem;
class FJsonObject;
class UTexture2D;
struct FSlateBrush;

class SOTGCourseBuilder : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGCourseBuilder) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	// (each frame, before the layout - not in Tick, which runs as it's drawn: panels made there
	// are drawn once unmeasured, piled on each other)
	EActiveTimerReturnType Pulse(double Time, float Dt);
	TFunction<void(const FString& CourseId)> OnReady;   // (a course built and exported: play it)
	TFunction<void(const FString& CourseId)> OnEdit;    // (a built course to edit)
	TFunction<void(bool bForests)> OnStudio;            // (the grass biomes and forests: SOTGStudio)
	TFunction<void()> OnHowTo;                          // (the menu's How to, on building a course)
	TFunction<void()> OnPhotosGuide;                    // (... and on building something from photos)
	void Refresh();
	// A course built here, picked on the map (from the Play page: a newer version of it is out)
	void Show(const FString& CourseId);
	// The list of every shared course, over the page (nothing happens without a library)
	void Browse(bool bOn);
	// The steps, or the classic view: kept in the settings
	void SetSteps(bool bOn);
	bool Steps() const { return bSteps; }
	// (the menus' style changed: the page made again in it)
	void Restyle() { AskWhat.Empty(); if (SearchBox.IsValid()) SearchWords = SearchBox->GetText().ToString(); Layout(); Rebuild(); }

private:
	struct FBuilt { FString Id, Name, Location; int64 OsmId = 0; bool bInGame = false; FString By; };   // (By: from the library, whose)
	UOTGHelperSubsystem* Helper() const;
	void Rebuild();
	TSharedRef<SWidget> PickedCard();
	TSharedRef<SWidget> JobCard();
	void Pick(int32 I, bool bFly);
	// the parts both views are made of
	void Layout();
	void ClassicLayout();
	TSharedRef<SWidget> MapSide();
	TSharedRef<SWidget> SearchRow();
	FString SearchSaid() const;
	TSharedRef<SWidget> FoundRows();
	void OpenLost();
	void CheckingLines(const TSharedRef<SVerticalBox>& V);
	void MappedLines(const TSharedRef<SVerticalBox>& V);
	void GroupPick(const TSharedRef<SVerticalBox>& V);
	void NamePart(const TSharedRef<SVerticalBox>& V);
	void LandPart(const TSharedRef<SVerticalBox>& V);
	void AreaSize(const TSharedRef<SVerticalBox>& V);
	// the steps (SOTGCourseBuilderSteps.cpp): 1 find, 2 check, 3 build, 4 make it better; 5, play, is the Play page.
	// Tools and Jobs are in the steps' place while they're open
	enum class EView : uint8 { Steps, Tools, Jobs };
	struct FPage;
	void StepsLayout();
	void RebuildSteps();
	TSharedRef<SWidget> StepBar();
	void GoStep(int32 N);
	bool CanStep(int32 N) const;
	int32 StartStep() const;        // (where the course picked begins)
	const FBuilt* Mine() const;     // (the course picked, built here by the player)
	bool Busy() const;              // (the course picked, in the queue or just sent to it)
	void FindPage(FPage& P);
	void CheckPage(FPage& P);
	void BuildPage(FPage& P);
	void BetterPage(FPage& P);
	void ToolsPage(FPage& P);
	TSharedRef<SWidget> JobStrip();
	void StepsTest();
	bool bSteps = true, bNameTyped = false, bPhotosOpen = false;
	int32 StepOn = 1;
	EView View = EView::Steps;
	double SentAt = 0;              // (Build pressed: until the queue has it)
	FString SearchWords, ScrollFor;
	TSharedPtr<SBox> Bar, MapPicture, SearchHome;
	int32 StepsAt = 0;
	double StepsWait = 0;
	// (one of the map key's switches: its dot and name, ticked when shown; a click turns it off or on)
	TSharedRef<SWidget> KeySwitch(const FString& Label, const FSlateBrush* Dot, float DotSize, bool SOTGWorldMap::* Flag);
	void LoadWorld();
	void LoadBuilt();
	void Search();
	void Check();
	void StartBuild();
	bool NameBad(FString* Owner = nullptr) const;   // (one the game doesn't use: App/OTGBlockedNames.h)
	otg::names::FPlace NamePlace() const;
	// Choosing what to build: the map on the aerial photos with a box round the course - what's in it
	// is built, a neighbouring course too - and how far the distant land reaches (Build opens it)
	void OpenArea();
	void CloseArea();
	bool bChoosing = false;
	SOTGWorldMap::FArea OwnArea;   // (the course's own, as the helper first gave it)
	bool bSurvey = false;          // (Claude to compare the course with photos once it's built: offered when it's done)
	TMap<FString, TSharedPtr<class SOTGClaudeStart>> Starts;   // (by course: kept as the page is made again)
	void ClaudeLine(const TSharedRef<SVerticalBox>& Into, const FString& CourseId, const FString& Name);
	// a course the map has no holes for, mapped by Claude from its aerial photo and looked at here before it's
	// built from that (SOTGCourseBuilderMapping.cpp; the helper's lib/mapping.js)
	struct FMapping
	{
		FString State, Picture, Error, Summary;   // (State: none, open, ready or built)
		bool bPreparing = false;
		int32 Greens = 0, Tees = 0, Fairways = 0, Bunkers = 0, Card = 0;
		struct FHole { int32 Number = 0, Par = 0, Yards = 0, Card = 0; FString Why; };
		TArray<FHole> Holes;
		TStrongObjectPtr<UTexture2D> Tex;
		TSharedPtr<FSlateBrush> Brush;
		bool Ready() const { return (State == TEXT("ready") || State == TEXT("built")) && Holes.Num() > 0; }
	} Mapping;
	int32 MappingSerial = 0;
	double MappingAt = 0;          // (when to ask how it stands again)
	bool bMappingAsk = false;      // (starting over: asked about first)
	TSharedPtr<class SOTGClaudeStart> MapStart;
	void MappingCall(const TCHAR* Verb, const TCHAR* What = TEXT(""), const TSharedPtr<FJsonObject>& Body = nullptr);
	void OpenMapping();
	void MappingBox(const TSharedRef<SVerticalBox>& V);
	void MakeMapStart();
	FString MappingSaid() const;
	void MappingHoles(const TSharedRef<SVerticalBox>& V);
	void MappingOver(const TSharedRef<SVerticalBox>& V);
	void ShowMapping();            // (its picture, as big as the page)
	bool bAreaChanged = false;     // (the player moved or resized the box)
	FString FarKm = TEXT("40");    // (km the distant land reaches: 10, 20, 40)
	FString LayerBefore;
	int32 CheckSerial = 0;         // (a newer look at what's mapped wins over one still coming)
	void JobDone(const struct FOTGHelperJob& Job);

	TSharedPtr<SOTGWorldMap> Map;
	TSharedPtr<SBox> Side, Lower;
	FString NameDraft, NameOwner;
	bool bNameBad = false;
	TSharedPtr<SEditableTextBox> SearchBox, NameBox;
	TArray<FOTGMapCourse> Courses;        // (the world's, then what a search found)
	TMap<int64, int32> ById;              // (osm id -> index in Courses)
	TArray<int32> Found;                  // (the last search's)
	int32 Picked = INDEX_NONE;
	TArray<int32> FoundWas;               // (the two as last shown: Rebuild)
	int32 PickedWas = INDEX_NONE;
	int32 WorldFrom = 0;
	bool bWorldDone = false, bWorldAsking = false;
	double NextWorld = 0;
	FString WorldError;      // (why the list isn't coming: the course helper's failure, shown until it answers)
	float WorldProgress = 0;
	int32 WorldSeeded = 0;   // (courses from the list that comes with the game)
	FString Status;
	// the course picked: what's mapped there
	TSharedPtr<FJsonObject> Checked;
	bool bChecking = false, bCheckFailed = false;
	double CheckStarted = 0;   // (when the look at what's mapped began: the seconds shown with its bar)
	FString Group;
	// the courses built (the helper's), and the ones the game has
	TArray<FBuilt> Built;
	// (the player's own before one from the library)
	void SetBuilt(FOTGMapCourse& M, const FBuilt& B) const;
	// other players' versions (SOTGCourseBuilderShared.cpp)
	UOTGSharedCourses* Lib() const;
	int32 SharedCount(const FOTGMapCourse& M) const;
	void SharedBox(const TSharedRef<SVerticalBox>& V, const FOTGMapCourse& M);
	TSharedRef<SWidget> VersionCard(const UOTGSharedCourses::FVersion& S, int32 On);
	TArray<int32> Nearby(int32 I) const;   // (others on the map within a kilometre: one course can be on it twice)
	void AskGet(const UOTGSharedCourses::FVersion& S, int32 On);
	void StartGet();
	bool TakesName(const FBuilt& B) const;   // (replaced by Want, it takes the name the library gave it since)
	void AskReport(const FString& Id);
	void MakeAsk();                        // (the question over the page, or none)
	TSharedPtr<SBox> Over;
	UOTGSharedCourses::FWant Want;
	FString AskWhat, AskName, AskWhy, AskWords, AskKind;   // (AskWhat: get, report or said)
	bool bAskBusy = false;
	FString SharedSaid, WantShown;         // (WantShown: a course to pick once it's on the map)
	bool bOlder = false;
	// all of the shared courses (SOTGCourseBuilderBrowse.cpp)
	struct FShared { int32 Index = INDEX_NONE; int64 Newest = 0; TArray<UOTGSharedCourses::FVersion> Versions; };   // (Index: in Courses)
	int32 SharedCourses() const;
	FString BrowseName(const FOTGMapCourse& M) const;
	FString BrowseSaid() const;
	void BrowseTick();
	void ReadBrowse();
	void AskPlace();
	void MakeBrowse();
	void FillBrowse(bool bTop = false);
	TSharedRef<SWidget> BrowseRow(const FShared& S);
	void SeeShared(int32 I);
	TSharedRef<SWidget> BrowseOffer();     // (the way to it, in the classic view)
	TSharedRef<SWidget> BrowseLine(const FShared& S);      // (the compact list's)
	TSharedRef<SWidget> BrowseMapLine(const FShared& S);   // (the list's beside the map)
	void BrowseOn(int32 I, bool bFly);     // (one picked on the page's map, index in Courses)
	bool BrowseTheirs(const FShared& S) const;
	TSharedPtr<SBox> BrowseBox, BrowseList, BrowseCard;
	TSharedPtr<SOTGWorldMap> BrowseWorld;  // (a map of the shared ones only)
	TArray<FOTGMapCourse> BrowseDots;      // (what it shows, as listed, and each one's index in Courses)
	TArray<int32> BrowseDotOf;
	int32 BrowsePicked = INDEX_NONE;
	bool bBrowseFit = true;                // (the map to be put round them all)
	FString BrowseView = TEXT("full");     // (full, compact or map: kept in the settings)
	TArray<FShared> SharedAll;             // (newest first)
	TMap<FGuid, int32> LibNumbers;            // (a course's number in the library -> index in Courses)
	int32 NumbersAt = 0, Unnamed = 0, BrowseFound = 0, BrowseMost = 40;
	int32 BrowseSeen = -1, BrowseOf = 0, BrowseBuilt = 0;   // (what the list was last made from)
	FString BrowseWords, BrowseSort = TEXT("new");
	TMap<FString, FString> Places;         // ("way/326388023" -> its town, kept between games)
	TSet<FString> PlacesAsked;
	bool bBrowse = false, bPlacesRead = false, bPlaceAsking = false;
	double PlaceAt = 0;
	int32 SharedSeen = -1;
	void SharedTest();                     // (-gettest: see there)
	int32 GetStep = 0;
	double GetAt = 0;
	// a build going on: export it when it's done
	FString ReadyId;
	FDelegateHandle JobHandle;
	FString JobShown;
	// a built course's aerial photos: every source's, scored, the one in use marked; a click on
	// another puts it in use and gets the course ready for the game again (SOTGCourseBuilderPhotos.cpp)
	struct FPhotoChoice
	{
		FString Provider, Name, Error, ThumbFile;
		float Aspect = 1;
		bool bScored = false, bInUse = false, bBest = false, bDownloaded = false, bNone = false;
		double Clarity = 0, Sharp = 0, Colour = 0, Total = 0;
		TStrongObjectPtr<UTexture2D> Tex;
		TSharedPtr<FSlateBrush> Brush;
	};
	TArray<FPhotoChoice> Photos;
	FString PhotosFor, PhotoPick, PhotoAttribution, PhotoBusy, PhotoStatus;
	bool bPhotosLoading = false, bPhotosFailed = false;
	void LoadPhotos(const FString& CourseId);
	void ReadPhotos(const TSharedPtr<FJsonObject>& O);
	void ChoosePhoto(const FString& Provider);
	TSharedRef<SWidget> PhotoPicker(const FString& CourseId, bool bInGame);
	// the player's own GeoTIFF heights, which a build uses where they cover the course: picked, listed
	// and removed (SOTGCourseBuilderTerrain.cpp). Covers: -1 not known, else whether it reaches the course picked
	struct FTerrainFile { FString Name, About, Error; int32 Covers = -1; };
	TArray<FTerrainFile> TerrainFiles;
	TSharedPtr<SBox> TerrainBox;
	FString TerrainStatus, TerrainAsk, TestTerrain;   // (TerrainAsk: the one about to be removed, asked about first)
	bool bTerrainBusy = false, bTerrainBad = false;
	int32 TerrainSerial = 0;
	void LoadTerrain();
	void PickTerrain();
	void AddTerrain(const FString& File);
	void RemoveTerrain(const FString& Name);
	void RebuildTerrain();
	// (-buildertest=<words>: search, pick the first, a screenshot; -buildertestbuild: build it too,
	// and quit when it's in the game; -buildertestarea: the box shown, made bigger, and looked at -
	// testing without the mouse)
	FString TestQuery;
	int32 TestStep = 0;
	double TestAt = 0;
	bool bTestBuild = false;
};
