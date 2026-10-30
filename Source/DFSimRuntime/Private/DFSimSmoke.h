// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

// A game of the toy simulation between real processes, to check the networking end to end; see Scripts/RunListenServerSmoke.py.
// It does nothing unless the process was started with -DFSimSmoke, and does not exist in shipping builds.
namespace DFSimSmoke
{
	void Register();
	void Unregister();
} // namespace DFSimSmoke
