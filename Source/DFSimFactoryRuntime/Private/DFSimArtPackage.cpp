// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimArtPackage.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/PackageReader.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "HAL/IPlatformFileModule.h"
#include "HAL/PlatformFileManager.h"
#include "Hash/Blake3.h"
#include "Interfaces/IPluginManager.h"
#include "IPlatformFilePak.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "UObject/Package.h"

#include "DFSimContentSession.h"
#include "DFSimLog.h"

namespace DFSimContent
{
	namespace
	{
		constexpr int32 MaxArtFiles = 4096;
		constexpr int32 MaxArtPathChars = 256;

		// A host's own package: the file it was read from, and what it hashed to when
		struct FHostFile
		{
			FString Path;
			uint64 Hash = 0;
			int64 Size = 0;
			FDateTime Stamp;
		};

		struct FArtState
		{
			// The art package each fetched mod's bundle announced
			TMap<uint64, uint64> Expected;

			// Where the package of a hash is on disk, for the host to send it from
			TMap<uint64, FString> Files;
			TMap<uint64, FHostFile> HostFiles;

			// The packages in use: mounted, or installed already
			TSet<uint64> Ready;

			// The paks this process mounted, and the files it wrote
			TArray<FString> Mounted;
			TArray<FString> Written;
		};

		FArtState& State()
		{
			static FArtState Store;
			return Store;
		}

		uint64 HashOf(TConstArrayView<uint8> Bytes)
		{
			const FBlake3Hash Hash = FBlake3::HashBuffer(Bytes.GetData(), static_cast<uint64>(Bytes.Num()));
			uint64 Short = 0;
			FMemory::Memcpy(&Short, Hash.GetBytes(), sizeof(Short));
			return Short;
		}

		FString HashName(uint64 Hash)
		{
			return FString::Printf(TEXT("%016llx"), Hash);
		}

		FString FetchedPath(uint64 Hash)
		{
			return FPaths::ProjectSavedDir() / TEXT("DFSimArt") / TEXT("Fetched") / (HashName(Hash) + TEXT(".pak"));
		}

		FString Normalized(const FString& Path)
		{
			FString Full = FPaths::ConvertRelativePathToFull(Path);
			FPaths::NormalizeFilename(Full);
			FPaths::CollapseRelativeDirectories(Full);
			return Full;
		}

		bool LoadPackage(const FString& Path, TArray<uint8>& OutBytes)
		{
			return IFileManager::Get().FileSize(*Path) <= MaxArtPackageBytes && FFileHelper::LoadFileToArray(OutBytes, *Path) && !OutBytes.IsEmpty();
		}

		// The pak file system of the engine: in a game it is in the chain of file systems already, and in the editor it is put there when the first package is
		// mounted. It is the one the PakFile module owns, so that the module takes it out of the chain again when it shuts down: a second one of our own is not
		// the one it removes, and it asserts
		FPakPlatformFile* PakFiles()
		{
			FPlatformFileManager& Manager = FPlatformFileManager::Get();
			IPlatformFile* Found = Manager.FindPlatformFile(FPakPlatformFile::GetTypeName());
			if (Found == nullptr)
			{
				Found = FModuleManager::LoadModuleChecked<IPlatformFileModule>(TEXT("PakFile")).GetPlatformFile();
				Found->Initialize(&Manager.GetPlatformFile(), TEXT(""));
				Manager.SetPlatformFile(*Found);
			}
			return static_cast<FPakPlatformFile*>(Found);
		}

		bool IsAllowedClass(const FTopLevelAssetPath& Class)
		{
			return Class == UStaticMesh::StaticClass()->GetClassPathName() || Class == UMaterial::StaticClass()->GetClassPathName()
				|| Class == UMaterialInstanceConstant::StaticClass()->GetClassPathName() || Class == UTexture2D::StaticClass()->GetClassPathName();
		}

		// The packages an asset of art may import: the engine modules that its kinds (a mesh, a material, a texture) are made of, what is in the engine and in the game
		bool IsAllowedImport(const FString& Name)
		{
			static const TCHAR* const Scripts[] = { TEXT("/Script/Engine"), TEXT("/Script/CoreUObject"), TEXT("/Script/NavigationSystem"), TEXT("/Script/PhysicsCore"), TEXT("/Script/MeshDescription"),
				TEXT("/Script/StaticMeshDescription") };
			for (const TCHAR* Script : Scripts)
			{
				if (Name == Script)
				{
					return true;
				}
			}
			return Name.StartsWith(TEXT("/Engine/")) || Name.StartsWith(TEXT("/DFSim/"));
		}

		// What a mounted asset may refer to: the engine's classes of art, what is in the engine and the game, and the package itself
		bool CheckAsset(const FString& File, const TSet<FString>& Own, FString& OutError)
		{
			FPackageReader Reader;
			if (!Reader.OpenPackageFile(File))
			{
				OutError = FString::Printf(TEXT("%s cannot be read as an asset"), *File);
				return false;
			}
			TArray<FObjectImport> Imports;
			if (!Reader.GetImports(Imports))
			{
				OutError = FString::Printf(TEXT("%s: its imports cannot be read"), *File);
				return false;
			}
			for (const FObjectImport& Import : Imports)
			{
				if (Import.ClassName != NAME_Package)
				{
					continue;
				}
				const FString Name = Import.ObjectName.ToString();
				if (!IsAllowedImport(Name) && !Own.Contains(Name))
				{
					OutError = FString::Printf(TEXT("%s refers to %s, which an art package may not"), *File, *Name);
					return false;
				}
			}
			TArray<FAssetData*> Assets;
			bool bCookedWithoutData = false;
			const bool bRead = Reader.ReadAssetRegistryData(Assets, bCookedWithoutData);
			bool bAllowed = bRead;
			for (const FAssetData* Asset : Assets)
			{
				// A cooked package has no registry data to read the kinds of its assets from: its imports are what is checked
				if (bRead && !bCookedWithoutData && !IsAllowedClass(Asset->AssetClassPath))
				{
					OutError = FString::Printf(TEXT("%s holds %s, which is not a kind of art"), *File, *Asset->AssetClassPath.ToString());
					bAllowed = false;
				}
				delete Asset;
			}
			if (!bRead)
			{
				OutError = FString::Printf(TEXT("%s: its assets cannot be read"), *File);
			}
			return bAllowed;
		}

		// Everything that can be checked of the pak at Path, and then it is mounted, unless it adds nothing
		bool Install(const FString& Path, uint64 Hash, FString& OutError)
		{
			FPakPlatformFile* Paks = PakFiles();
			TRefCountPtr<FPakFile> Pak(new FPakFile(&IPlatformFile::GetPlatformPhysical(), *Path, false));
			if (!Pak->IsValid())
			{
				OutError = TEXT("not a pak file");
				return false;
			}
			const FString MountPoint = Pak->GetMountPoint();
			TArray<FString> Names;
			Pak->GetPrunedFilenames(Names);
			if (Names.IsEmpty() || Names.Num() > MaxArtFiles)
			{
				OutError = TEXT("the package has no files or too many");
				return false;
			}

			FString Root = Normalized(FPackageName::LongPackageNameToFilename(TEXT("/DFSim/")));
			Root.AppendChar(TEXT('/'));
			Root.ReplaceInline(TEXT("//"), TEXT("/"));

			// The pak's mount point is a folder of the content root, where the files of the pak start (the folder all of its files are in): it may not go anywhere else
			FString Sub = MountPoint.Replace(TEXT("\\"), TEXT("/"));
			Sub.RemoveFromStart(TEXT("/"));
			if (Sub.Contains(TEXT("..")) || Sub.Contains(TEXT(":")))
			{
				OutError = TEXT("the mount point of the package is not a folder of the content");
				return false;
			}
			if (!Sub.IsEmpty() && !Sub.EndsWith(TEXT("/")))
			{
				Sub.AppendChar(TEXT('/'));
			}
			const FString MountDir = Root + Sub;
			int32 Installed = 0;
			TSet<FString> Own;
			TArray<FString> Assets;
			for (const FString& Name : Names)
			{
				// A pak of art has the paths of its files from a content root of the game, and is mounted there whatever its mount point says
				const FString Relative = Name.StartsWith(MountPoint) ? Name.Mid(MountPoint.Len()) : Name;
				const FString Full = Normalized(MountDir / Relative);
				const FString Extension = FPaths::GetExtension(Full).ToLower();
				if (Extension != TEXT("uasset") && Extension != TEXT("uexp") && Extension != TEXT("ubulk") && Extension != TEXT("uptnl"))
				{
					OutError = FString::Printf(TEXT("%s is not an asset file"), *Full);
					return false;
				}
				if (!Full.StartsWith(Root, ESearchCase::IgnoreCase))
				{
					OutError = FString::Printf(TEXT("%s is outside the content of the game"), *Full);
					return false;
				}
				Installed += IFileManager::Get().FileExists(*Full) ? 1 : 0;
				if (Extension == TEXT("uasset"))
				{
					Assets.Add(Full);
					FString PackageName;
					if (FPackageName::TryConvertFilenameToLongPackageName(Full, PackageName))
					{
						Own.Add(PackageName);
					}
				}
			}
			Pak.SafeRelease();
			if (Installed == Names.Num())
			{
				// What it holds is here already: it has nothing to add, and nothing a host sent replaces what is installed
				UE_LOG(LogDFSim, Log, TEXT("The art package %s holds only what is installed: it is not mounted"), *HashName(Hash));
				State().Ready.Add(Hash);
				return true;
			}
			if (Installed != 0)
			{
				OutError = TEXT("the package replaces files that are installed");
				return false;
			}

			if (!Paks->Mount(*Path, 100, *MountDir))
			{
				OutError = TEXT("the pak cannot be mounted");
				return false;
			}
			for (const FString& Asset : Assets)
			{
				if (!CheckAsset(Asset, Own, OutError))
				{
					(void)Paks->Unmount(*Path);
					return false;
				}
			}
			State().Mounted.Add(Path);
			State().Ready.Add(Hash);
			UE_LOG(LogDFSim, Log, TEXT("Mounted the art package %s (%d files)"), *HashName(Hash), Names.Num());
			return true;
		}
	} // namespace

	uint64 FindArtPackage(uint64 PackId)
	{
		FArtState& Art = State();
		if (const uint64* Fetched = Art.Expected.Find(PackId))
		{
			return Art.Files.Contains(*Fetched) ? *Fetched : 0;
		}
		TArray<FString> Folders = { FPaths::ProjectSavedDir() / TEXT("DFSimArt") };
		if (TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DFSim")))
		{
			Folders.Add(Plugin->GetBaseDir() / TEXT("Art"));
		}
		for (const FString& Folder : Folders)
		{
			const FString Path = Folder / (PackIdToString(PackId) + TEXT(".pak"));
			IFileManager& Files = IFileManager::Get();
			const int64 Size = Files.FileSize(*Path);
			if (Size <= 0 || Size > MaxArtPackageBytes)
			{
				continue;
			}
			FHostFile& Known = Art.HostFiles.FindOrAdd(PackId);
			const FDateTime Stamp = Files.GetTimeStamp(*Path);
			if (Known.Path != Path || Known.Size != Size || Known.Stamp != Stamp)
			{
				TArray<uint8> Bytes;
				if (!LoadPackage(Path, Bytes))
				{
					continue;
				}
				Known.Path = Path;
				Known.Size = Size;
				Known.Stamp = Stamp;
				Known.Hash = HashOf(Bytes);
			}
			Art.Files.Add(Known.Hash, Path);
			return Known.Hash;
		}
		return 0;
	}

	bool ReadArtPackage(uint64 Hash, TArray<uint8>& OutBytes)
	{
		const FString* Path = State().Files.Find(Hash);
		return Path != nullptr && LoadPackage(*Path, OutBytes) && HashOf(OutBytes) == Hash;
	}

	void ExpectArt(uint64 PackId, uint64 Hash)
	{
		State().Expected.Add(PackId, Hash);
	}

	bool IsArtExpected(uint64 Hash)
	{
		for (const TPair<uint64, uint64>& Pair : State().Expected)
		{
			if (Pair.Value == Hash)
			{
				return true;
			}
		}
		return false;
	}

	uint64 ExpectedArtOf(uint64 PackId)
	{
		const uint64* Hash = State().Expected.Find(PackId);
		return Hash != nullptr ? *Hash : 0;
	}

	bool HasArt(uint64 Hash)
	{
		FArtState& Art = State();
		if (Art.Ready.Contains(Hash))
		{
			return true;
		}
		// Fetched in an earlier session: the file is checked against its hash again, and checked and mounted like one that has just arrived
		const FString Path = FetchedPath(Hash);
		TArray<uint8> Bytes;
		FString Error;
		if (!IFileManager::Get().FileExists(*Path) || !LoadPackage(Path, Bytes) || HashOf(Bytes) != Hash)
		{
			return false;
		}
		if (!Install(Path, Hash, Error))
		{
			UE_LOG(LogDFSim, Warning, TEXT("The art package %s kept from before cannot be used: %s"), *HashName(Hash), *Error);
			return false;
		}
		Art.Files.Add(Hash, Path);
		return true;
	}

	bool StoreArtPackage(uint64 Hash, TConstArrayView<uint8> Bytes, FString& OutError)
	{
		if (Bytes.IsEmpty() || Bytes.Num() > MaxArtPackageBytes || HashOf(Bytes) != Hash)
		{
			OutError = TEXT("the package is not the one the mod announced");
			return false;
		}
		const FString Path = FetchedPath(Hash);
		if (!FFileHelper::SaveArrayToFile(Bytes, *Path))
		{
			OutError = TEXT("the package cannot be written to disk");
			return false;
		}
		if (!Install(Path, Hash, OutError))
		{
			IFileManager::Get().Delete(*Path);
			return false;
		}
		State().Files.Add(Hash, Path);
		State().Written.AddUnique(Path);
		return true;
	}

	bool InstallArtPackage(const FString& PakPath, FString& OutError)
	{
		TArray<uint8> Bytes;
		if (!LoadPackage(PakPath, Bytes))
		{
			OutError = TEXT("the file cannot be read");
			return false;
		}
		return Install(PakPath, HashOf(Bytes), OutError);
	}

	bool IsArtPathAllowed(const FString& ObjectPath)
	{
		if (ObjectPath.Len() > MaxArtPathChars || (!ObjectPath.StartsWith(TEXT("/DFSim/")) && !ObjectPath.StartsWith(TEXT("/Engine/"))) || ObjectPath.Contains(TEXT("..")))
		{
			return false;
		}
		for (const TCHAR Char : ObjectPath)
		{
			if (!FChar::IsAlnum(Char) && Char != TEXT('_') && Char != TEXT('-') && Char != TEXT('/') && Char != TEXT('.'))
			{
				return false;
			}
		}
		FString Package = ObjectPath;
		Package.Split(TEXT("."), &Package, nullptr);
		return FPackageName::IsValidLongPackageName(Package);
	}

	void ForgetArt()
	{
		FArtState& Art = State();
		if (FPakPlatformFile* Paks = static_cast<FPakPlatformFile*>(FPlatformFileManager::Get().FindPlatformFile(FPakPlatformFile::GetTypeName())))
		{
			for (const FString& Path : Art.Mounted)
			{
				(void)Paks->Unmount(*Path);
			}
		}
		for (const FString& Path : Art.Written)
		{
			IFileManager::Get().Delete(*Path);
		}
		Art = FArtState();
	}
} // namespace DFSimContent
