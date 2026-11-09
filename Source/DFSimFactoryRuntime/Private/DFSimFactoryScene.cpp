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

	FTransform GhostTransform(const FKindLook& Look, int32 X, int32 Y, DFSim::EDirection Direction, float TileSize)
	{
		const float Unit = TileSize / 100.0f;
		if (Look.bBlock)
		{
			return FTransform(FRotator::ZeroRotator, TileCenter(X, Y, TileSize, Look.Center * Unit), FVector(Look.Width * Unit, Look.Width * Unit, Look.Thickness * Unit));
		}
		return FTransform(Turn(static_cast<uint8>(Direction)), TileCenter(X, Y, TileSize), FVector(Unit));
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
		auto Block = [&](TArray<FTransform>& Into, int32 X, int32 Y, float Height, float Width, float Thickness, FVector2D Offset = FVector2D::ZeroVector) {
			FVector Center = TileCenter(X, Y, TileSize, Height);
			Center.X += Offset.X * TileSize;
			Center.Y += Offset.Y * TileSize;
			Into.Add(FTransform(FRotator::ZeroRotator, Center, FVector(Width * Unit, Width * Unit, Thickness * Unit)));
		};
		auto Layer = [&](ELayer Which, int32 X, int32 Y, float Height, float Width, float Thickness, FVector2D Offset = FVector2D::ZeroVector) {
			Block(Out.Layers[static_cast<int32>(Which)], X, Y, Height, Width, Thickness, Offset);
		};

		for (int32 Y = 0; Y < FFactorySimulation::Height; ++Y)
		{
			for (int32 X = 0; X < FFactorySimulation::Width; ++X)
			{
				const FTile& Tile = Sim.GetTile(X, Y);
				// Ground and ore are thin slabs, the ore a little smaller and above, all just over the level's own floor at zero; heights
				// are the block's middle
				Layer(ELayer::Ground, X, Y, 2.0f * Unit, 0.94f, 0.04f); // the gap is 6% of a tile, a couple of pixels, so the seams stay visible
				if (Tile.Ore != 0)
				{
					Layer(ELayer::Ore, X, Y, 5.0f * Unit, 0.7f, 0.04f);
				}
				if (!Content.IsKind(Tile.Building))
				{
					continue;
				}

				// A block in the tile's top left corner, above everything a structure draws
				Out.Owners[Tile.Owner % MaxOwners].Add(
					FTransform(FRotator::ZeroRotator, TileCenter(X, Y, TileSize, 90.0f * Unit) + FVector(-0.3f * TileSize, -0.3f * TileSize, 0.0f), FVector(0.28f * Unit, 0.28f * Unit, 0.1f * Unit)));

				const FKindLook& Look = Looks[Tile.Building];
				TArray<FTransform>& Kind = Out.Kinds[Tile.Building];
				const float Top = Look.Top * Unit;
				if (Look.bBlock)
				{
					// A store grows as it fills, from the ground up
					float Thickness = Look.Thickness;
					float Center = Look.Center;
					if (Look.bFills)
					{
						const float Fill = FMath::Min(1.0f, static_cast<float>(Tile.Stored) / 100.0f);
						Thickness = 0.3f + 0.5f * Fill;
						Center = Thickness * 50.0f;
					}
					Block(Kind, X, Y, Center * Unit, Look.Width, Thickness);
				}
				else
				{
					if (Look.bFills)
					{
						const float Fill = FMath::Min(1.0f, static_cast<float>(Tile.Stored) / 100.0f);
						if (Fill > 0.0f)
						{
							Layer(ELayer::Gauge, X, Y, Top + 3.0f * Unit, 0.1f + 0.4f * Fill, 0.05f);
						}
					}
					Kind.Add(FTransform(Turn(Tile.Direction), TileCenter(X, Y, TileSize), FVector(Unit)));
				}
				if (Look.bArrow)
				{
					Layer(ELayer::Arrow, X, Y, Top + 2.0f * Unit, 0.3f, 0.06f, Facing(Tile.Direction) * 0.3);
				}
				if (Look.bShowsItem && Content.IsItem(Tile.Item))
				{
					Block(Out.Items[Tile.Item], X, Y, Top + 13.0f * Unit, 0.3f, 0.3f);
				}
			}
		}
	}
} // namespace DFSimView
