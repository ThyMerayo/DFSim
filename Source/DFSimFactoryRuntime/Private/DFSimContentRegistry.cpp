// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimContentRegistry.h"

#if WITH_EDITOR

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Dom/JsonObject.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/Object.h"
#include "UObject/Package.h"

#include "DFSimContentAssets.h"

namespace
{
	constexpr int32 MaxId = 65535;

	// Names in the order of their ids
	TArray<TPair<FName, int32>> InIdOrder(const TMap<FName, int32>& Map)
	{
		TArray<TPair<FName, int32>> Entries;
		for (const TPair<FName, int32>& Entry : Map)
		{
			Entries.Add(Entry);
		}
		Entries.Sort([](const TPair<FName, int32>& A, const TPair<FName, int32>& B) { return A.Value < B.Value; });
		return Entries;
	}

	bool ReadEntries(const TSharedPtr<FJsonObject>& Root, const TCHAR* Field, TMap<FName, int32>& Out, FString& OutError)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Root->TryGetObjectField(Field, Object))
		{
			OutError = FString::Printf(TEXT("\"%s\" is missing"), Field);
			return false;
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : (*Object)->Values)
		{
			double Number = 0.0;
			if (!Entry.Value.IsValid() || !Entry.Value->TryGetNumber(Number))
			{
				OutError = FString::Printf(TEXT("\"%s\" in \"%s\" is not a number"), *Entry.Key, Field);
				return false;
			}
			Out.Add(FName(*Entry.Key), static_cast<int32>(Number));
		}
		return true;
	}

	bool ReadList(const TSharedPtr<FJsonObject>& Root, const TCHAR* Field, TArray<int32>& Out, FString& OutError)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!Root->TryGetArrayField(Field, List))
		{
			OutError = FString::Printf(TEXT("\"%s\" is missing"), Field);
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Value : *List)
		{
			double Number = 0.0;
			if (!Value.IsValid() || !Value->TryGetNumber(Number))
			{
				OutError = FString::Printf(TEXT("\"%s\" has an entry that is not a number"), Field);
				return false;
			}
			Out.Add(static_cast<int32>(Number));
		}
		return true;
	}

	void WriteEntries(const TSharedRef<TJsonWriter<>>& Writer, const TCHAR* Field, const TMap<FName, int32>& Map)
	{
		Writer->WriteObjectStart(Field);
		for (const TPair<FName, int32>& Entry : InIdOrder(Map))
		{
			Writer->WriteValue(Entry.Key.ToString(), Entry.Value);
		}
		Writer->WriteObjectEnd();
	}

	void WriteList(const TSharedRef<TJsonWriter<>>& Writer, const TCHAR* Field, TArray<int32> List)
	{
		List.Sort();
		Writer->WriteArrayStart(Field);
		for (const int32 Id : List)
		{
			Writer->WriteValue(Id);
		}
		Writer->WriteArrayEnd();
	}

	FString CheckKind(const TMap<FName, int32>& Names, const TArray<int32>& Retired, const TCHAR* Kind, FName Name, int32 Id)
	{
		if (Retired.Contains(Id))
		{
			return FString::Printf(TEXT("%s %s has id %d, which was retired and is never given again"), Kind, *Name.ToString(), Id);
		}
		const int32* Given = Names.Find(Name);
		if (Given == nullptr)
		{
			return FString::Printf(TEXT("%s %s is not in the registry; add \"%s\": <id> to it"), Kind, *Name.ToString(), *Name.ToString());
		}
		if (*Given != Id)
		{
			return FString::Printf(TEXT("%s %s has id %d but the registry gives it %d"), Kind, *Name.ToString(), Id, *Given);
		}
		return FString();
	}

	FString CheckIds(const TMap<FName, int32>& Names, const TArray<int32>& Retired, const TCHAR* Kind)
	{
		TMap<int32, FName> Seen;
		for (const TPair<FName, int32>& Entry : Names)
		{
			if (Entry.Value < 1 || Entry.Value > MaxId)
			{
				return FString::Printf(TEXT("%s %s has id %d, not 1 to %d"), Kind, *Entry.Key.ToString(), Entry.Value, MaxId);
			}
			if (const FName* Other = Seen.Find(Entry.Value))
			{
				return FString::Printf(TEXT("%s %s and %s have the same id, %d"), Kind, *Other->ToString(), *Entry.Key.ToString(), Entry.Value);
			}
			Seen.Add(Entry.Value, Entry.Key);
			if (Retired.Contains(Entry.Value))
			{
				return FString::Printf(TEXT("%s %s has id %d, which is also retired"), Kind, *Entry.Key.ToString(), Entry.Value);
			}
		}
		return FString();
	}

	int32 NextId(const TMap<FName, int32>& Names, const TArray<int32>& Retired)
	{
		int32 Highest = 0;
		for (const TPair<FName, int32>& Entry : Names)
		{
			Highest = FMath::Max(Highest, Entry.Value);
		}
		for (const int32 Id : Retired)
		{
			Highest = FMath::Max(Highest, Id);
		}
		return Highest + 1;
	}

	int32 Add(TMap<FName, int32>& Names, const TArray<int32>& Retired, const TCHAR* Kind, FName Name, FString& OutError)
	{
		if (const int32* Given = Names.Find(Name))
		{
			OutError = FString::Printf(TEXT("%s %s is already in the registry with id %d"), Kind, *Name.ToString(), *Given);
			return 0;
		}
		const int32 Id = NextId(Names, Retired);
		if (Id > MaxId)
		{
			OutError = FString::Printf(TEXT("there are no %s ids left"), Kind);
			return 0;
		}
		Names.Add(Name, Id);
		return Id;
	}

	int32 Retire(TMap<FName, int32>& Names, TArray<int32>& Retired, const TCHAR* Kind, FName Name, FString& OutError)
	{
		int32 Id = 0;
		if (!Names.RemoveAndCopyValue(Name, Id))
		{
			OutError = FString::Printf(TEXT("%s %s is not in the registry"), Kind, *Name.ToString());
			return 0;
		}
		Retired.Add(Id);
		return Id;
	}
} // namespace

bool FDFSimRegistry::Load(const FString& Path, FString& OutError)
{
	*this = FDFSimRegistry();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("%s could not be read"), *Path);
		return false;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		OutError = FString::Printf(TEXT("%s is not JSON"), *Path);
		return false;
	}
	FString Reason;
	FString PackText;
	if (!Root->TryGetStringField(TEXT("pack"), PackText) || PackText.Len() != 16)
	{
		OutError = FString::Printf(TEXT("%s: \"pack\" is missing or is not 16 hex digits"), *Path);
		return false;
	}
	for (const TCHAR Digit : PackText)
	{
		if (!FChar::IsHexDigit(Digit))
		{
			OutError = FString::Printf(TEXT("%s: \"pack\" is missing or is not 16 hex digits"), *Path);
			return false;
		}
	}
	Pack = FCString::Strtoui64(*PackText, nullptr, 16);
	if (!ReadEntries(Root, TEXT("items"), Items, Reason) || !ReadEntries(Root, TEXT("structures"), Structures, Reason) || !ReadList(Root, TEXT("retiredItems"), RetiredItems, Reason)
		|| !ReadList(Root, TEXT("retiredStructures"), RetiredStructures, Reason))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *Path, *Reason);
		return false;
	}
	Reason = Check();
	if (!Reason.IsEmpty())
	{
		OutError = FString::Printf(TEXT("%s: %s"), *Path, *Reason);
		return false;
	}
	return true;
}

bool FDFSimRegistry::Save(const FString& Path, FString& OutError) const
{
	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	Writer->WriteObjectStart();
	Writer->WriteValue(TEXT("pack"), FString::Printf(TEXT("%016llx"), Pack));
	WriteEntries(Writer, TEXT("items"), Items);
	WriteEntries(Writer, TEXT("structures"), Structures);
	WriteList(Writer, TEXT("retiredItems"), RetiredItems);
	WriteList(Writer, TEXT("retiredStructures"), RetiredStructures);
	Writer->WriteObjectEnd();
	if (!Writer->Close())
	{
		OutError = TEXT("the registry could not be written as JSON");
		return false;
	}
	// The repository keeps CRLF line endings
	Text = Text.Replace(TEXT("\r\n"), TEXT("\n")).Replace(TEXT("\n"), TEXT("\r\n")) + TEXT("\r\n");
	if (!FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = FString::Printf(TEXT("%s could not be written"), *Path);
		return false;
	}
	return true;
}

FString FDFSimRegistry::Check() const
{
	const FString Error = CheckIds(Items, RetiredItems, TEXT("item"));
	return Error.IsEmpty() ? CheckIds(Structures, RetiredStructures, TEXT("structure")) : Error;
}

FString FDFSimRegistry::CheckItem(FName Name, int32 Id) const
{
	return CheckKind(Items, RetiredItems, TEXT("item"), Name, Id);
}

FString FDFSimRegistry::CheckStructure(FName Name, int32 Id) const
{
	return CheckKind(Structures, RetiredStructures, TEXT("structure"), Name, Id);
}

namespace
{
	TArray<FName> WithoutAsset(const TMap<FName, int32>& Entries, const TSet<FName>& AssetNames)
	{
		TArray<FName> Unused;
		for (const TPair<FName, int32>& Entry : InIdOrder(Entries))
		{
			if (!AssetNames.Contains(Entry.Key))
			{
				Unused.Add(Entry.Key);
			}
		}
		return Unused;
	}
} // namespace

TArray<FName> FDFSimRegistry::UnusedItems(const TSet<FName>& AssetNames) const
{
	return WithoutAsset(Items, AssetNames);
}

TArray<FName> FDFSimRegistry::UnusedStructures(const TSet<FName>& AssetNames) const
{
	return WithoutAsset(Structures, AssetNames);
}

bool FDFSimRegistry::FindUnused(const FString& Path, TArray<FName>& OutItems, TArray<FName>& OutStructures, FString& OutError)
{
	FDFSimRegistry Registry;
	FString Folder;
	if (!Registry.Load(Path, OutError))
	{
		return false;
	}
	if (!FPackageName::TryConvertFilenameToLongPackageName(FPaths::GetPath(Path), Folder))
	{
		OutError = FString::Printf(TEXT("%s is not in a folder of the game's content"), *Path);
		return false;
	}
	IAssetRegistry& Assets = IAssetRegistry::GetChecked();
	Assets.SearchAllAssets(true);
	TSet<FName> ItemNames;
	TSet<FName> StructureNames;
	TArray<FAssetData> Found;
	Assets.GetAssetsByPath(FName(*Folder), Found, true);
	for (const FAssetData& Data : Found)
	{
		if (Data.AssetClassPath == UDFSimItemDef::StaticClass()->GetClassPathName())
		{
			ItemNames.Add(Data.AssetName);
		}
		else if (Data.AssetClassPath == UDFSimStructureDef::StaticClass()->GetClassPathName())
		{
			StructureNames.Add(Data.AssetName);
		}
	}
	OutItems = Registry.UnusedItems(ItemNames);
	OutStructures = Registry.UnusedStructures(StructureNames);
	return true;
}

int32 FDFSimRegistry::NextItemId() const
{
	return NextId(Items, RetiredItems);
}

int32 FDFSimRegistry::NextStructureId() const
{
	return NextId(Structures, RetiredStructures);
}

int32 FDFSimRegistry::AddItem(FName Name, FString& OutError)
{
	return Add(Items, RetiredItems, TEXT("item"), Name, OutError);
}

int32 FDFSimRegistry::AddStructure(FName Name, FString& OutError)
{
	return Add(Structures, RetiredStructures, TEXT("structure"), Name, OutError);
}

int32 FDFSimRegistry::RetireItem(FName Name, FString& OutError)
{
	return Retire(Items, RetiredItems, TEXT("item"), Name, OutError);
}

int32 FDFSimRegistry::RetireStructure(FName Name, FString& OutError)
{
	return Retire(Structures, RetiredStructures, TEXT("structure"), Name, OutError);
}

uint64 FDFSimRegistry::MakePackId()
{
	uint64 Id = 0;
	while (Id == 0)
	{
		const FGuid Guid = FGuid::NewGuid();
		Id = (static_cast<uint64>(Guid.A) << 32) | static_cast<uint64>(Guid.B);
	}
	return Id;
}

bool FDFSimRegistry::CreateFor(const FString& PackageName, FString& OutPath, FString& OutError)
{
	if (!FPackageName::IsValidLongPackageName(PackageName))
	{
		OutError = FString::Printf(TEXT("%s is not the name of a package that is saved in a folder"), *PackageName);
		return false;
	}
	OutPath = FPaths::GetPath(FPackageName::LongPackageNameToFilename(PackageName)) / TEXT("Registry.json");
	FDFSimRegistry Made;
	Made.Pack = MakePackId();
	return Made.Save(OutPath, OutError);
}

bool FDFSimRegistry::FindFor(const UObject& Asset, FString& OutPath)
{
	return FindForPackage(Asset.GetOutermost()->GetName(), OutPath);
}

bool FDFSimRegistry::FindForPackage(const FString& PackageName, FString& OutPath)
{
	FString Folder = FPackageName::LongPackageNameToFilename(PackageName);
	Folder = FPaths::GetPath(Folder);
	while (!Folder.IsEmpty())
	{
		const FString Candidate = Folder / TEXT("Registry.json");
		if (FPaths::FileExists(Candidate))
		{
			OutPath = Candidate;
			return true;
		}
		const FString Parent = FPaths::GetPath(Folder);
		if (Parent == Folder)
		{
			break;
		}
		Folder = Parent;
	}
	return false;
}

FString FDFSimRegistry::GetBasePath()
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DFSim"));
	return Plugin.IsValid() ? Plugin->GetContentDir() / TEXT("Base/Registry.json") : FString();
}

#endif
