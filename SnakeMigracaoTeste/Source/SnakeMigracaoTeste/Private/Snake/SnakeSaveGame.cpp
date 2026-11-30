#include "SnakeSaveGame.h"

#include "Kismet/GameplayStatics.h"

namespace
{
constexpr int32 LocalUserIndex = 0;
}

FSnakeSaveSettings USnakeSaveGame::LoadSettings(const FString& SlotName)
{
	const FSnakeSaveSettings Defaults;
	const USnakeSaveGame* Saved = Cast<USnakeSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, LocalUserIndex));
	if (!Saved)
	{
		return Defaults;
	}

	FSnakeSaveSettings Settings = Saved->SavedSettings;
	Settings.BestScore = FMath::Max(0, Settings.BestScore);
	Settings.MusicVolume = FMath::IsFinite(Settings.MusicVolume)
		? FMath::Clamp(Settings.MusicVolume, 0.0f, 1.0f) : Defaults.MusicVolume;
	Settings.SfxVolume = FMath::IsFinite(Settings.SfxVolume)
		? FMath::Clamp(Settings.SfxVolume, 0.0f, 1.0f) : Defaults.SfxVolume;
	return Settings;
}

bool USnakeSaveGame::SaveSettings(const FString& SlotName, const FSnakeSaveSettings& Settings)
{
	USnakeSaveGame* Saved = NewObject<USnakeSaveGame>();
	Saved->SavedSettings = Settings;
	return UGameplayStatics::SaveGameToSlot(Saved, SlotName, LocalUserIndex);
}
