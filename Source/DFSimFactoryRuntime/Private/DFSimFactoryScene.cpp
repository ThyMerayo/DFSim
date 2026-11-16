// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimFactoryScene.h"

namespace DFSimView
{
	FVector2D Facing(uint8 Direction)
	{
		switch (static_cast<DFSim::EDirection>(Direction))
		{
			case DFSim::EDirection::East:
				return FVector2D(1.0, 0.0);
			case DFSim::EDirection::North:
				return FVector2D(0.0, -1.0);
			case DFSim::EDirection::West:
				return FVector2D(-1.0, 0.0);
			default:
				return FVector2D(0.0, 1.0);
		}
	}

	namespace
	{
		const TArray<FTransform> None;

		// The block the base game's kinds are drawn as, by their permanent ids: belt, miner, furnace, chest, assembler, floor. A chest has no fixed height
		struct FBlock
		{
			float Width;
			float Thickness;
			float Center;
			bool bFills;
		};
		constexpr FBlock BaseBlocks[] = { { 0.9f, 0.1f, 10.0f, false }, { 0.8f, 0.6f, 30.0f, false }, { 0.9f, 0.8f, 40.0f, false }, { 0.7f, 0.8f, 40.0f, true }, { 0.9f, 0.8f, 40.0f, false }, { 0.97f, 0.92f, 46.0f, false } };

		// A mesh is turned to face the way its structure faces
		FRotator Turn(uint8 Direction)
		{
			const FVector2D Way = Facing(Direction);
			return FRotator(0.0f, FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)), 0.0f);
		}

		// Where a structure of the kind is drawn and how big, over its whole box: a block is a share of the box's footprint and a mesh is stretched along and across
		// the way it faces to the kind's width and depth. Heights are in cells, so the kind's height scales the block's thickness and middle, or the mesh. A store
		// that grows takes its Fill from 0 to 1; a negative Fill is the look's own thickness and middle.
		FTransform KindTransform(const FKindLook& Look, const DFSim::FStructureDef& Def, const DFSim::FCellBox& Box, uint8 Direction, float TileSize, float Fill, float Base)
		{
			const float Unit = TileSize / 100.0f;
			const float Rise = static_cast<float>(Def.Height);
			const float CenterX = Box.Corner.X + 0.5f * Box.Width;
			const float CenterY = Box.Corner.Y + 0.5f * Box.Depth;
			if (Look.bBlock)
			{
				float Thickness = Look.Thickness;
				float Center = Look.Center;
				if (Look.bFills && Fill >= 0.0f)
				{
					Thickness = 0.3f + 0.5f * Fill;
					Center = Thickness * 50.0f;
				}
				return FTransform(FRotator::ZeroRotator, FVector(CenterX * TileSize, CenterY * TileSize, Base + Center * Rise * Unit),
					FVector(Box.Width * Look.Width * Unit, Box.Depth * Look.Width * Unit, Thickness * Rise * Unit));
			}
			return FTransform(Turn(Direction), FVector(CenterX * TileSize, CenterY * TileSize, Base), FVector(Def.Width * Unit, Def.Depth * Unit, Rise * Unit));
		}

		// A kind with an input port at one level and its output at another is a slope (an incline): the levels of the first such input and of the output
		bool SlopeLevels(const DFSim::FStructureDef& Def, float& OutFrom, float& OutTo)
		{
			const DFSim::FPortDef* Output = Def.FindOutput();
			for (int32 Index = 0; Output != nullptr && Index < Def.NumPorts; ++Index)
			{
				if (!Def.Ports[Index].bOutput && Def.Ports[Index].Level != Output->Level)
				{
					OutFrom = static_cast<float>(Def.Ports[Index].Level);
					OutTo = static_cast<float>(Output->Level);
					return true;
				}
			}
			return false;
		}

		// A slab lying on the ground of a cell: its middle is the average of the cell's four corners (Lift units above it) and it is tilted to the slope of the
		// ground there, the way the cell rises along +X and along +Y. A flat cell is a flat slab.
		FTransform OnGround(const DFSim::FTerrain& Terrain, int32 X, int32 Y, float TileSize, float Lift, float Width, float Thickness)
		{
			const float H00 = static_cast<float>(Terrain.HeightAt(X, Y));
			const float H10 = static_cast<float>(Terrain.HeightAt(X + 1, Y));
			const float H01 = static_cast<float>(Terrain.HeightAt(X, Y + 1));
			const float H11 = static_cast<float>(Terrain.HeightAt(X + 1, Y + 1));
			const float RiseX = 0.5f * (H10 + H11 - H00 - H01);
			const float RiseY = 0.5f * (H01 + H11 - H00 - H10);
			const float Mean = 0.25f * (H00 + H10 + H01 + H11);
			const FQuat Tilt = FRotationMatrix::MakeFromXZ(FVector(1.0f, 0.0f, RiseX), FVector(-RiseX, -RiseY, 1.0f)).ToQuat();
			return FTransform(Tilt, FVector((X + 0.5f) * TileSize, (Y + 0.5f) * TileSize, Mean * TileSize + Lift), FVector(Width * TileSize / 100.0f, Width * TileSize / 100.0f, Thickness * TileSize / 100.0f));
		}
	} // namespace

	float GroundHeightAt(const DFSim::FTerrain& Terrain, float X, float Y, float TileSize)
	{
		const float Column = FMath::Clamp(X / TileSize, 0.0f, static_cast<float>(Terrain.Width));
		const float Row = FMath::Clamp(Y / TileSize, 0.0f, static_cast<float>(Terrain.Depth));
		const int32 X0 = FMath::Min(FMath::FloorToInt(Column), Terrain.Width - 1);
		const int32 Y0 = FMath::Min(FMath::FloorToInt(Row), Terrain.Depth - 1);
		const float FX = Column - X0;
		const float FY = Row - Y0;
		const float Top = FMath::Lerp(static_cast<float>(Terrain.HeightAt(X0, Y0)), static_cast<float>(Terrain.HeightAt(X0 + 1, Y0)), FX);
		const float Bottom = FMath::Lerp(static_cast<float>(Terrain.HeightAt(X0, Y0 + 1)), static_cast<float>(Terrain.HeightAt(X0 + 1, Y0 + 1)), FX);
		return FMath::Lerp(Top, Bottom, FY) * TileSize;
	}

	float BoxBase(const DFSim::FTerrain& Terrain, const DFSim::FCellBox& Box, float TileSize)
	{
		return static_cast<float>(FMath::Max(static_cast<int32>(Box.Corner.Level), Terrain.LowestHeight(Box.Corner.X, Box.Corner.Y, Box.Width, Box.Depth))) * TileSize;
	}

	const TArray<FTransform>& FFactoryScene::GetKind(uint32 Kind) const
	{
		return Kind < static_cast<uint32>(Kinds.Num()) ? Kinds[static_cast<int32>(Kind)] : None;
	}

	const TArray<FTransform>& FFactoryScene::GetItem(uint32 Item) const
	{
		return Item < static_cast<uint32>(Items.Num()) ? Items[static_cast<int32>(Item)] : None;
	}

	TArray<FKindLook> MakeKindLooks(const DFSim::FContent& Content)
	{
		using namespace DFSim;

		TArray<FKindLook> Looks;
		Looks.AddDefaulted(Content.Num() + 1);
		for (int32 Index = 1; Index <= Content.Num(); ++Index)
		{
			const FStructureDef& Def = Content.GetDef(static_cast<uint32>(Index));
			const FMachineParams& Machine = Content.GetMachine(Def);
			FKindLook& Look = Looks[Index];
			if (Def.Id >= 1 && Def.Id <= UE_ARRAY_COUNT(BaseBlocks))
			{
				const FBlock& Block = BaseBlocks[Def.Id - 1];
				Look.Width = Block.Width;
				Look.Thickness = Block.Thickness;
				Look.Center = Block.Center;
				Look.bFills = Block.bFills;
			}
			Look.Top = Look.Center + Look.Thickness * 50.0f;
			Look.bArrow = Machine.HandOnInterval > 0;
			Look.bShowsItem = Machine.HandOnInterval > 0 && Content.GetRecipe(Machine) == nullptr;
		}
		return Looks;
	}

	FTransform GhostTransform(const FKindLook& Look, const DFSim::FStructureDef& Def, const DFSim::FCellBox& Box, DFSim::EDirection Direction, float TileSize, float Base)
	{
		return KindTransform(Look, Def, Box, static_cast<uint8>(Direction), TileSize, -1.0f, Base);
	}

	void BuildFactoryScene(const DFSim::FFactorySimulation& Sim, float TileSize, FFactoryScene& Out)
	{
		BuildFactoryScene(Sim, TileSize, MakeKindLooks(Sim.GetContent()), Out);
	}

	void BuildFactoryScene(const DFSim::FFactorySimulation& Sim, float TileSize, TConstArrayView<FKindLook> Looks, FFactoryScene& Out)
	{
		using namespace DFSim;

		const FContent& Content = Sim.GetContent();
		check(Looks.Num() == Content.Num() + 1);
		for (TArray<FTransform>& Layer : Out.Layers)
		{
			Layer.Reset();
		}
		for (TArray<FTransform>& Owner : Out.Owners)
		{
			Owner.Reset();
		}
		Out.Kinds.SetNum(Content.Num() + 1);
		Out.Items.SetNum(Content.NumItems() + 1);
		for (TArray<FTransform>& Kind : Out.Kinds)
		{
			Kind.Reset();
		}
		for (TArray<FTransform>& Item : Out.Items)
		{
			Item.Reset();
		}
		const float Unit = TileSize / 100.0f;
		const FTerrain& Terrain = Sim.GetTerrain();
		// A block of Width by Depth tiles and Thickness tiles high, its middle Height units up, at the middle of a cell or of a box (in tiles) moved by Offset tiles
		auto Block = [&](TArray<FTransform>& Into, float CenterX, float CenterY, float Height, float Width, float Depth, float Thickness, FVector2D Offset = FVector2D::ZeroVector) {
			Into.Add(FTransform(FRotator::ZeroRotator, FVector((CenterX + Offset.X) * TileSize, (CenterY + Offset.Y) * TileSize, Height), FVector(Width * Unit, Depth * Unit, Thickness * Unit)));
		};
		auto Layer = [&](ELayer Which, float CenterX, float CenterY, float Height, float Width, float Depth, float Thickness, FVector2D Offset = FVector2D::ZeroVector) {
			Block(Out.Layers[static_cast<int32>(Which)], CenterX, CenterY, Height, Width, Depth, Thickness, Offset);
		};

		for (int32 Y = 0; Y < FFactorySimulation::Height; ++Y)
		{
			for (int32 X = 0; X < FFactorySimulation::Width; ++X)
			{
				// Ground and ore are thin slabs on the terrain, the ore a little smaller and above, tilted to the slope of the cell; heights are the slab's middle
				const FTile Tile = Sim.GetTile(X, Y, Terrain.LowestHeight(X, Y, 1, 1));
				Out.Layers[static_cast<int32>(ELayer::Ground)].Add(OnGround(Terrain, X, Y, TileSize, 2.0f * Unit, 0.94f, 0.04f)); // the gap is 6% of a tile, a couple of pixels, so the seams stay visible
				if (Tile.Ore != 0)
				{
					Out.Layers[static_cast<int32>(ELayer::Ore)].Add(OnGround(Terrain, X, Y, TileSize, 5.0f * Unit, 0.7f, 0.04f));
				}
			}
		}

		// Every structure, wherever it stands (on the ground or on the surface of another one), drawn once over the whole of its box
		for (int32 Slot = 0; Slot < Sim.GetSlotCount(); ++Slot)
		{
			if (!Sim.IsTaken(Slot))
			{
				continue;
			}
			const FCellBox Box = Sim.GetBox(Slot);
			const int32 X = Box.Corner.X;
			const int32 Y = Box.Corner.Y;
			const FTile Tile = Sim.GetTile(X, Y, Box.Corner.Level);
			if (!Content.IsKind(Tile.Building))
			{
				continue;
			}
			const FStructureDef& Def = Content.GetDef(Tile.Building);
			// It stands on the ground under its footprint, or at the level of the surface it is on
			const float Base = BoxBase(Terrain, Box, TileSize);
			const float CenterX = Box.Corner.X + 0.5f * Box.Width;
			const float CenterY = Box.Corner.Y + 0.5f * Box.Depth;

			// A block in the box's top left corner, above everything a structure draws
			Out.Owners[Tile.Owner % MaxOwners].Add(
				FTransform(FRotator::ZeroRotator, TileCenter(X, Y, TileSize, Base + 90.0f * Unit * Def.Height) + FVector(-0.3f * TileSize, -0.3f * TileSize, 0.0f), FVector(0.28f * Unit, 0.28f * Unit, 0.1f * Unit)));

			const FKindLook& Look = Looks[Tile.Building];
			TArray<FTransform>& Kind = Out.Kinds[Tile.Building];
			// What a slope carries is drawn along it: the top of a belt (8 units) over the level it is at on the way from the input to the output, and its middle for what
			// is drawn once
			float From = 0.0f;
			float To = 0.0f;
			const bool bSlope = SlopeLevels(Def, From, To);
			const float Top = bSlope ? Base + (0.5f * (From + To) * 100.0f + 8.0f) * Unit : Base + Look.Top * Unit * Def.Height;
			// A store grows as it fills, from the ground up
			const float Fill = Look.bFills ? FMath::Min(1.0f, static_cast<float>(Tile.Stored) / 100.0f) : -1.0f;
			Kind.Add(KindTransform(Look, Def, Box, Tile.Direction, TileSize, Fill, Base));
			if (!Look.bBlock && Look.bFills && Fill > 0.0f)
			{
				Layer(ELayer::Gauge, CenterX, CenterY, Top + 3.0f * Unit, (0.1f + 0.4f * Fill) * Box.Width, (0.1f + 0.4f * Fill) * Box.Depth, 0.05f);
			}
			if (Look.bArrow)
			{
				// On the front half, a third of a tile in from the front edge (a quarter turn swaps which of the box's sides that is)
				const FVector2D Way = Facing(Tile.Direction);
				const float Length = static_cast<float>(Way.X != 0.0 ? Box.Width : Box.Depth);
				const float Reach = 0.5f * Length - 0.2f;
				// On a slope the arrow is at the height of the slope there
				const float ArrowTop = bSlope ? Base + ((From + (To - From) * (1.0f - 0.2f / Length)) * 100.0f + 8.0f) * Unit : Top;
				Layer(ELayer::Arrow, CenterX, CenterY, ArrowTop + 2.0f * Unit, 0.3f, 0.3f, 0.06f, Way * Reach);
			}
			if (Look.bShowsItem && Content.IsItem(Tile.Item))
			{
				Block(Out.Items[Tile.Item], CenterX, CenterY, Top + 13.0f * Unit, 0.3f, 0.3f, 0.3f);
			}
		}
	}
} // namespace DFSimView
