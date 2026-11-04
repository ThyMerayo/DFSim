// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Modules/ModuleManager.h"

#include "DFSimPlay.h"
#include "DFSimSmoke.h"

class FDFSimFactoryRuntimeModule : public IModuleInterface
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

IMPLEMENT_MODULE(FDFSimFactoryRuntimeModule, DFSimFactoryRuntime)
