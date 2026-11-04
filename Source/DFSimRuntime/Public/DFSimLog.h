// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

// The module's log categories. At the default level (Log) they tell the story of a game: the session starting and stopping, players connecting and
// leaving, seats changing hands, a game in progress being sent and joined, a desync. Verbose adds the detail behind it (commands queued, messages
// refused or forwarded, the pieces of a transfer) and VeryVerbose what happens every tick or message. Turn them up in the console or on the command
// line, for example `Log LogDFSim Verbose` or `-LogCmds="LogDFSim Verbose, LogDFSimNet Verbose"`.

// The session of one peer: the lockstep client, its commands and messages, its hashes
DFSIMRUNTIME_API DECLARE_LOG_CATEGORY_EXTERN(LogDFSim, Log, All);

// Hosting and connecting: the relay, the links, the seats and the late join transfer
DFSIMRUNTIME_API DECLARE_LOG_CATEGORY_EXTERN(LogDFSimNet, Log, All);
