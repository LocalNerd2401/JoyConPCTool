#include "IInputDeviceModule.h"
#include "JoyConInputDevice.h"
#include "JoyConKeys.h"

#include "HAL/PlatformProcess.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "Modules/ModuleManager.h"

#include "JoyConCore/Manager.h"

#include <atomic>

namespace
{
	// This thread is the only one that starts, updates and stops the manager.
	class FJoyConSearch : public IJoyConSource, public FRunnable
	{
	public:
		FJoyConSearch()
		{
			Thread.Reset(FRunnableThread::Create(this, TEXT("JoyConSearch"), 0, TPri_BelowNormal));
		}

		virtual ~FJoyConSearch() override
		{
			if (Thread)
			{
				Thread->Kill(true); // calls Stop and waits
			}
		}

		virtual std::vector<std::shared_ptr<JoyConCore::Device>> GetDevices() const override { return Manager.GetDevices(); }

		virtual uint32 Run() override
		{
			FPlatformMisc::CoInitialize(ECOMModel::Multithreaded);
			std::string Error;
			if (Manager.Initialize(&Error))
			{
				while (!bStop)
				{
					Manager.Update();
					FPlatformProcess::Sleep(0.1f);
				}
				Manager.Shutdown(); // also silences rumble
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("Joy-Con Input can't search for controllers: %s"), UTF8_TO_TCHAR(Error.c_str()));
			}
			FPlatformMisc::CoUninitialize();
			return 0;
		}

		virtual void Stop() override { bStop = true; }

	private:
		JoyConCore::Manager Manager;
		std::atomic<bool> bStop = false;
		TUniquePtr<FRunnableThread> Thread;
	};
}

TUniquePtr<IJoyConSource> MakeJoyConSource()
{
	return MakeUnique<FJoyConSearch>();
}

class FJoyConInputModule : public IInputDeviceModule
{
public:
	virtual void StartupModule() override
	{
		IInputDeviceModule::StartupModule();
		JoyConKeys::Register();
	}

	virtual TSharedPtr<IInputDevice> CreateInputDevice(const TSharedRef<FGenericApplicationMessageHandler>& InMessageHandler) override
	{
		if (IsRunningCommandlet())
		{
			return nullptr; // packaging a game doesn't need controllers
		}
		return MakeShared<FJoyConInputDevice>(InMessageHandler, MakeJoyConSource());
	}
};

IMPLEMENT_MODULE(FJoyConInputModule, JoyConInput)
