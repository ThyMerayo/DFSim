// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimStackDetails.h"

#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Widgets/Text/STextBlock.h"

#include "DFSimContentAssets.h"
#include "DFSimContentSummary.h"

TSharedRef<IDetailCustomization> FDFSimStackDetails::MakeInstance()
{
	return MakeShared<FDFSimStackDetails>();
}

void FDFSimStackDetails::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
	TArray<TWeakObjectPtr<UObject>> Objects;
	DetailBuilder.GetObjectsBeingCustomized(Objects);
	if (Objects.Num() != 1)
	{
		return;
	}
	const TWeakObjectPtr<UObject> Object = Objects[0];
	IDetailCategoryBuilder& Category = DetailBuilder.EditCategory(TEXT("Stacks"));
	Category.AddCustomRow(FText::FromString(TEXT("Stacks"))).WholeRowContent()[SNew(STextBlock).AutoWrapText(true).Text_Lambda([Object]() {
		if (const UDFSimStructureDef* Structure = Cast<UDFSimStructureDef>(Object.Get()))
		{
			return FText::FromString(DFSimContent::DescribeStacks(*Structure));
		}
		if (const UDFSimRecipeDef* Recipe = Cast<UDFSimRecipeDef>(Object.Get()))
		{
			return FText::FromString(DFSimContent::DescribeStacks(*Recipe));
		}
		return FText::GetEmpty();
	})];
}
