// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimBaseMeshes.h"

#include "Algo/Reverse.h"
#include "Engine/StaticMesh.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

namespace
{
	// Builds a mesh out of boxes and cylinders, each with flat sides and one color. Positions are in units, relative to the middle of the tile at its floor.
	class FShapeBuilder
	{
	public:
		FShapeBuilder() : Attributes(Description)
		{
			Attributes.Register();
			Group = Description.CreatePolygonGroup();
			Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Base");
		}

		// A box with its middle at Center and the sizes of its sides along X, Y and Z
		void AddBox(const FVector3f& Center, const FVector3f& Size, const FColor& Color)
		{
			const FVector3f H = Size * 0.5f;
			const FVector3f C = Center;
			const FVector4f Linear = FLinearColor::FromSRGBColor(Color);
			const FVector3f Corner[8] = { C + FVector3f(-H.X, -H.Y, -H.Z), C + FVector3f(H.X, -H.Y, -H.Z), C + FVector3f(H.X, H.Y, -H.Z), C + FVector3f(-H.X, H.Y, -H.Z),
				C + FVector3f(-H.X, -H.Y, H.Z), C + FVector3f(H.X, -H.Y, H.Z), C + FVector3f(H.X, H.Y, H.Z), C + FVector3f(-H.X, H.Y, H.Z) };
			AddPolygon({ Corner[4], Corner[5], Corner[6], Corner[7] }, FVector3f(0, 0, 1), Linear);
			AddPolygon({ Corner[3], Corner[2], Corner[1], Corner[0] }, FVector3f(0, 0, -1), Linear);
			AddPolygon({ Corner[1], Corner[2], Corner[6], Corner[5] }, FVector3f(1, 0, 0), Linear);
			AddPolygon({ Corner[3], Corner[0], Corner[4], Corner[7] }, FVector3f(-1, 0, 0), Linear);
			AddPolygon({ Corner[2], Corner[3], Corner[7], Corner[6] }, FVector3f(0, 1, 0), Linear);
			AddPolygon({ Corner[0], Corner[1], Corner[5], Corner[4] }, FVector3f(0, -1, 0), Linear);
		}

		// A wedge for a slope, as wide as the tile and HalfWidth either side of the middle, with its foot on the floor and a flat top that goes from LeftTop units
		// high at the -X end to RightTop at the +X end
		void AddRamp(float HalfWidth, float LeftTop, float RightTop, const FColor& Color)
		{
			const FVector4f Linear = FLinearColor::FromSRGBColor(Color);
			const FVector3f A(-50.0f, -HalfWidth, 0.0f);
			const FVector3f B(50.0f, -HalfWidth, 0.0f);
			const FVector3f C(50.0f, HalfWidth, 0.0f);
			const FVector3f D(-50.0f, HalfWidth, 0.0f);
			const FVector3f At(-50.0f, -HalfWidth, LeftTop);
			const FVector3f Bt(50.0f, -HalfWidth, RightTop);
			const FVector3f Ct(50.0f, HalfWidth, RightTop);
			const FVector3f Dt(-50.0f, HalfWidth, LeftTop);
			AddPolygon({ At, Bt, Ct, Dt }, FVector3f(LeftTop - RightTop, 0.0f, 100.0f).GetSafeNormal(), Linear);
			AddPolygon({ D, C, B, A }, FVector3f(0, 0, -1), Linear);
			AddPolygon({ B, C, Ct, Bt }, FVector3f(1, 0, 0), Linear);
			AddPolygon({ D, A, At, Dt }, FVector3f(-1, 0, 0), Linear);
			AddPolygon({ A, B, Bt, At }, FVector3f(0, -1, 0), Linear);
			AddPolygon({ C, D, Dt, Ct }, FVector3f(0, 1, 0), Linear);
		}

		// An upright cylinder with the middle of its foot at Foot
		void AddCylinder(const FVector3f& Foot, float Radius, float Height, const FColor& Color)
		{
			constexpr int32 Sides = 12;
			const FVector4f Linear = FLinearColor::FromSRGBColor(Color);
			for (int32 Side = 0; Side < Sides; ++Side)
			{
				const float A0 = 2.0f * UE_PI * Side / Sides;
				const float A1 = 2.0f * UE_PI * (Side + 1) / Sides;
				const FVector3f D0(FMath::Cos(A0), FMath::Sin(A0), 0.0f);
				const FVector3f D1(FMath::Cos(A1), FMath::Sin(A1), 0.0f);
				const FVector3f Up(0.0f, 0.0f, Height);
				const FVector3f Middle = (D0 + D1).GetSafeNormal();
				AddPolygon({ Foot + D0 * Radius, Foot + D1 * Radius, Foot + D1 * Radius + Up, Foot + D0 * Radius + Up }, Middle, Linear);
				AddPolygon({ Foot + Up, Foot + Up + D0 * Radius, Foot + Up + D1 * Radius }, FVector3f(0, 0, 1), Linear);
				AddPolygon({ Foot, Foot + D1 * Radius, Foot + D0 * Radius }, FVector3f(0, 0, -1), Linear);
			}
		}

		FMeshDescription Description;

	private:
		// One flat polygon of three or four corners. The corners are given in any order of winding: the front of a polygon in the engine is where its corners go
		// clockwise, which is where (second - first) x (third - first) points the way the normal does, so the order is turned round when it does not
		void AddPolygon(TArray<FVector3f> Corners, const FVector3f& Normal, const FVector4f& Color)
		{
			if (FVector3f::DotProduct(FVector3f::CrossProduct(Corners[1] - Corners[0], Corners[2] - Corners[0]), Normal) < 0.0f)
			{
				Algo::Reverse(Corners);
			}
			TArray<FVertexInstanceID> Instances;
			const FVector3f Tangent = FMath::Abs(Normal.Z) > 0.9f ? FVector3f(1, 0, 0) : FVector3f::CrossProduct(Normal, FVector3f(0, 0, 1)).GetSafeNormal();
			for (const FVector3f& Corner : Corners)
			{
				const FVertexID Vertex = Description.CreateVertex();
				Attributes.GetVertexPositions()[Vertex] = Corner;
				const FVertexInstanceID Instance = Description.CreateVertexInstance(Vertex);
				Attributes.GetVertexInstanceNormals()[Instance] = Normal;
				Attributes.GetVertexInstanceTangents()[Instance] = Tangent;
				Attributes.GetVertexInstanceBinormalSigns()[Instance] = 1.0f;
				Attributes.GetVertexInstanceColors()[Instance] = Color;
				Attributes.GetVertexInstanceUVs().Set(Instance, 0, FVector2f::ZeroVector);
				Instances.Add(Instance);
			}
			(void)Description.CreatePolygon(Group, Instances);
		}

		FStaticMeshAttributes Attributes;
		FPolygonGroupID Group;
	};

	// The shapes: units are a hundredth of a tile, and each shape's top is what the view puts the arrow and the item above
	void BuildBelt(FShapeBuilder& Shape)
	{
		Shape.AddBox(FVector3f(0, 0, 4), FVector3f(100, 84, 8), FColor(46, 46, 52));
		Shape.AddBox(FVector3f(0, 40, 9), FVector3f(100, 4, 2), FColor(120, 120, 128));
		Shape.AddBox(FVector3f(0, -40, 9), FVector3f(100, 4, 2), FColor(120, 120, 128));
	}

	void BuildMiner(FShapeBuilder& Shape)
	{
		Shape.AddBox(FVector3f(0, 0, 10), FVector3f(80, 80, 20), FColor(204, 153, 26));
		Shape.AddCylinder(FVector3f(0, 0, 20), 18.0f, 50.0f, FColor(112, 112, 120));
		Shape.AddBox(FVector3f(0, 0, 73), FVector3f(40, 40, 6), FColor(40, 40, 46));
	}

	void BuildFurnace(FShapeBuilder& Shape)
	{
		Shape.AddBox(FVector3f(0, 0, 25), FVector3f(84, 84, 50), FColor(140, 51, 31));
		Shape.AddBox(FVector3f(41, 0, 20), FVector3f(4, 34, 22), FColor(14, 14, 16));
		Shape.AddBox(FVector3f(-22, 22, 67.5f), FVector3f(22, 22, 35), FColor(70, 70, 76));
	}

	void BuildChest(FShapeBuilder& Shape)
	{
		Shape.AddBox(FVector3f(0, 0, 17), FVector3f(70, 70, 34), FColor(115, 71, 31));
		Shape.AddBox(FVector3f(0, 0, 39), FVector3f(74, 74, 10), FColor(89, 51, 20));
		Shape.AddBox(FVector3f(37, 0, 30), FVector3f(8, 12, 10), FColor(230, 190, 60));
	}

	void BuildAssembler(FShapeBuilder& Shape)
	{
		Shape.AddBox(FVector3f(0, 0, 13), FVector3f(90, 90, 26), FColor(77, 89, 115));
		Shape.AddBox(FVector3f(0, 0, 39), FVector3f(56, 56, 26), FColor(102, 128, 166));
		Shape.AddBox(FVector3f(0, 0, 48), FVector3f(8, 64, 6), FColor(40, 40, 46));
		Shape.AddCylinder(FVector3f(0, 0, 52), 14.0f, 18.0f, FColor(230, 128, 26));
	}

	bool Build(UStaticMesh& Mesh, FShapeBuilder& Shape, UMaterialInterface* Material)
	{
		Mesh.GetStaticMaterials().Reset();
		Mesh.GetStaticMaterials().Add(FStaticMaterial(Material, TEXT("Base")));
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		return Mesh.BuildFromMeshDescriptions({ &Shape.Description }, Params);
	}

	void BuildFoundry(FShapeBuilder& Shape)
	{
		Shape.AddBox(FVector3f(0, 0, 8), FVector3f(88, 88, 16), FColor(58, 58, 64));
		Shape.AddBox(FVector3f(0, 0, 30), FVector3f(64, 64, 28), FColor(176, 176, 186));
		Shape.AddBox(FVector3f(0, 0, 46), FVector3f(48, 48, 4), FColor(255, 112, 32));
		Shape.AddCylinder(FVector3f(-26, -26, 16), 8.0f, 50.0f, FColor(96, 96, 104));
	}
} // namespace

namespace DFSimBaseMeshes
{
	void SetUpMaterial(UMaterial& Material)
	{
		Material.MaterialDomain = MD_Surface;
		UMaterialExpressionVertexColor* Colors = NewObject<UMaterialExpressionVertexColor>(&Material);
		Material.GetExpressionCollection().AddExpression(Colors);
		Material.GetEditorOnlyData()->BaseColor.Connect(0, Colors);
		Material.PreEditChange(nullptr);
		Material.PostEditChange();
	}

	bool SetUpMesh(UStaticMesh& Mesh, int32 StructureId, UMaterialInterface* Material)
	{
		FShapeBuilder Shape;
		switch (StructureId)
		{
			case 1:
				BuildBelt(Shape);
				break;
			case 2:
				BuildMiner(Shape);
				break;
			case 3:
				BuildFurnace(Shape);
				break;
			case 4:
				BuildChest(Shape);
				break;
			case 5:
				BuildAssembler(Shape);
				break;
			default:
				return false;
		}
		return Build(Mesh, Shape, Material);
	}

	bool SetUpFloorMesh(UStaticMesh& Mesh, UMaterialInterface* Material)
	{
		FShapeBuilder Shape;
		Shape.AddBox(FVector3f(0, 0, 46), FVector3f(100, 100, 92), FColor(88, 90, 96));
		Shape.AddBox(FVector3f(0, 0, 96), FVector3f(100, 100, 8), FColor(150, 152, 158));
		return Build(Mesh, Shape, Material);
	}

	bool SetUpInclineMesh(UStaticMesh& Mesh, UMaterialInterface* Material, bool bDescending)
	{
		// Over a box two cells long and two levels tall, which the view stretches this to: the top of the belt is 4 units up at the low end and 54 at the high end
		// (8 hundredths of a level over the floor of the level it is on, in a box twice as tall), the slope of one level in two cells
		FShapeBuilder Shape;
		Shape.AddRamp(42.0f, bDescending ? 54.0f : 4.0f, bDescending ? 4.0f : 54.0f, FColor(46, 46, 52));
		return Build(Mesh, Shape, Material);
	}

	bool SetUpFoundryMesh(UStaticMesh& Mesh, UMaterialInterface* Material)
	{
		FShapeBuilder Shape;
		BuildFoundry(Shape);
		return Build(Mesh, Shape, Material);
	}
} // namespace DFSimBaseMeshes
