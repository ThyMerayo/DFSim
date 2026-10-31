// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Modules/ModuleManager.h"

#include "DFSimLog.h"
#include "DFSimPlay.h"
#include "DFSimSmoke.h"

DEFINE_LOG_CATEGORY(LogDFSim);
DEFINE_LOG_CATEGORY(LogDFSimNet);

class FDFSimRuntimeModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		DFSimSmoke::Register();
		DFSimPlay::Register();
	}
	virtual void ShutdownModule() override
	{
		DFSimPlay::Unregister();
		DFSimSmoke::Unregister();
	}
};

IMPLEMENT_MODULE(FDFSimRuntimeModule, DFSimRuntime)
