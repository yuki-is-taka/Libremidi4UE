// Copyright (c) 2025-2026, YUKI TAKA. All rights reserved.
// Licensed under the BSD 2-Clause License. See LICENSE file for details.
//
// LibremidiHotPlugTest.cpp
//
// Automation test for the thread the subsystem's port-change delegates are broadcast on. libremidi
// calls the observer callbacks on its own watcher thread, while consumers add and remove their
// handlers on the game thread; multicast delegates are not thread-safe, so a broadcast must never
// run off the game thread. The test calls the four port-change handlers from a worker thread, the
// way the watcher does, on a subsystem that was never initialized (no observer, no device, no MIDI
// service), then lets the game thread run what was handed to it.
//
// Registered under "Libremidi4UE.HotPlug.*".

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "LibremidiEngineSubsystem.h"
#include "Async/Async.h"
#include "Async/TaskGraphInterfaces.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/Package.h"

#include <atomic>
#include <string>

struct FLibremidiEngineSubsystemTestAccess
{
	static void InputAdded(ULibremidiEngineSubsystem& Subsystem, const libremidi::input_port& Port)
	{
		Subsystem.HandleInputPortAdded(Port);
	}
	static void InputRemoved(ULibremidiEngineSubsystem& Subsystem, const libremidi::input_port& Port)
	{
		Subsystem.HandleInputPortRemoved(Port);
	}
	static void OutputAdded(ULibremidiEngineSubsystem& Subsystem, const libremidi::output_port& Port)
	{
		Subsystem.HandleOutputPortAdded(Port);
	}
	static void OutputRemoved(ULibremidiEngineSubsystem& Subsystem, const libremidi::output_port& Port)
	{
		Subsystem.HandleOutputPortRemoved(Port);
	}
};

namespace Libremidi4UEHotPlugTest
{
	static constexpr EAutomationTestFlags Flags =
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

	template <typename TPort>
	static TPort MakePort(const std::string& Name)
	{
		TPort P;
		P.api = libremidi::API::WINDOWS_MIDI_SERVICES;
		P.device = libremidi::device_identifier{std::string("test-endpoint")};
		P.port = 0;
		P.client = static_cast<libremidi::client_handle>(-1);
		P.device_name = "Test Device";
		P.port_name = Name;
		P.display_name = "Test Device (Group 1, " + Name + ")";
		P.type = libremidi::transport_type::hardware;
		return P;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLibremidiHotPlugGameThreadTest,
	"Libremidi4UE.HotPlug.PortChangesAreBroadcastOnTheGameThread",
	Libremidi4UEHotPlugTest::Flags)

bool FLibremidiHotPlugGameThreadTest::RunTest(const FString& Parameters)
{
	using namespace Libremidi4UEHotPlugTest;

	TStrongObjectPtr<ULibremidiEngineSubsystem> Subsystem(NewObject<ULibremidiEngineSubsystem>(GetTransientPackage()));

	std::atomic<int32> Calls{0};
	std::atomic<int32> CallsOffTheGameThread{0};
	auto Record = [&Calls, &CallsOffTheGameThread]()
	{
		++Calls;
		if (!IsInGameThread())
		{
			++CallsOffTheGameThread;
		}
	};

	const FDelegateHandle InAdded = Subsystem->OnInputPortAddedNative.AddLambda([&Record](const FLibremidiInputInfo&) { Record(); });
	const FDelegateHandle InRemoved = Subsystem->OnInputPortRemovedNative.AddLambda([&Record](const FLibremidiInputInfo&) { Record(); });
	const FDelegateHandle OutAdded = Subsystem->OnOutputPortAddedNative.AddLambda([&Record](const FLibremidiOutputInfo&) { Record(); });
	const FDelegateHandle OutRemoved = Subsystem->OnOutputPortRemovedNative.AddLambda([&Record](const FLibremidiOutputInfo&) { Record(); });

	const libremidi::input_port In = MakePort<libremidi::input_port>("Keys");
	const libremidi::output_port Out = MakePort<libremidi::output_port>("Lights");
	ULibremidiEngineSubsystem* Raw = Subsystem.Get();

	// The four port changes, called from a worker thread as libremidi's watcher calls them.
	Async(EAsyncExecution::Thread, [Raw, In, Out]()
	{
		FLibremidiEngineSubsystemTestAccess::InputAdded(*Raw, In);
		FLibremidiEngineSubsystemTestAccess::InputRemoved(*Raw, In);
		FLibremidiEngineSubsystemTestAccess::OutputAdded(*Raw, Out);
		FLibremidiEngineSubsystemTestAccess::OutputRemoved(*Raw, Out);
	}).Wait();

	// Run what the worker handed to the game thread.
	FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);

	TestEqual(TEXT("All four port changes reached the handlers"), Calls.load(), 4);
	TestEqual(TEXT("No port change was broadcast off the game thread"), CallsOffTheGameThread.load(), 0);

	Subsystem->OnInputPortAddedNative.Remove(InAdded);
	Subsystem->OnInputPortRemovedNative.Remove(InRemoved);
	Subsystem->OnOutputPortAddedNative.Remove(OutAdded);
	Subsystem->OnOutputPortRemovedNative.Remove(OutRemoved);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
