#include "../SnakeAudioDirector.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Sound/SoundWave.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeAudioAssetTest, "SnakeMigration.Audio.Assets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSnakeAudioAssetTest::RunTest(const FString& Parameters)
{
	TSet<FString> UniquePaths;
	for (int32 Index = 0; Index < static_cast<int32>(ESnakeAudioCue::Count); ++Index)
	{
		const FString Path = USnakeAudioDirector::AssetPath(static_cast<ESnakeAudioCue>(Index));
		UniquePaths.Add(Path);
		USoundWave* Wave = LoadObject<USoundWave>(nullptr, *Path);
		if (TestNotNull(FString::Printf(TEXT("Imported SoundWave %s"), *Path), Wave))
		{
			TestTrue(FString::Printf(TEXT("Positive duration for %s"), *Path),
				FMath::IsFinite(Wave->GetDuration()) && Wave->GetDuration() > 0.0f);
		}
	}
	TestEqual(TEXT("All fourteen approved assets have separate paths"), UniquePaths.Num(), 14);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeAudioPolicyTest, "SnakeMigration.Audio.Policy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSnakeAudioPolicyTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Ordinary Game Over selects its jingle"),
		USnakeAudioDirector::SelectOutcomeJingle(false, false) == ESnakeAudioCue::GameOver);
	TestTrue(TEXT("New best takes priority over ordinary Game Over"),
		USnakeAudioDirector::SelectOutcomeJingle(false, true) == ESnakeAudioCue::NewBest);
	TestTrue(TEXT("Perfect takes priority over ordinary Game Over"),
		USnakeAudioDirector::SelectOutcomeJingle(true, false) == ESnakeAudioCue::Perfect);
	TestTrue(TEXT("Perfect takes priority over new best"),
		USnakeAudioDirector::SelectOutcomeJingle(true, true) == ESnakeAudioCue::Perfect);
	TestEqual(TEXT("Music starts at its natural pitch"), USnakeAudioDirector::MusicPitchForSpeed(7.0f), 1.0f);
	TestEqual(TEXT("Music pitch increases linearly as speed rises"), USnakeAudioDirector::MusicPitchForSpeed(11.0f), 1.04f);
	TestEqual(TEXT("Music pitch reaches 1.08 at the speed cap"), USnakeAudioDirector::MusicPitchForSpeed(15.0f), 1.08f);
	TestEqual(TEXT("Higher rates cannot exceed the pitch cap"), USnakeAudioDirector::MusicPitchForSpeed(100.0f), 1.08f);
	TestEqual(TEXT("Lower rates cannot lower the default pitch"), USnakeAudioDirector::MusicPitchForSpeed(0.0f), 1.0f);
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
