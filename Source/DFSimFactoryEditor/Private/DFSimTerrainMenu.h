// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

// The entries of the editor's Tools menu, under DFSim, for the terrain tools (see DFSimLandscapeTools). Each works on the open map with the values of
// UDFSimTerrainSettings and says what it did, or why not, in a notification.
namespace DFSimTerrainMenu
{
	void Register();
	void Unregister();
} // namespace DFSimTerrainMenu
