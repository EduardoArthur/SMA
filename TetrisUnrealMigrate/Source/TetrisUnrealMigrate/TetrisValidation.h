#pragma once

#include "Containers/UnrealString.h"

#if UE_BUILD_DEVELOPMENT && !WITH_EDITOR

class ATetrisPlayerController;
class FTetrisMatch;

enum class ETetrisFixtureMode : uint8
{
	None,
	Smoke,
	Clear,
	TopOut
};

struct FTetrisValidation
{
	static ETetrisFixtureMode GetMode();
	static FString SelectSaveSlot();
	static void ConfigureVisibleFixture(FTetrisMatch& Match, ETetrisFixtureMode Mode);
	static void RunPackagedSmoke(ATetrisPlayerController& Controller);
	static void DiscardFixtureSave(const FTetrisMatch& Match);
};

#endif
