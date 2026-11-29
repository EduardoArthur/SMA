#include "SnakeSaveGame.h"

#include "Kismet/GameplayStatics.h"

USnakeSaveGame* USnakeSaveGame::LoadOrCreate(const FString& SlotName)
{
	if (UGameplayStatics::DoesSaveGameExist(SlotName, 0))
	{
		if (USnakeSaveGame* Existing = Cast<USnakeSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, 0)))
		{
			return Existing;
		}
	}
	return NewObject<USnakeSaveGame>();
}

bool USnakeSaveGame::SaveToSlot(const FString& SlotName)
{
	return UGameplayStatics::SaveGameToSlot(this, SlotName, 0);
}

bool USnakeSaveGame::RecordBestScore(int32 Score)
{
	if (Score <= BestScore)
	{
		return false;
	}
	BestScore = Score;
	return true;
}

void USnakeSaveGame::SetMusicVolume(float Volume)
{
	if (FMath::IsFinite(Volume))
	{
		MusicVolume = FMath::Clamp(Volume, 0.0f, 1.0f);
	}
}

void USnakeSaveGame::SetSfxVolume(float Volume)
{
	if (FMath::IsFinite(Volume))
	{
		SfxVolume = FMath::Clamp(Volume, 0.0f, 1.0f);
	}
}
