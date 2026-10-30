// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Modules/ModuleManager.h"

#include "DFSimSmoke.h"

class FDFSimRuntimeModule : public IModuleInterface
{
public:
	virtual void StartupModule() override { DFSimSmoke::Register(); }
	virtual void ShutdownModule() override { DFSimSmoke::Unregister(); }
};

IMPLEMENT_MODULE(FDFSimRuntimeModule, DFSimRuntime)
