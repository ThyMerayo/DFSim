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

	void BuildFactoryScene(const DFSim::FFactorySimulation& Sim, float TileSize, FFactoryScene& Out)
	{
		using namespace DFSim;

		for (TArray<FTransform>& Layer : Out.Layers)
		{
			Layer.Reset();
		}
		for (TArray<FTransform>& Owner : Out.Owners)
		{
			Owner.Reset();
		}
		const float Unit = TileSize / 100.0f;
		auto Block = [&](ELayer Layer, int32 X, int32 Y, float Height, float Width, float Thickness, FVector2D Offset = FVector2D::ZeroVector) {
			FVector Center = TileCenter(X, Y, TileSize, Height);
			Center.X += Offset.X * TileSize;
			Center.Y += Offset.Y * TileSize;
			Out.Layers[static_cast<int32>(Layer)].Add(FTransform(FRotator::ZeroRotator, Center, FVector(Width * Unit, Width * Unit, Thickness * Unit)));
		};

		for (int32 Y = 0; Y < FFactorySimulation::Height; ++Y)
		{
			for (int32 X = 0; X < FFactorySimulation::Width; ++X)
			{
				const FTile& Tile = Sim.GetTile(X, Y);
				// Ground and ore are thin slabs, the ore a little smaller and above, all just over the level's own floor at zero; heights
				// are the block's middle
				Block(ELayer::Ground, X, Y, 2.0f * Unit, 0.94f, 0.04f); // the gap is 6% of a tile, a couple of pixels, so the seams stay visible
				if (Tile.Ore != 0)
				{
					Block(ELayer::Ore, X, Y, 5.0f * Unit, 0.7f, 0.04f);
				}
				if (Tile.Building != static_cast<KindIndex>(EBuilding::None))
				{
					// A block in the tile's top left corner, above everything a building draws
					Out.Owners[Tile.Owner % MaxOwners].Add(FTransform(
						FRotator::ZeroRotator, TileCenter(X, Y, TileSize, 90.0f * Unit) + FVector(-0.3f * TileSize, -0.3f * TileSize, 0.0f), FVector(0.28f * Unit, 0.28f * Unit, 0.1f * Unit)));
				}
				switch (static_cast<EBuilding>(Tile.Building))
				{
					case EBuilding::Belt:
					{
						Block(ELayer::Belt, X, Y, 10.0f * Unit, 0.9f, 0.1f);
						Block(ELayer::Arrow, X, Y, 18.0f * Unit, 0.3f, 0.06f, Facing(Tile.Direction) * 0.3);
						if (Tile.Item == static_cast<ItemIndex>(EItem::Ore))
						{
							Block(ELayer::OreItem, X, Y, 28.0f * Unit, 0.3f, 0.3f);
						}
						else if (Tile.Item == static_cast<ItemIndex>(EItem::Plate))
						{
							Block(ELayer::PlateItem, X, Y, 28.0f * Unit, 0.3f, 0.3f);
						}
						else if (Tile.Item == static_cast<ItemIndex>(EItem::Gear))
						{
							Block(ELayer::GearItem, X, Y, 28.0f * Unit, 0.3f, 0.3f);
						}
						break;
					}
					case EBuilding::Miner:
						Block(ELayer::Miner, X, Y, 30.0f * Unit, 0.8f, 0.6f);
						Block(ELayer::Arrow, X, Y, 62.0f * Unit, 0.3f, 0.06f, Facing(Tile.Direction) * 0.3);
						break;
					case EBuilding::Furnace:
						Block(ELayer::Furnace, X, Y, 40.0f * Unit, 0.9f, 0.8f);
						Block(ELayer::Arrow, X, Y, 82.0f * Unit, 0.3f, 0.06f, Facing(Tile.Direction) * 0.3);
						break;
					case EBuilding::Assembler:
						Block(ELayer::Assembler, X, Y, 40.0f * Unit, 0.9f, 0.8f);
						Block(ELayer::Arrow, X, Y, 82.0f * Unit, 0.3f, 0.06f, Facing(Tile.Direction) * 0.3);
						break;
					case EBuilding::Chest:
						// Taller as it fills, full at a hundred items
						{
							const float Fill = FMath::Min(1.0f, static_cast<float>(Tile.Stored) / 100.0f);
							const float Thickness = 0.3f + 0.5f * Fill;
							Block(ELayer::Chest, X, Y, Thickness * 50.0f * Unit, 0.7f, Thickness);
							break;
						}
					default:
						break;
				}
			}
		}
	}
} // namespace DFSimView
