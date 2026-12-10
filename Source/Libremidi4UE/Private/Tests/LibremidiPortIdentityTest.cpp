// Copyright (c) 2025-2026, YUKI TAKA. All rights reserved.
// Licensed under the BSD 2-Clause License. See LICENSE file for details.
//
// LibremidiPortIdentityTest.cpp
//
// Automation tests for the Windows MIDI Services port identity the wrapper adopts as is from the
// pinned libremidi (upstream PR chain #289-#293, ADR-0011): one port per endpoint, UMP group and
// direction; PortHandle = group 0..15; ClientHandle = -1; Ordinal = group (0-based, no shift).
// Tests 1-3 are pure data (libremidi::port_information built the way the chain's
// winmidi/group_ports.hpp make_group_ports builds it), no device and no MIDI service. Test 4 asks
// libremidi which UMP backends are available on this machine and skips where the API cannot be.
//
// The expected FindClosestPort scores were computed by replicating port_heuristic_matcher::calculate
// (include/libremidi/port_comparison.hpp at the pin) for these fixtures; the scoring weights are
// libremidi's, not this plugin's. A libremidi bump that changes the weights turns these red on
// purpose: the result is then re-derived and the README's FindClosestPort section re-checked.
//
// Registered under "Libremidi4UE.PortIdentity.*".

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "LibremidiTypes.h"
#include "Misc/Paths.h"
#include "HAL/PlatformMisc.h"

THIRD_PARTY_INCLUDES_START
#if defined(__APPLE__) // see LibremidiEngineSubsystem.h: shadow Carbon's FVector during libremidi include (UE 5.8)
#define FVector FVector_CarbonShadow_DoNotUse
#endif
#include <libremidi/libremidi.hpp>
#if defined(__APPLE__)
#undef FVector
#endif
THIRD_PARTY_INCLUDES_END

#include <string>
#include <vector>

namespace Libremidi4UEPortIdentityTest
{
	static constexpr EAutomationTestFlags Flags =
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

	// A Windows MIDI Services port as the chain's observer reports it: endpoint device ID in `device`,
	// UMP group in `port`, client -1, PortName = block name, DisplayName = "<device> (Group n, <block>)"
	// with n = group + 1 (group_ports.hpp make_group_ports).
	static libremidi::port_information MakeWmsPort(
		const std::string& EndpointId, const std::string& DeviceName, uint32 Group, const std::string& BlockName)
	{
		libremidi::port_information P;
		P.api = libremidi::API::WINDOWS_MIDI_SERVICES;
		P.container = libremidi::container_identifier{libremidi::uuid{{
			0x1d, 0x2c, 0x3b, 0x4a, 0x59, 0x68, 0x77, 0x86, 0x95, 0xa4, 0xb3, 0xc2, 0xd1, 0xe0, 0xf0, 0x01}}};
		P.device = libremidi::device_identifier{EndpointId};
		P.port = Group;
		P.client = static_cast<libremidi::client_handle>(-1);
		P.manufacturer = "";
		P.device_name = DeviceName;
		P.port_name = BlockName;
		P.display_name = DeviceName + " (Group " + std::to_string(Group + 1) + ", " + BlockName + ")";
		P.type = libremidi::transport_type::hardware;
		return P;
	}

	// One endpoint, groups 0..3, distinct block names.
	static TArray<FLibremidiPortInfo> MakeFourGroupDevice(const std::string& EndpointId)
	{
		TArray<FLibremidiPortInfo> Ports;
		const char* Blocks[] = {"Keys", "Pads", "Faders", "Lights"};
		for (uint32 Group = 0; Group < 4; ++Group)
		{
			Ports.Emplace(MakeWmsPort(EndpointId, "Test Device", Group, Blocks[Group]));
		}
		return Ports;
	}

	// A port deserialized from saved fields only (the way Thal reconstructs a saved row): API
	// unspecified, PortHandle -1, names set.
	static FLibremidiPortInfo MakeNamesOnly(const FString& DisplayName, const FString& PortName, const FString& DeviceName)
	{
		FLibremidiPortInfo Info;
		Info.DisplayName = DisplayName;
		Info.PortName = PortName;
		Info.DeviceName = DeviceName;
		Info.PortHandle = -1;
		return Info;
	}
}

// ---------------------------------------------------------------------------------------------
// 1. Identity mapping: port_information -> FLibremidiPortInfo -> port_information.
// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLibremidiPortIdentityMappingTest,
	"Libremidi4UE.PortIdentity.WmsGroupMapping", Libremidi4UEPortIdentityTest::Flags)

bool FLibremidiPortIdentityMappingTest::RunTest(const FString& Parameters)
{
	using namespace Libremidi4UEPortIdentityTest;

	const libremidi::port_information Source = MakeWmsPort("\\\\?\\swd#midisrv#midiu_test_0001", "Test Device", 3, "Lights");
	const FLibremidiPortInfo Info(Source);

	TestEqual(TEXT("PortHandle is the UMP group"), static_cast<int64>(Info.GetPortHandle()), static_cast<int64>(3));
	TestEqual(TEXT("Ordinal is the UMP group, 0-based, no shift"), static_cast<int64>(Info.GetOrdinal()), static_cast<int64>(3));
	TestEqual(TEXT("ClientHandle is -1"), Info.ClientHandle, static_cast<int64>(-1));
	TestTrue(TEXT("GetClientHandle round-trips -1 as all bits set"), Info.GetClientHandle() == ~0ull);
	TestEqual(TEXT("DisplayName"), Info.GetDisplayName(), FString(TEXT("Test Device (Group 4, Lights)")));
	TestEqual(TEXT("PortName is the block name"), Info.GetPortName(), FString(TEXT("Lights")));
	TestTrue(TEXT("DeviceId is the endpoint device ID string"), Info.DeviceId.Type == ELibremidiDeviceIdentifierType::String);

	const libremidi::port_information Back = Info.ToPortInformation();
	TestTrue(TEXT("round trip: api"), Back.api == Source.api);
	TestTrue(TEXT("round trip: container"), Back.container == Source.container);
	TestTrue(TEXT("round trip: device"), Back.device == Source.device);
	TestTrue(TEXT("round trip: port"), Back.port == Source.port);
	TestTrue(TEXT("round trip: client stays -1, never 0"), Back.client == Source.client && Back.client != 0);
	TestTrue(TEXT("round trip: manufacturer"), Back.manufacturer == Source.manufacturer);
	TestTrue(TEXT("round trip: device_name"), Back.device_name == Source.device_name);
	TestTrue(TEXT("round trip: port_name"), Back.port_name == Source.port_name);
	TestTrue(TEXT("round trip: display_name"), Back.display_name == Source.display_name);
	TestTrue(TEXT("round trip: type"), Back.type == Source.type);

	// A port serialized under the earlier identity (terminal block number, client 0) keeps client 0;
	// libremidi's resolve_group (winmidi/group_ports.hpp) refuses client == 0, so it never opens as a group.
	FLibremidiPortInfo Legacy = Info;
	Legacy.ClientHandle = 0;
	TestTrue(TEXT("legacy client 0 is preserved, not rewritten to -1"), Legacy.ToPortInformation().client == 0);
	return true;
}

// ---------------------------------------------------------------------------------------------
// 2. FindClosestPort over the groups of one endpoint.
// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLibremidiPortIdentityClosestGroupTest,
	"Libremidi4UE.PortIdentity.FindClosestPortGroups", Libremidi4UEPortIdentityTest::Flags)

bool FLibremidiPortIdentityClosestGroupTest::RunTest(const FString& Parameters)
{
	using namespace Libremidi4UEPortIdentityTest;
	const TArray<FLibremidiPortInfo> Candidates = MakeFourGroupDevice("midiu_test_device_a");

	// (a) A live candidate with Api set finds itself: every name exact plus the handle.
	{
		const FLibremidiPortInfo::FMatchResult R = Candidates[2].FindClosestPort(TArrayView<const FLibremidiPortInfo>(Candidates));
		TestEqual(TEXT("(a) live target picks itself"), R.Index, 2);
		TestEqual(TEXT("(a) score = 3 exact names + handle"), R.Score, 3 * 400 + 50);
	}

	// (b) Names only (Thal-style reconstruction: Api unspecified, handle -1), names intact.
	{
		const FLibremidiPortInfo Target = MakeNamesOnly(TEXT("Test Device (Group 3, Faders)"), TEXT("Faders"), TEXT("Test Device"));
		const FLibremidiPortInfo::FMatchResult R = Target.FindClosestPort(TArrayView<const FLibremidiPortInfo>(Candidates));
		TestEqual(TEXT("(b) names-only target picks the group whose names are equal"), R.Index, 2);
		TestEqual(TEXT("(b) score = 3 exact names"), R.Score, 1200);
	}

	// (c) The block was renamed ("Pads" -> "Pads XL"); the handle is known (Api set, group 1).
	{
		FLibremidiPortInfo Target(MakeWmsPort("midiu_test_device_a", "Test Device", 1, "Pads XL"));
		const FLibremidiPortInfo::FMatchResult R = Target.FindClosestPort(TArrayView<const FLibremidiPortInfo>(Candidates));
		TestEqual(TEXT("(c) renamed block still picks its group"), R.Index, 1);
		TestEqual(TEXT("(c) score (computed: 1038; siblings 606, 620, 593)"), R.Score, 1038);
	}

	// (d) A row saved under the earlier identity on this machine (2026-12-09 ThalLocal.ini, Erae 2):
	//     old names, names only. The current endpoint lists "Erae 2" on group 0 and "Erae 2 MIDI (MPE)"
	//     on group 1. The matcher picks group 1 by name similarity (558 vs 518): a fuzzy match cannot
	//     tell which group an old row meant, which is why Thal re-matches legacy rows by an exact rule
	//     and never by this score (ADR-0011, Thal's identity-generation ADR).
	{
		TArray<FLibremidiPortInfo> Erae;
		Erae.Emplace(MakeWmsPort("midiu_ks_erae", "Erae 2", 0, "Erae 2"));
		Erae.Emplace(MakeWmsPort("midiu_ks_erae", "Erae 2", 1, "Erae 2 MIDI (MPE)"));
		const FLibremidiPortInfo Target = MakeNamesOnly(TEXT("Erae 2 MIDI 0"), TEXT("Erae 2 MIDI"), TEXT("Erae 2"));
		const FLibremidiPortInfo::FMatchResult R = Target.FindClosestPort(TArrayView<const FLibremidiPortInfo>(Erae));
		TestEqual(TEXT("(d) stale old-style names: the best score is the MPE group"), R.Index, 1);
		TestEqual(TEXT("(d) score (computed: 558; group 0 scores 518)"), R.Score, 558);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------
// 3. Two units of the same model: the endpoint device ID is not scored on Windows MIDI Services.
// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLibremidiPortIdentitySameModelTest,
	"Libremidi4UE.PortIdentity.SameModelUnits", Libremidi4UEPortIdentityTest::Flags)

bool FLibremidiPortIdentitySameModelTest::RunTest(const FString& Parameters)
{
	using namespace Libremidi4UEPortIdentityTest;

	TArray<FLibremidiPortInfo> Candidates;
	Candidates.Emplace(MakeWmsPort("midiu_unit_a", "Test Device", 0, "Keys"));
	Candidates.Emplace(MakeWmsPort("midiu_unit_b", "Test Device", 0, "Keys"));

	// The target is unit B's own live port. port_heuristic_matcher scores `device` only for CoreMIDI and
	// WinMM, so both units score the same (names + handle) and the first candidate wins the tie.
	const FLibremidiPortInfo Target(MakeWmsPort("midiu_unit_b", "Test Device", 0, "Keys"));
	const FLibremidiPortInfo::FMatchResult R = Target.FindClosestPort(TArrayView<const FLibremidiPortInfo>(Candidates));
	TestEqual(TEXT("equal scores: the first unit wins, the device ID does not discriminate"), R.Index, 0);
	TestEqual(TEXT("score = 3 exact names + handle"), R.Score, 1250);
	return true;
}

// ---------------------------------------------------------------------------------------------
// 4. Windows only: the backend list offers Windows MIDI Services where it can run.
// ---------------------------------------------------------------------------------------------

#if PLATFORM_WINDOWS && WITH_WINDOWS_MIDI_SERVICES

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLibremidiPortIdentityWmsAvailableTest,
	"Libremidi4UE.PortIdentity.WmsBackendAvailable", Libremidi4UEPortIdentityTest::Flags)

bool FLibremidiPortIdentityWmsAvailableTest::RunTest(const FString& Parameters)
{
	// Environment-dependent. libremidi's runtime gate (winmidi/helpers.hpp runtime_available) needs
	// Windows build 26200 or later and an activatable MidiApi factory; on a machine where the API is
	// not in-box the factory comes from the app-local DLL the Libremidi4UE module preloads at startup.
	TArray<FString> Parts;
	FPlatformMisc::GetOSVersion().ParseIntoArray(Parts, TEXT("."));
	const int32 Build = Parts.Num() > 2 ? FCString::Atoi(*Parts[2]) : 0;
	const FString Dll = FPaths::Combine(FPaths::ProjectDir(), TEXT("ThirdParty/WindowsMidiServices/Win64/bin/Windows.Devices.Midi2.dll"));
	if (Build < 26200 || !FPaths::FileExists(Dll))
	{
		AddInfo(FString::Printf(TEXT("Skipped: OS build %d (needs 26200) or no app-local runtime at %s."), Build, *Dll));
		return true;
	}

	const std::vector<libremidi::API> Apis = libremidi::available_ump_apis();
	bool bFound = false;
	for (const libremidi::API Api : Apis)
	{
		bFound |= Api == libremidi::API::WINDOWS_MIDI_SERVICES;
	}
	TestTrue(TEXT("available_ump_apis() lists WINDOWS_MIDI_SERVICES (build >= 26200, runtime preloaded)"), bFound);
	return true;
}

#endif // PLATFORM_WINDOWS && WITH_WINDOWS_MIDI_SERVICES

#endif // WITH_DEV_AUTOMATION_TESTS
