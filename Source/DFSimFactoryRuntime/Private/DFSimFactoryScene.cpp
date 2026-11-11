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

		// The block the base game's kinds are drawn as, by their permanent ids: belt, miner, furnace, chest, assembler. A chest has no fixed height
		struct FBlock
		{
			float Width;
			float Thickness;
			float Center;
			bool bFills;
		};
		constexpr FBlock BaseBlocks[] = { { 0.9f, 0.1f, 10.0f, false }, { 0.8f, 0.6f, 30.0f, false }, { 0.9f, 0.8f, 40.0f, false }, { 0.7f, 0.8f, 40.0f, true }, { 0.9f, 0.8f, 40.0f, false } };

		// A mesh is turned to face the way its structure faces
		FRotator Turn(uint8 Direction)
		{
			const FVector2D Way = Facing(Direction);
			return FRotator(0.0f, FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)), 0.0f);
		}

		// Where a structure of the kind is drawn and how big, over its whole box: a block is a share of the box's footprint and a mesh is stretched along and across
		// the way it faces to the kind's width and depth. Heights are in cells, so the kind's height scales the block's thickness and middle, or the mesh. A store
		// that grows takes its Fill from 0 to 1; a negative Fill is the look's own thickness and middle.
		FTransform KindTransform(const FKindLook& Look, const DFSim::FStructureDef& Def, const DFSim::FCellBox& Box, uint8 Direction, float TileSize, float Fill)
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
				return FTransform(FRotator::ZeroRotator, FVector(CenterX * TileSize, CenterY * TileSize, Center * Rise * Unit),
					FVector(Box.Width * Look.Width * Unit, Box.Depth * Look.Width * Unit, Thickness * Rise * Unit));
			}
			return FTransform(Turn(Direction), FVector(CenterX * TileSize, CenterY * TileSize, 0.0f), FVector(Def.Width * Unit, Def.Depth * Unit, Rise * Unit));
		}
	} // namespace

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

	FTransform GhostTransform(const FKindLook& Look, const DFSim::FStructureDef& Def, const DFSim::FCellBox& Box, DFSim::EDirection Direction, float TileSize)
	{
		return KindTransform(Look, Def, Box, static_cast<uint8>(Direction), TileSize, -1.0f);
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
				const FTile& Tile = Sim.GetTile(X, Y);
				// Ground and ore are thin slabs, the ore a little smaller and above, all just over the level's own floor at zero; heights
				// are the block's middle
				Layer(ELayer::Ground, X + 0.5f, Y + 0.5f, 2.0f * Unit, 0.94f, 0.94f, 0.04f); // the gap is 6% of a tile, a couple of pixels, so the seams stay visible
				if (Tile.Ore != 0)
				{
					Layer(ELayer::Ore, X + 0.5f, Y + 0.5f, 5.0f * Unit, 0.7f, 0.7f, 0.04f);
				}
				if (!Content.IsKind(Tile.Building))
				{
					continue;
				}

				// A structure is drawn once, on the cell of its box that has the lowest column and row, over the whole box
				const FEntityId Id = Sim.FindAt(X, Y);
				const FCellBox Box = Sim.GetBox(Id.Index);
				if (Box.Corner.X != X || Box.Corner.Y != Y)
				{
					continue;
				}
				const FStructureDef& Def = Content.GetDef(Tile.Building);
				const float CenterX = Box.Corner.X + 0.5f * Box.Width;
				const float CenterY = Box.Corner.Y + 0.5f * Box.Depth;

				// A block in the box's top left corner, above everything a structure draws
				Out.Owners[Tile.Owner % MaxOwners].Add(
					FTransform(FRotator::ZeroRotator, TileCenter(X, Y, TileSize, 90.0f * Unit * Def.Height) + FVector(-0.3f * TileSize, -0.3f * TileSize, 0.0f), FVector(0.28f * Unit, 0.28f * Unit, 0.1f * Unit)));

				const FKindLook& Look = Looks[Tile.Building];
				TArray<FTransform>& Kind = Out.Kinds[Tile.Building];
				const float Top = Look.Top * Unit * Def.Height;
				// A store grows as it fills, from the ground up
				const float Fill = Look.bFills ? FMath::Min(1.0f, static_cast<float>(Tile.Stored) / 100.0f) : -1.0f;
				Kind.Add(KindTransform(Look, Def, Box, Tile.Direction, TileSize, Fill));
				if (!Look.bBlock && Look.bFills && Fill > 0.0f)
				{
					Layer(ELayer::Gauge, CenterX, CenterY, Top + 3.0f * Unit, (0.1f + 0.4f * Fill) * Box.Width, (0.1f + 0.4f * Fill) * Box.Depth, 0.05f);
				}
				if (Look.bArrow)
				{
					// On the front half, a third of a tile in from the front edge (a quarter turn swaps which of the box's sides that is)
					const FVector2D Way = Facing(Tile.Direction);
					const float Reach = 0.5f * (Way.X != 0.0 ? Box.Width : Box.Depth) - 0.2f;
					Layer(ELayer::Arrow, CenterX, CenterY, Top + 2.0f * Unit, 0.3f, 0.3f, 0.06f, Way * Reach);
				}
				if (Look.bShowsItem && Content.IsItem(Tile.Item))
				{
					Block(Out.Items[Tile.Item], CenterX, CenterY, Top + 13.0f * Unit, 0.3f, 0.3f, 0.3f);
				}
			}
		}
	}
} // namespace DFSimView
