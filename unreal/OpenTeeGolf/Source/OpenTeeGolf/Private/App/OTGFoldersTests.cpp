#if WITH_DEV_AUTOMATION_TESTS
#include "App/OTGFolders.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGLocalFolderTest, "OpenTeeGolf.App.LocalFolder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGLocalFolderTest::RunTest(const FString&)
{
	IFileManager& Files = IFileManager::Get();
	const FString Local = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("LocalFolderTest"));
	const FString New = FPaths::Combine(Local, TEXT("Big Splash Golf")), Old = FPaths::Combine(Local, TEXT("OpenTeeGolf"));
	Files.DeleteDirectory(*Local, false, true);
	TestEqual(TEXT("A new player gets the new name"), otg::folders::LocalIn(Local), New);
	Files.MakeDirectory(*Old, true);
	TestEqual(TEXT("An empty old folder doesn't count"), otg::folders::LocalIn(Local), New);
	Files.MakeDirectory(*(Old / TEXT("Saved")), true);
	TestEqual(TEXT("A player from before keeps the old folder"), otg::folders::LocalIn(Local), Old);
	Files.MakeDirectory(*New, true);
	TestEqual(TEXT("An empty new folder doesn't hide the old one"), otg::folders::LocalIn(Local), Old);
	Files.MakeDirectory(*(New / TEXT("Saved")), true);
	TestEqual(TEXT("Once in use, the new one stays in use"), otg::folders::LocalIn(Local), New);
	Files.DeleteDirectory(*Local, false, true);
	return true;
}
#endif
