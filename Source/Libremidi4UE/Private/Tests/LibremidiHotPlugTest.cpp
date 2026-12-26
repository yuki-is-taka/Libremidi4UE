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
// service), then lets the game thread run what was handed to it. Two more tests pin that a change
// made on the game thread is broadcast at once, and that a change of an observer stopped before the
// game thread got to it is dropped.
//
// Registered under "Libremidi4UE.HotPlug.*".

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "LibremidiEngineSubsystem.h"
#include "Async/Async.h"
#include "Async/TaskGraphInterfaces.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/Package.h"
#include "Misc/ScopeLock.h"

#include <string>

// Calls the handlers as an observer's callbacks do. Without a generation, the call stands for the
// observer that is running now.
struct FLibremidiEngineSubsystemTestAccess
{
	static uint32 Generation(const ULibremidiEngineSubsystem& Subsystem)
	{
		return Subsystem.ObserverGeneration.load();
	}
	static void InputAdded(ULibremidiEngineSubsystem& Subsystem, const libremidi::input_port& Port)
	{
		InputAddedUnder(Subsystem, Port, Generation(Subsystem));
	}
	static void InputAddedUnder(ULibremidiEngineSubsystem& Subsystem, const libremidi::input_port& Port, uint32 ObserverGeneration)
	{
		Subsystem.HandleInputPortAdded(Port, ObserverGeneration);
	}
	static void InputRemoved(ULibremidiEngineSubsystem& Subsystem, const libremidi::input_port& Port)
	{
		Subsystem.HandleInputPortRemoved(Port, Generation(Subsystem));
	}
	static void OutputAdded(ULibremidiEngineSubsystem& Subsystem, const libremidi::output_port& Port)
	{
		Subsystem.HandleOutputPortAdded(Port, Generation(Subsystem));
	}
	static void OutputRemoved(ULibremidiEngineSubsystem& Subsystem, const libremidi::output_port& Port)
	{
		Subsystem.HandleOutputPortRemoved(Port, Generation(Subsystem));
	}
	static void StopObserver(ULibremidiEngineSubsystem& Subsystem)
	{
		Subsystem.StopObserver();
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

namespace Libremidi4UEHotPlugTest
{
	// Records each broadcast as "in+", "in-", "out+" or "out-", and whether it ran off the game thread.
	struct FRecorder
	{
		FCriticalSection Lock;
		TArray<FString> Events;
		int32 OffTheGameThread = 0;
		FDelegateHandle Handles[4];
		ULibremidiEngineSubsystem& Subsystem;

		explicit FRecorder(ULibremidiEngineSubsystem& InSubsystem) : Subsystem(InSubsystem)
		{
			Handles[0] = Subsystem.OnInputPortAddedNative.AddLambda([this](const FLibremidiInputInfo&) { Add(TEXT("in+")); });
			Handles[1] = Subsystem.OnInputPortRemovedNative.AddLambda([this](const FLibremidiInputInfo&) { Add(TEXT("in-")); });
			Handles[2] = Subsystem.OnOutputPortAddedNative.AddLambda([this](const FLibremidiOutputInfo&) { Add(TEXT("out+")); });
			Handles[3] = Subsystem.OnOutputPortRemovedNative.AddLambda([this](const FLibremidiOutputInfo&) { Add(TEXT("out-")); });
		}
		~FRecorder()
		{
			Subsystem.OnInputPortAddedNative.Remove(Handles[0]);
			Subsystem.OnInputPortRemovedNative.Remove(Handles[1]);
			Subsystem.OnOutputPortAddedNative.Remove(Handles[2]);
			Subsystem.OnOutputPortRemovedNative.Remove(Handles[3]);
		}
		void Add(const TCHAR* Event)
		{
			FScopeLock Guard(&Lock);
			Events.Add(Event);
			OffTheGameThread += IsInGameThread() ? 0 : 1;
		}
		FString Sequence()
		{
			FScopeLock Guard(&Lock);
			return FString::Join(Events, TEXT(" "));
		}
	};

	static void RunGameThreadTasks()
	{
		FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLibremidiHotPlugGameThreadTest,
	"Libremidi4UE.HotPlug.PortChangesAreBroadcastOnTheGameThread",
	Libremidi4UEHotPlugTest::Flags)

bool FLibremidiHotPlugGameThreadTest::RunTest(const FString& Parameters)
{
	using namespace Libremidi4UEHotPlugTest;

	TStrongObjectPtr<ULibremidiEngineSubsystem> Subsystem(NewObject<ULibremidiEngineSubsystem>(GetTransientPackage()));
	FRecorder Recorder(*Subsystem);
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
	RunGameThreadTasks();

	TestEqual(TEXT("The four port changes reached the handlers in the order they happened"), Recorder.Sequence(), FString(TEXT("in+ in- out+ out-")));
	TestEqual(TEXT("No port change was broadcast off the game thread"), Recorder.OffTheGameThread, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLibremidiHotPlugGameThreadAtOnceTest,
	"Libremidi4UE.HotPlug.PortChangesOnTheGameThreadAreBroadcastAtOnce",
	Libremidi4UEHotPlugTest::Flags)

bool FLibremidiHotPlugGameThreadAtOnceTest::RunTest(const FString& Parameters)
{
	using namespace Libremidi4UEHotPlugTest;

	// An observer that reports its ports while it is built calls back on the game thread; those
	// changes reach the handlers before the call returns, as they always have.
	TStrongObjectPtr<ULibremidiEngineSubsystem> Subsystem(NewObject<ULibremidiEngineSubsystem>(GetTransientPackage()));
	FRecorder Recorder(*Subsystem);
	FLibremidiEngineSubsystemTestAccess::InputAdded(*Subsystem, MakePort<libremidi::input_port>("Keys"));

	TestEqual(TEXT("A port change made on the game thread reached the handler before the call returned"), Recorder.Sequence(), FString(TEXT("in+")));
	RunGameThreadTasks();
	TestEqual(TEXT("It reached the handler once"), Recorder.Sequence(), FString(TEXT("in+")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLibremidiHotPlugStoppedObserverTest,
	"Libremidi4UE.HotPlug.PortChangesOfAStoppedObserverReachNobody",
	Libremidi4UEHotPlugTest::Flags)

bool FLibremidiHotPlugStoppedObserverTest::RunTest(const FString& Parameters)
{
	using namespace Libremidi4UEHotPlugTest;

	// A change the old observer reported is still waiting for the game thread when the observer is
	// stopped (a backend switch in Project Settings, or Deinitialize). Delivered after the restart, it
	// would put a port of the old backend back after the consumers have re-read the new one.
	TStrongObjectPtr<ULibremidiEngineSubsystem> Subsystem(NewObject<ULibremidiEngineSubsystem>(GetTransientPackage()));
	FRecorder Recorder(*Subsystem);
	const libremidi::input_port In = MakePort<libremidi::input_port>("Keys");
	ULibremidiEngineSubsystem* Raw = Subsystem.Get();

	Async(EAsyncExecution::Thread, [Raw, In]()
	{
		FLibremidiEngineSubsystemTestAccess::InputAdded(*Raw, In);
	}).Wait();
	FLibremidiEngineSubsystemTestAccess::StopObserver(*Subsystem);
	RunGameThreadTasks();

	TestEqual(TEXT("A change of the stopped observer reached no handler"), Recorder.Sequence(), FString());

	// A callback of the old observer that was still running when StopObserver returned (the Windows
	// MIDI Services observer does not wait for one) reports its change after the stop, under the
	// generation the old observer was built with.
	const uint32 OldGeneration = FLibremidiEngineSubsystemTestAccess::Generation(*Subsystem);
	FLibremidiEngineSubsystemTestAccess::StopObserver(*Subsystem);
	Async(EAsyncExecution::Thread, [Raw, In, OldGeneration]()
	{
		FLibremidiEngineSubsystemTestAccess::InputAddedUnder(*Raw, In, OldGeneration);
	}).Wait();
	RunGameThreadTasks();

	TestEqual(TEXT("A change reported by the stopped observer after the stop reached no handler"), Recorder.Sequence(), FString());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
