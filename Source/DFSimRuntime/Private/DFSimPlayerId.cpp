// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimPlayerId.h"

#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"

namespace DFSimIdentity
{
	bool IsValidId(const FString& Id)
	{
		if (Id.IsEmpty() || Id.Len() > MaxLength)
		{
			return false;
		}
		for (const TCHAR Char : Id)
		{
			if (!FChar::IsAlnum(Char) && Char != TEXT('-') && Char != TEXT('_'))
			{
				return false;
			}
		}
		return true;
	}

	FString GetLocalId()
	{
		FString Id;
		if (FParse::Value(FCommandLine::Get(), TEXT("DFSimPlayerId="), Id) && IsValidId(Id))
		{
			return Id;
		}
		if (GConfig != nullptr && GConfig->GetString(TEXT("DFSim"), TEXT("PlayerId"), Id, GGameUserSettingsIni) && IsValidId(Id))
		{
			return Id;
		}
		Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
		if (GConfig != nullptr)
		{
			GConfig->SetString(TEXT("DFSim"), TEXT("PlayerId"), *Id, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		return Id;
	}

	FString MakeJoinURL(const FString& Address, const FString& Id)
	{
		return FString::Printf(TEXT("%s?%s=%s"), *Address, LoginOption, *Id);
	}

	FString MakeJoinURL(const FString& Address)
	{
		return MakeJoinURL(Address, GetLocalId());
	}

	FString IdFromURL(const FString& URL)
	{
		// The options start at the first '?', and the engine reads them only from there
		int32 Start = INDEX_NONE;
		if (!URL.FindChar(TEXT('?'), Start))
		{
			return FString();
		}
		const FString Id = UGameplayStatics::ParseOption(URL.Mid(Start), LoginOption);
		return IsValidId(Id) ? Id : FString();
	}
} // namespace DFSimIdentity
