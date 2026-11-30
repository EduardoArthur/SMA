#include "SnakeAudioPresenter.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sound/SoundWave.h"

#if WITH_EDITORONLY_DATA
#include "EditorFramework/AssetImportData.h"
#include "Misc/SecureHash.h"
#endif

namespace SnakeAudioFixtures
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeAudioAssetsTest, "SnakeMigration.Audio.AssetBindings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSnakeAudioAssetsTest::RunTest(const FString& Parameters)
{
	const TCHAR* RequiredNames[] = {
		TEXT("jingle_game_over"), TEXT("jingle_new_best"), TEXT("jingle_perfect"), TEXT("music_garden_loop"),
		TEXT("sfx_bonk"), TEXT("sfx_chomp_a"), TEXT("sfx_chomp_b"), TEXT("sfx_chomp_c"), TEXT("sfx_gasp"),
		TEXT("sfx_milestone"), TEXT("sfx_pop"), TEXT("sfx_slide_down"), TEXT("sfx_speed_up"), TEXT("sfx_ui_click"),
	};
	TSet<FString> Missing;
	for (const TCHAR* Name : RequiredNames)
	{
		Missing.Add(Name);
	}
#if WITH_EDITORONLY_DATA
	FString SourceRoot;
	FParse::Value(FCommandLine::Get(), TEXT("SnakeAudioSourceRoot="), SourceRoot);
#endif
	const TConstArrayView<SnakeAudio::FSoundBinding> Bindings = SnakeAudio::SoundBindings();
	TestEqual(TEXT("The number of bound SoundWaves"), Bindings.Num(), static_cast<int32>(UE_ARRAY_COUNT(RequiredNames)));
	for (const SnakeAudio::FSoundBinding& Binding : Bindings)
	{
		const FString Name = FPaths::GetBaseFilename(Binding.ObjectPath);
		const FString Expected = FString::Printf(TEXT("/Game/Snake/Audio/%s.%s"), *Name, *Name);
		TestTrue(FString::Printf(TEXT("%s has the expected package and object name"), *Name), Expected == Binding.ObjectPath);
		TestEqual(FString::Printf(TEXT("%s occurs once in the approved wave list"), *Name), Missing.Remove(Name), 1);
		const USoundWave* Wave = LoadObject<USoundWave>(nullptr, Binding.ObjectPath);
		if (!TestTrue(FString::Printf(TEXT("%s loads as a SoundWave"), *Name), Wave != nullptr))
		{
			continue;
		}
		TestTrue(FString::Printf(TEXT("%s has audio channels"), *Name), Wave->NumChannels > 0);

#if WITH_EDITORONLY_DATA
		const UAssetImportData* Import = Wave->AssetImportData.Get();
		const FAssetImportInfo::FSourceFile* HashedSource = Import
			? Import->GetSourceData().SourceFiles.FindByPredicate([](const FAssetImportInfo::FSourceFile& Entry)
				{ return Entry.FileHash.IsValid(); })
			: nullptr;
		if (!HashedSource)
		{
			AddInfo(FString::Printf(TEXT("Snake audio import %s: editor source hash unavailable"), *Name));
		}
		else if (!SourceRoot.IsEmpty())
		{
			const TCHAR* Group = Name.StartsWith(TEXT("sfx_")) ? TEXT("sfx") : TEXT("music");
			const FString WavePath = FPaths::Combine(SourceRoot, TEXT("assets/audio"), Group, Name + TEXT(".wav"));
			const FMD5Hash SourceHash = FMD5Hash::HashFile(*WavePath);
			if (TestTrue(FString::Printf(TEXT("%s import hash matches the source WAV"), *Name),
				SourceHash.IsValid() && SourceHash == HashedSource->FileHash))
			{
				AddInfo(FString::Printf(TEXT("Snake audio import %s: source MD5 matches"), *Name));
			}
		}
#endif
	}
	TestTrue(TEXT("The binding table covers every approved asset"), Missing.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeAudioVariantsTest, "SnakeMigration.Audio.CueSelection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSnakeAudioVariantsTest::RunTest(const FString& Parameters)
{
	const FRandomStream First(42);
	const FRandomStream Second(42);
	TSet<FString> ChompVariants;
	for (int32 Sample = 0; Sample < 24; ++Sample)
	{
		const SnakeAudio::FSoundBinding* A = SnakeAudio::SelectSound(ESnakeAudioCue::Chomp, First);
		const SnakeAudio::FSoundBinding* B = SnakeAudio::SelectSound(ESnakeAudioCue::Chomp, Second);
		if (!TestTrue(TEXT("Chomp resolves to a wave and repeats under the same seed"),
			A && B && A == B && A->Cue == ESnakeAudioCue::Chomp))
		{
			return false;
		}
		ChompVariants.Add(FPaths::GetBaseFilename(A->ObjectPath));
	}
	TestTrue(TEXT("Chomp chooses the three authored variants"), ChompVariants.Num() == 3
		&& ChompVariants.Contains(TEXT("sfx_chomp_a")) && ChompVariants.Contains(TEXT("sfx_chomp_b"))
		&& ChompVariants.Contains(TEXT("sfx_chomp_c")));

	const auto CheckCue = [this, &First](ESnakeAudioCue Cue, const TCHAR* ExpectedName)
	{
		const SnakeAudio::FSoundBinding* Binding = SnakeAudio::SelectSound(Cue, First);
		TestTrue(FString::Printf(TEXT("The cue resolves to %s"), ExpectedName),
			Binding && Binding->Cue == Cue && FPaths::GetBaseFilename(Binding->ObjectPath) == ExpectedName);
	};
	CheckCue(ESnakeAudioCue::UiClick, TEXT("sfx_ui_click"));
	CheckCue(ESnakeAudioCue::Pop, TEXT("sfx_pop"));
	CheckCue(ESnakeAudioCue::SpeedUp, TEXT("sfx_speed_up"));
	CheckCue(ESnakeAudioCue::Gasp, TEXT("sfx_gasp"));
	CheckCue(ESnakeAudioCue::Milestone, TEXT("sfx_milestone"));
	CheckCue(ESnakeAudioCue::Bonk, TEXT("sfx_bonk"));
	CheckCue(ESnakeAudioCue::SlideDown, TEXT("sfx_slide_down"));
	CheckCue(ESnakeAudioCue::Music, TEXT("music_garden_loop"));
	CheckCue(ESnakeAudioCue::GameOver, TEXT("jingle_game_over"));
	CheckCue(ESnakeAudioCue::NewBest, TEXT("jingle_new_best"));
	CheckCue(ESnakeAudioCue::Perfect, TEXT("jingle_perfect"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeAudioPoolTest, "SnakeMigration.Audio.VoicePool",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSnakeAudioPoolTest::RunTest(const FString& Parameters)
{
	using ECue = ESnakeAudioCue;
	SnakeAudio::FVoiceState Voices[] = {
		{ECue::Chomp, true}, {ECue::UiClick, true}, {ECue::Pop, true}, {ECue::Milestone, true}, {ECue::UiClick, false},
	};
	TestEqual(TEXT("A full pool replaces the lowest priority voice"), SnakeAudio::SelectVoiceSlot(Voices, ECue::Bonk), 1);
	TestEqual(TEXT("A fifth slot is ignored"), SnakeAudio::SelectVoiceSlot(Voices, ECue::UiClick), INDEX_NONE);
	Voices[1] = {ECue::Chomp, true};
	Voices[2].bActive = false;
	TestEqual(TEXT("A third simultaneous chomp is refused despite a free slot"),
		SnakeAudio::SelectVoiceSlot(Voices, ECue::Chomp), INDEX_NONE);
	TestEqual(TEXT("A free slot takes precedence over evicting a low-priority effect"),
		SnakeAudio::SelectVoiceSlot(Voices, ECue::SlideDown), 2);

	SnakeAudio::FVoiceState EqualPriority[] = {
		{ECue::Bonk, true}, {ECue::Bonk, true}, {ECue::Bonk, true}, {ECue::Bonk, true},
	};
	TestEqual(TEXT("An incoming voice cannot replace an equal-priority voice"),
		SnakeAudio::SelectVoiceSlot(EqualPriority, ECue::SlideDown), INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeAudioMixTest, "SnakeMigration.Audio.MixAndResult",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSnakeAudioMixTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Music retains the -10 dB base level"), SnakeAudio::MusicGain(0.35f),
		0.35f * FMath::Pow(10.0f, -10.0f / 20.0f));
	TestEqual(TEXT("Effects retain the -4 dB base level plus the cue level"), SnakeAudio::EffectGain(0.65f, -12.0f),
		0.65f * FMath::Pow(10.0f, -16.0f / 20.0f));
	TestEqual(TEXT("The music threshold mutes the music group"), SnakeAudio::MusicGain(0.001f), 0.0f);
	TestEqual(TEXT("The effects threshold mutes the effects group"), SnakeAudio::EffectGain(0.0f, 0.0f), 0.0f);
	TestTrue(TEXT("Normal results select the ordinary jingle"),
		SnakeAudio::ResultJingle(false, false) == ESnakeAudioCue::GameOver);
	TestTrue(TEXT("A new best supersedes the ordinary jingle"),
		SnakeAudio::ResultJingle(false, true) == ESnakeAudioCue::NewBest);
	TestTrue(TEXT("A perfect result selects the Perfect jingle with or without a record"),
		SnakeAudio::ResultJingle(true, false) == ESnakeAudioCue::Perfect
		&& SnakeAudio::ResultJingle(true, true) == ESnakeAudioCue::Perfect);
	return true;
}
}

#endif
