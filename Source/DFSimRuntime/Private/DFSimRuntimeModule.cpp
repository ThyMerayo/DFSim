// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Modules/ModuleManager.h"

#include "DFSimLog.h"
#include "DFSimSmoke.h"

DEFINE_LOG_CATEGORY(LogDFSim);
DEFINE_LOG_CATEGORY(LogDFSimNet);

class FDFSimRuntimeModule : public IModuleInterface
{
public:
	virtual void StartupModule() override { DFSimSmoke::Register(); }
	virtual void ShutdownModule() override { DFSimSmoke::Unregister(); }
};

IMPLEMENT_MODULE(FDFSimRuntimeModule, DFSimRuntime)
