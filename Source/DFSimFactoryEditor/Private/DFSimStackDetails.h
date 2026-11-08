// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"
#include "IDetailCustomization.h"

// The details panel of a structure or a recipe, with the stacks its machine ends up with under the properties (see DFSimContentSummary.h). It is read as the
// asset is edited, so changing a recipe line or a limit shows its effect at once.
class FDFSimStackDetails : public IDetailCustomization
{
public:
	static TSharedRef<IDetailCustomization> MakeInstance();

	virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override;
};
