// Copyright (c) 2025-2026, YUKI TAKA. All rights reserved.
// Licensed under the BSD 2-Clause License. See LICENSE file for details.
//
// LibremidiChainEquivalenceTest.cpp
//
// The assertions of the fork units dropped when the libremidi pin moved to upstream master plus PR
// chain #289-#293 (ADR-0011), ported onto the chain's WinRT-free pieces so they run on every verify
// and add no fork delta (ADR-0003 rule 3 as amended by ADR-0011: how a test reaches the code is
// adapted; what it asserts changes only for an accepted difference, which the check names).
// Sources of the ported assertions (fork commits, test files):
//   312ae76  tests/unit/winmidi_ump_batch.cpp     -> InputDispatch
//   d392388  tests/unit/winmidi_output_group.cpp  -> OutputGroup
//   7681302  tests/unit/midi_stream_decoder.cpp   -> StreamBounds
//   5159334  tests/unit/conversion.cpp            -> Cmidi2SysexBounds
//   a3ad076  tests/unit/rawio.cpp                 -> Midi1SysexReassembly
// Where the chain behaves differently by an ACCEPTED difference, the check asserts the chain's
// behaviour and names the difference (D1..D14); the list with the reasons is in
// Docs/audit-upstream-chain-2026-12.md. Every other check asserts what the fork's test asserted.
//
// InputDispatch drives libremidi::next_ump_group_run and midi2::input_state_machine exactly as the
// Windows MIDI Services receive path does (winmidi/session.hpp, the subscriber's receive(), at the
// pin): one timestamp per service callback, one on_bytes call per contiguous run of the port's group.
// That loop is restated in DispatchLikeWinmidiReceive below because session.hpp needs WinRT and a
// live connection; re-compare it with session.hpp on every libremidi pin bump.
//
// Registered under "Libremidi4UE.ChainEquivalence.*".

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// Third-party headers go inside THIRD_PARTY_INCLUDES like every wrapper include of libremidi: the
// inline cmidi2 helpers this file instantiates trip C4702 (unreachable code) under UE's warning set.
THIRD_PARTY_INCLUDES_START
#if defined(__APPLE__) // see LibremidiEngineSubsystem.h: shadow Carbon's FVector during libremidi include (UE 5.8)
#define FVector FVector_CarbonShadow_DoNotUse
#endif
#include <libremidi/libremidi.hpp>
#include <libremidi/detail/conversion.hpp>
#include <libremidi/detail/midi_stream_decoder.hpp>
#include <libremidi/detail/ump_stream.hpp>
#if defined(__APPLE__)
#undef FVector
#endif
THIRD_PARTY_INCLUDES_END

#include <chrono>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace Libremidi4UEChainEquivalenceTest
{
	static constexpr EAutomationTestFlags Flags =
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

	using FWords = std::vector<uint32_t>;
	using FBytes = std::vector<uint8_t>;

	// UMP builders. G = group, C = channel.
	constexpr uint32_t Mt2NoteOn(uint8_t G, uint8_t Note = 60, uint8_t C = 0)
	{
		return 0x20900000u | (uint32_t(G) << 24) | (uint32_t(C) << 16) | (uint32_t(Note) << 8) | 0x40;
	}
	constexpr uint32_t Mt2Cc(uint8_t G, uint8_t Cc, uint8_t Value)
	{
		return 0x20B00000u | (uint32_t(G) << 24) | (uint32_t(Cc) << 8) | Value;
	}
	constexpr uint32_t Mt1System(uint8_t G, uint8_t Status)
	{
		return 0x10000000u | (uint32_t(G) << 24) | (uint32_t(Status) << 16);
	}
	constexpr uint32_t WithGroup(uint32_t W0, uint8_t G)
	{
		return (W0 & 0xF0FFFFFFu) | (uint32_t(G) << 24);
	}

	// SysEx7 packets carrying Data on group G: Complete, or Start, Continue..., End.
	static FWords Sysex7Of(const FBytes& Data, uint8_t G = 0)
	{
		FWords Words;
		const size_t N = Data.size();
		size_t Pos = 0;
		do
		{
			const size_t Len = std::min<size_t>(6, N - Pos);
			const uint32_t Status = (Pos == 0) ? ((Len == N) ? 0x0 : 0x1) : ((Pos + Len == N) ? 0x3 : 0x2);
			uint8_t B[6]{};
			for (size_t I = 0; I < Len; ++I)
			{
				B[I] = Data[Pos + I];
			}
			Words.push_back(0x30000000u | (uint32_t(G) << 24) | (Status << 20) | (uint32_t(Len) << 16) | (uint32_t(B[0]) << 8) | B[1]);
			Words.push_back((uint32_t(B[2]) << 24) | (uint32_t(B[3]) << 16) | (uint32_t(B[4]) << 8) | B[5]);
			Pos += Len;
		} while (Pos < N);
		return Words;
	}

	// N data bytes; byte I is (I + 1) & 0x7F (the dispatch tests) or I & 0x7F (the cmidi2 tests).
	static FBytes Pattern(size_t N, int Offset)
	{
		FBytes Data(N);
		for (size_t I = 0; I < N; ++I)
		{
			Data[I] = static_cast<uint8_t>((I + Offset) & 0x7F);
		}
		return Data;
	}

	static FWords Concat(std::initializer_list<FWords> Parts)
	{
		FWords V;
		for (const FWords& P : Parts)
		{
			V.insert(V.end(), P.begin(), P.end());
		}
		return V;
	}

	static int32 GroupNibble(uint32_t W0) { return static_cast<int32>((W0 >> 24) & 0xF); }

	// A real ump_input_configuration and midi2::input_state_machine, as the winmidi input holds them,
	// with recorders on both callbacks.
	struct FInput
	{
		libremidi::ump_input_configuration Conf;
		std::vector<libremidi::ump> Messages;
		std::vector<FWords> Raw;
		std::vector<int64_t> RawTimestamps;
		libremidi::midi2::input_state_machine Processing{Conf};

		FInput()
		{
			Conf.on_message = [this](libremidi::ump&& M) { Messages.push_back(M); };
			Conf.on_raw_data = [this](std::span<const uint32_t> W, libremidi::timestamp Ts)
			{
				Raw.emplace_back(W.begin(), W.end());
				RawTimestamps.push_back(Ts);
			};
			Conf.ignore_sysex = false;
			Conf.ignore_timing = false;
			Conf.ignore_sensing = false;
			Conf.midi1_channel_events_to_midi2 = false;
			Conf.timestamps = libremidi::timestamp_mode::Absolute;
		}

		// One service callback (Ns already in nanoseconds) on a port of group Group. Restates
		// winmidi/session.hpp receive() at the pin, without the gate. A negative Group exercises
		// next_ump_group_run's own contract ("a negative group accepts all packets"); no winmidi path
		// passes one at the pin: a port passes its group 0..15 and the virtual input passes 0
		// (winmidi/midi_in.hpp, open_virtual_port, port_receiver(configuration, 0)).
		void DispatchLikeWinmidiReceive(const FWords& Batch, int Group, uint64_t Ns = 1000)
		{
			std::span<const uint32_t> Words(Batch.data(), Batch.size());
			std::span<const uint32_t> Run = libremidi::next_ump_group_run(Words, Group);
			if (Run.empty())
			{
				return;
			}
			constexpr libremidi::timestamp_backend_info Info{.has_absolute_timestamps = true};
			const int64_t Ts = Processing.timestamp<Info>([Ns] { return static_cast<int64_t>(Ns); }, 0);
			do
			{
				Processing.on_bytes(Run, Ts);
				Run = libremidi::next_ump_group_run(Words, Group);
			} while (!Run.empty());
		}

		uint32_t Type(size_t I) const { return Messages.at(I).data[0] >> 28; }
		int32 Grp(size_t I) const { return GroupNibble(Messages.at(I).data[0]); }
		std::vector<int64_t> Timestamps() const
		{
			std::vector<int64_t> V;
			for (const libremidi::ump& M : Messages)
			{
				V.push_back(M.timestamp);
			}
			return V;
		}
	};

	static int64_t SteadyNowNs()
	{
		namespace clk = std::chrono;
		return clk::duration_cast<clk::nanoseconds>(clk::steady_clock::now().time_since_epoch()).count();
	}
}

// ---------------------------------------------------------------------------------------------
// 312ae76: Windows MIDI Services input dispatch.
// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLibremidiChainInputDispatchTest,
	"Libremidi4UE.ChainEquivalence.InputDispatch", Libremidi4UEChainEquivalenceTest::Flags)

bool FLibremidiChainInputDispatchTest::RunTest(const FString& Parameters)
{
	using namespace Libremidi4UEChainEquivalenceTest;

	// Mutation guard of the fork: a 9-byte SysEx (Start + End, 4 words) in one batch yields two
	// messages, one per packet. D1: on_raw_data is called once per run of the port's group (here the
	// whole batch, 4 words), not once per message.
	{
		FInput In;
		const FWords Words = Sysex7Of(Pattern(9, 1));
		TestEqual(TEXT("9-byte SysEx is 4 words"), static_cast<int64>(Words.size()), static_cast<int64>(4));
		In.DispatchLikeWinmidiReceive(Words, 0);
		if (TestEqual(TEXT("one message per packet"), static_cast<int64>(In.Messages.size()), static_cast<int64>(2)))
		{
			TestTrue(TEXT("packet 1 words"), In.Messages[0].data[0] == Words[0] && In.Messages[0].data[1] == Words[1]);
			TestTrue(TEXT("packet 1 carries nothing of packet 2"), In.Messages[0].data[2] == 0 && In.Messages[0].data[3] == 0);
			TestTrue(TEXT("packet 2 words"), In.Messages[1].data[0] == Words[2] && In.Messages[1].data[1] == Words[3]);
		}
		TestTrue(TEXT("D1: on_raw_data once per run, with the whole run"), In.Raw.size() == 1 && In.Raw[0] == Words);
	}

	// SysEx7 batches of 4, 6, 8 and 10 words yield every packet in order, on a group port and under
	// the helper's negative-group contract.
	for (const size_t Bytes : {size_t(9), size_t(17), size_t(23), size_t(29)})
	{
		for (const int Group : {-1, 0})
		{
			FInput In;
			const FWords Words = Sysex7Of(Pattern(Bytes, 1));
			In.DispatchLikeWinmidiReceive(Words, Group);
			const size_t Packets = Words.size() / 2;
			const FString What = FString::Printf(TEXT("%d bytes, group %d"), static_cast<int32>(Bytes), Group);
			if (TestEqual(*(What + TEXT(": every packet")), static_cast<int64>(In.Messages.size()), static_cast<int64>(Packets)))
			{
				for (size_t I = 0; I < Packets; ++I)
				{
					TestTrue(*(What + TEXT(": packet in order")),
						In.Messages[I].data[0] == Words[2 * I] && In.Messages[I].data[1] == Words[2 * I + 1] && In.Messages[I].timestamp == 1000);
				}
			}
			TestEqual(*(What + TEXT(": D1 one raw run")), static_cast<int64>(In.Raw.size()), static_cast<int64>(1));
		}
	}

	// A burst of channel messages yields every message, kept or upgraded to MIDI 2.
	{
		FWords Words;
		for (uint8_t I = 0; I < 8; ++I)
		{
			Words.push_back(Mt2Cc(0, static_cast<uint8_t>(20 + I), I));
		}
		FInput Kept;
		Kept.DispatchLikeWinmidiReceive(Words, 0);
		if (TestEqual(TEXT("burst: 8 messages kept"), static_cast<int64>(Kept.Messages.size()), static_cast<int64>(8)))
		{
			for (size_t I = 0; I < 8; ++I)
			{
				TestTrue(TEXT("burst: message kept as sent"), Kept.Messages[I].data[0] == Words[I]);
			}
		}
		TestTrue(TEXT("burst: D1 one raw run of 8 words"), Kept.Raw.size() == 1 && Kept.Raw[0] == Words);

		FInput Upgraded;
		Upgraded.Conf.midi1_channel_events_to_midi2 = true;
		Upgraded.DispatchLikeWinmidiReceive(Words, 0);
		if (TestEqual(TEXT("burst: 8 messages upgraded"), static_cast<int64>(Upgraded.Messages.size()), static_cast<int64>(8)))
		{
			for (size_t I = 0; I < 8; ++I)
			{
				TestTrue(TEXT("burst: upgraded to MT 4, controller kept"),
					Upgraded.Type(I) == 0x4 && ((Upgraded.Messages[I].data[0] >> 8) & 0x7F) == 20 + I);
			}
		}
		TestTrue(TEXT("burst: on_raw_data is not transformed"), Upgraded.Raw.size() == 1 && Upgraded.Raw[0] == Words);
	}

	// The group verdict is per message.
	{
		FInput In;
		const FWords Words{Mt2NoteOn(0, 60), Mt2NoteOn(1, 61), Mt2NoteOn(2, 62), Mt2NoteOn(1, 63)};
		In.DispatchLikeWinmidiReceive(Words, 1);
		if (TestEqual(TEXT("mixed groups: only the port's group"), static_cast<int64>(In.Messages.size()), static_cast<int64>(2)))
		{
			TestTrue(TEXT("mixed groups: the two group-1 notes"), In.Messages[0].data[0] == Words[1] && In.Messages[1].data[0] == Words[3]);
		}
		TestTrue(TEXT("mixed groups: filtered messages do not reach on_raw_data"),
			In.Raw.size() == 2 && In.Raw[0] == FWords{Words[1]} && In.Raw[1] == FWords{Words[3]});
	}
	{
		// D2: a port is one group (#290). A block spanning groups 2..4 is three ports, each taking its own.
		FWords Words;
		for (uint8_t G = 0; G < 16; ++G)
		{
			Words.push_back(Mt2NoteOn(G, static_cast<uint8_t>(60 + G)));
		}
		for (const int Group : {2, 3, 4})
		{
			FInput In;
			In.DispatchLikeWinmidiReceive(Words, Group);
			TestTrue(*FString::Printf(TEXT("D2: the group-%d port takes exactly its group"), Group),
				In.Messages.size() == 1 && In.Grp(0) == Group);
		}
	}
	{
		FInput In;
		const FWords Words = Concat({Sysex7Of(Pattern(9, 1), 3), Sysex7Of(Pattern(9, 1), 0), {Mt2NoteOn(3)}});
		In.DispatchLikeWinmidiReceive(Words, 0);
		TestTrue(TEXT("a SysEx on another group is dropped whole, the port's SysEx passes"),
			In.Messages.size() == 2 && In.Grp(0) == 0 && In.Grp(1) == 0 && In.Type(0) == 0x3);
	}

	// Groupless (MT 0xF, MT 0x0) and reserved (0x6, 0xE) types.
	{
		const FWords Words = Concat({{0xF0000101, 0xFFFFFFFF, 0x00000000, 0x00000000}, {0x00200123}, {0x60000000}, {0xE0000000, 1, 2, 3}, {Mt2NoteOn(0)}});
		FInput Filtered;
		Filtered.DispatchLikeWinmidiReceive(Words, 0);
		TestTrue(TEXT("groupless and reserved types are dropped on a group port"),
			Filtered.Messages.size() == 1 && Filtered.Messages[0].data[0] == Mt2NoteOn(0) && Filtered.Raw.size() == 1);

		// The helper's negative-group contract, not a winmidi port: every packet passes.
		FInput Unfiltered;
		Unfiltered.DispatchLikeWinmidiReceive(Words, -1);
		TestTrue(TEXT("next_ump_group_run with a negative group passes all five"),
			Unfiltered.Messages.size() == 5 && Unfiltered.Type(0) == 0xF && Unfiltered.Type(1) == 0x0 &&
			Unfiltered.Type(2) == 0x6 && Unfiltered.Type(3) == 0xE && Unfiltered.Type(4) == 0x2);

		// D14: the virtual input is a group-0 port at the pin (open_virtual_port constructs
		// port_receiver(configuration, 0), winmidi/midi_in.hpp), so it drops groupless and reserved
		// types and every other group like any group-0 port; the fork's virtual input took every group.
		FInput VirtualInput;
		VirtualInput.DispatchLikeWinmidiReceive(Concat({Words, {Mt2NoteOn(1)}}), 0);
		TestTrue(TEXT("D14: the virtual input (group 0) delivers only the group-0 note"),
			VirtualInput.Messages.size() == 1 && VirtualInput.Messages[0].data[0] == Mt2NoteOn(0) &&
			VirtualInput.Raw.size() == 1 && VirtualInput.Raw[0] == FWords{Mt2NoteOn(0)});
	}

	// Framing.
	{
		FInput In;
		In.DispatchLikeWinmidiReceive({Mt2NoteOn(0), 0x40903C00}, 0);
		TestTrue(TEXT("a message cut short by the end of the batch is dropped"),
			In.Messages.size() == 1 && In.Messages[0].data[0] == Mt2NoteOn(0) && In.Messages[0].data[1] == 0 &&
			In.Raw.size() == 1 && In.Raw[0].size() == 1);
	}
	{
		const FWords Padded{0, Mt2NoteOn(0, 60), 0, 0, Mt2NoteOn(0, 61), 0};
		FInput Filtered;
		Filtered.DispatchLikeWinmidiReceive(Padded, 0);
		TestTrue(TEXT("NOOP padding is skipped on a group port"),
			Filtered.Messages.size() == 2 && Filtered.Messages[0].data[0] == Mt2NoteOn(0, 60) && Filtered.Messages[1].data[0] == Mt2NoteOn(0, 61));

		// D3, the helper's negative-group contract: next_ump_group_run hands NOOP (MT 0x0) to on_bytes,
		// which delivers each NOOP word as a Utility message with ignore_timing off and only the notes
		// with it on (libremidi's default). No winmidi port reaches this at the pin (none passes a
		// negative group); on every winmidi port NOOP padding is skipped, as checked just above.
		FInput Unfiltered;
		Unfiltered.DispatchLikeWinmidiReceive(Padded, -1);
		TestEqual(TEXT("D3: with a negative group NOOPs reach on_bytes when timing is not ignored"), static_cast<int64>(Unfiltered.Messages.size()), static_cast<int64>(6));
		FInput UnfilteredIgnoreTiming;
		UnfilteredIgnoreTiming.Conf.ignore_timing = true;
		UnfilteredIgnoreTiming.DispatchLikeWinmidiReceive(Padded, -1);
		TestEqual(TEXT("D3: with a negative group and ignore_timing only the two notes"), static_cast<int64>(UnfilteredIgnoreTiming.Messages.size()), static_cast<int64>(2));
	}
	{
		FInput In;
		In.DispatchLikeWinmidiReceive({}, 0);
		In.DispatchLikeWinmidiReceive({}, -1);
		TestTrue(TEXT("an empty batch delivers nothing"), In.Messages.empty() && In.Raw.empty());
	}
	{
		// D4: next_ump_group_run has no "size 0 ends the walk" guard (ADR-0005 rule 1); it cannot loop
		// only because every message type has a non-zero size. That property is what is asserted.
		using namespace libremidi;
		for (uint32_t Mt = 0; Mt < 16; ++Mt)
		{
			const size_t Size = cmidi2_ump_get_num_bytes(Mt << 28);
			TestTrue(*FString::Printf(TEXT("D4: MT 0x%X has a size of 4, 8, 12 or 16 bytes"), Mt),
				Size == 4 || Size == 8 || Size == 12 || Size == 16);
		}
	}

	// Ignore flags apply per message.
	{
		const FWords Words = Concat({Sysex7Of(Pattern(9, 1)), {Mt1System(0, 0xF8)}, {Mt1System(0, 0xFE)}, {Mt2NoteOn(0)}});
		FInput All;
		All.DispatchLikeWinmidiReceive(Words, 0);
		TestEqual(TEXT("nothing ignored: 5 messages"), static_cast<int64>(All.Messages.size()), static_cast<int64>(5));

		FInput Note;
		Note.Conf.ignore_sysex = true;
		Note.Conf.ignore_timing = true;
		Note.Conf.ignore_sensing = true;
		Note.DispatchLikeWinmidiReceive(Words, 0);
		TestTrue(TEXT("everything but the note ignored"), Note.Messages.size() == 1 && Note.Messages[0].data[0] == Mt2NoteOn(0));
		TestTrue(TEXT("D1: on_raw_data is not filtered by the ignore flags (one run, all 7 words)"), Note.Raw.size() == 1 && Note.Raw[0] == Words);
	}

	// Timestamp modes.
	{
		const FWords Words{Mt2NoteOn(0, 60), Mt2NoteOn(0, 61), Mt2NoteOn(0, 62)};
		FInput None;
		None.Conf.timestamps = libremidi::timestamp_mode::NoTimestamp;
		None.DispatchLikeWinmidiReceive(Words, 0, 5000);
		TestTrue(TEXT("NoTimestamp"), None.Timestamps() == std::vector<int64_t>{0, 0, 0});

		FInput Absolute;
		Absolute.DispatchLikeWinmidiReceive(Words, 0, 5000);
		TestTrue(TEXT("Absolute: the service timestamp, once per batch"), Absolute.Timestamps() == std::vector<int64_t>{5000, 5000, 5000});
		TestTrue(TEXT("Absolute: D1 one raw run"), Absolute.RawTimestamps == std::vector<int64_t>{5000});

		// D5: the timestamp is computed once per service callback and every message of it carries it.
		FInput Relative;
		Relative.Conf.timestamps = libremidi::timestamp_mode::Relative;
		Relative.DispatchLikeWinmidiReceive(Words, 0, 5000);
		Relative.DispatchLikeWinmidiReceive(Words, 0, 8000);
		TestTrue(TEXT("D5: Relative, one delta per batch"), Relative.Timestamps() == std::vector<int64_t>{0, 0, 0, 3000, 3000, 3000});

		FInput Monotonic;
		Monotonic.Conf.timestamps = libremidi::timestamp_mode::SystemMonotonic;
		const int64_t Before = SteadyNowNs();
		Monotonic.DispatchLikeWinmidiReceive(Words, 0, 5000);
		const int64_t After = SteadyNowNs();
		bool bInWindow = Monotonic.Messages.size() == 3;
		for (const int64_t Ts : Monotonic.Timestamps())
		{
			bInWindow &= Ts >= Before && Ts <= After;
		}
		TestTrue(TEXT("SystemMonotonic: the system clock at dispatch time"), bInWindow);

		FInput Frame;
		Frame.Conf.timestamps = libremidi::timestamp_mode::AudioFrame;
		Frame.DispatchLikeWinmidiReceive(Words, 0, 5000);
		TestTrue(TEXT("AudioFrame: no samples on this backend"), Frame.Timestamps() == std::vector<int64_t>{0, 0, 0});

		FInput Custom;
		std::vector<int64_t> Seen;
		Custom.Conf.timestamps = libremidi::timestamp_mode::Custom;
		Custom.Conf.get_timestamp = [&Seen](int64_t T) { Seen.push_back(T); return T + 1; };
		Custom.DispatchLikeWinmidiReceive(Words, 0, 5000);
		TestTrue(TEXT("D5: Custom is called once per batch with the service timestamp"), Seen == std::vector<int64_t>{5000});
		TestTrue(TEXT("Custom: its result on every message"), Custom.Timestamps() == std::vector<int64_t>{5001, 5001, 5001});
	}
	return true;
}

// ---------------------------------------------------------------------------------------------
// d392388: the group an output sends on.
// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLibremidiChainOutputGroupTest,
	"Libremidi4UE.ChainEquivalence.OutputGroup", Libremidi4UEChainEquivalenceTest::Flags)

bool FLibremidiChainOutputGroupTest::RunTest(const FString& Parameters)
{
	using namespace Libremidi4UEChainEquivalenceTest;

	// The group-bearing set is MT 0x1-0x5 and 0xD; groupless and reserved types have no group in
	// bits 27..24 (the fork's group masks, now libremidi::ump_matches_group).
	const uint32_t Grouped[] = {0x10F80000, 0x20903C40, 0x30160021, 0x40903C00, 0x50010000, 0xD0100000};
	const uint32_t Groupless[] = {0x00200123, 0x05200123, 0xF0000101, 0xF5000101, 0x60000000, 0x65000000, 0x70000000,
		0x80000000, 0x90000000, 0xA0000000, 0xB0000000, 0xC0000000, 0xE0000000, 0xE5000000};
	for (const uint32_t W : Grouped)
	{
		for (uint8_t G = 0; G < 16; ++G)
		{
			TestTrue(TEXT("a group-bearing type belongs to its group only"),
				libremidi::ump_matches_group(WithGroup(W, G), G) && !libremidi::ump_matches_group(WithGroup(W, G), (G + 1) % 16));
		}
	}
	for (const uint32_t W : Groupless)
	{
		TestTrue(TEXT("a groupless or reserved type belongs to no group"),
			!libremidi::ump_matches_group(W, 0) && !libremidi::ump_matches_group(W, 5) && libremidi::ump_matches_group(W, -1));
	}

	// D8: explicit UMPs keep their own group (#290). The fork re-stamped a group outside the port's block
	// to the block's first group; the chain sends the caller's words unchanged, on every group and every
	// type. Stamping the port's group is the caller's job (Thal: one choke point, ADR-0011).
	{
		const FWords Stream = Concat({{Mt2NoteOn(0)}, Sysex7Of(Pattern(9, 1), 0), {0x40903C00, 0x80000000}, {0x00200123}, {Mt2NoteOn(5)}});
		FWords Written;
		const stdx::error Err = libremidi::segment_ump_stream(Stream.data(), Stream.size(),
			[&Written](const uint32_t* Ump, size_t Bytes) -> stdx::error
			{
				Written.insert(Written.end(), Ump, Ump + Bytes / 4);
				return stdx::error{};
			});
		TestTrue(TEXT("D8: a UMP stream goes out exactly as given"), Err == stdx::error{} && Written == Stream);
	}

	// MIDI 1.0 bytes: the converter writes the group it was reset to (the port's group).
	{
		auto Convert = [](libremidi::midi1_to_midi2& Converter, FBytes Bytes)
		{
			FWords Out;
			const stdx::error Err = Converter.convert(Bytes.data(), Bytes.size(), 0,
				[&Out](const uint32_t* Ump, size_t N, int64_t) { Out.assign(Ump, Ump + N); return stdx::error{}; });
			return Err == stdx::error{} && !Out.empty() ? GroupNibble(Out[0]) : -1;
		};
		libremidi::midi1_to_midi2 Converter;
		TestEqual(TEXT("the converter writes group 0 by default"), Convert(Converter, {0x91, 0x3C, 0x40}), 0);
		Converter.reset(1);
		TestEqual(TEXT("the converter writes the group it was reset to"), Convert(Converter, {0x91, 0x3C, 0x40}), 1);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------
// 7681302: spans longer or shorter than one UMP.
// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLibremidiChainStreamBoundsTest,
	"Libremidi4UE.ChainEquivalence.StreamBounds", Libremidi4UEChainEquivalenceTest::Flags)

bool FLibremidiChainStreamBoundsTest::RunTest(const FString& Parameters)
{
	using namespace Libremidi4UEChainEquivalenceTest;

	// A span longer than one UMP through on_bytes stays in bounds (the copy into ump::data[4] never
	// runs past it). D6: since upstream #284 on_bytes walks the span packet by packet, so 6 words give 3
	// messages and 8 words 4, instead of one message holding the first four words.
	const uint32_t Words[] = {0x30160021, 0x1D010101, 0x30260A01, 0x02030405, 0x30260607, 0x08090A0B, 0x30310C00, 0x00000000};
	for (const size_t N : {size_t(6), size_t(8)})
	{
		FInput In;
		In.Processing.on_bytes(std::span<const uint32_t>(Words, N), 12345);
		bool bPackets = In.Messages.size() == N / 2;
		for (size_t I = 0; bPackets && I < N / 2; ++I)
		{
			const libremidi::ump& M = In.Messages[I];
			bPackets &= M.data[0] == Words[2 * I] && M.data[1] == Words[2 * I + 1] && M.data[2] == 0 && M.data[3] == 0 && M.timestamp == 12345;
		}
		TestTrue(*FString::Printf(TEXT("D6: %d words give %d messages, one per packet"), static_cast<int32>(N), static_cast<int32>(N / 2)), bPackets);
	}

	// A packet cut short by the buffer is not sent. D7: since #292 segment_ump_stream reports the
	// truncation as an error (it returned none before); the complete packets before it are still sent.
	{
		const FWords Truncated{0x40903C00};
		FWords Written;
		auto Write = [&Written](const uint32_t* Ump, size_t Bytes) -> stdx::error
		{
			Written.insert(Written.end(), Ump, Ump + Bytes / 4);
			return stdx::error{};
		};
		const stdx::error Err = libremidi::segment_ump_stream(Truncated.data(), Truncated.size(), Write);
		TestTrue(TEXT("a cut-short packet is not sent"), Written.empty());
		TestTrue(TEXT("D7: and is reported"), Err != stdx::error{});

		const FWords Prefixed{Mt2NoteOn(0), 0x40903C00};
		const stdx::error Err2 = libremidi::segment_ump_stream(Prefixed.data(), Prefixed.size(), Write);
		TestTrue(TEXT("D7: the complete packet before it is sent, then the error"), Written == FWords{Mt2NoteOn(0)} && Err2 != stdx::error{});
	}
	return true;
}

// ---------------------------------------------------------------------------------------------
// 5159334: SysEx7 bounds of the UMP -> MIDI 1 conversion (cmidi2 through midi2_to_midi1).
// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLibremidiChainCmidi2SysexBoundsTest,
	"Libremidi4UE.ChainEquivalence.Cmidi2SysexBounds", Libremidi4UEChainEquivalenceTest::Flags)

bool FLibremidiChainCmidi2SysexBoundsTest::RunTest(const FString& Parameters)
{
	using namespace Libremidi4UEChainEquivalenceTest;

	// midi2_to_midi1 holds a 64 KiB output buffer: keep it off the stack.
	auto M1 = std::make_unique<libremidi::midi2_to_midi1>();
	FBytes Out;
	auto Convert = [&M1, &Out](const FWords& Words)
	{
		Out.clear();
		return M1->convert(Words.data(), Words.size(), 0,
			[&Out](const uint8_t* Midi, size_t Size, int64_t) { Out.assign(Midi, Midi + Size); return stdx::error{}; });
	};
	auto Expected = [](size_t N)
	{
		FBytes V{0xF0};
		const FBytes Data = Pattern(N, 0);
		V.insert(V.end(), Data.begin(), Data.end());
		V.push_back(0xF7);
		return V;
	};

	TestTrue(TEXT("500 data bytes convert"), Convert(Sysex7Of(Pattern(500, 0))) == stdx::error{} && Out == Expected(500));
	TestTrue(TEXT("1020 data bytes convert (the chain's largest)"), Convert(Sysex7Of(Pattern(1020, 0))) == stdx::error{} && Out == Expected(1020));

	// D9: cmidi2 refuses a packet when the 1024-byte buffer could not take six more bytes, so 1021..1024
	// data bytes are refused (the fork converted up to 1024).
	for (const size_t N : {size_t(1021), size_t(1024)})
	{
		TestTrue(*FString::Printf(TEXT("D9: %d data bytes are refused"), static_cast<int32>(N)),
			Convert(Sysex7Of(Pattern(N, 0))) != stdx::error{} && Out.empty());
	}
	for (const size_t N : {size_t(1025), size_t(1100)})
	{
		TestTrue(*FString::Printf(TEXT("%d data bytes are refused"), static_cast<int32>(N)),
			Convert(Sysex7Of(Pattern(N, 0))) != stdx::error{} && Out.empty());
	}

	// NOT PORTED (accepted difference D13, owner decision 2026-12-09/10): "a packet claiming more than 6
	// bytes yields at most 6". The chain does not clamp the count in cmidi2's buffered path; a direct
	// midi2_to_midi1::convert of such a packet reads and writes past the packet's six bytes, which a test
	// must not execute. libremidi's own input path drops such a packet instead (Midi1SysexReassembly).
	// Backlog row: "cmidi2 convert: count clamp + 1021..1024-byte refusal - upstream candidate (owner files)".
	return true;
}

// ---------------------------------------------------------------------------------------------
// a3ad076: a MIDI 1 reader of a UMP backend gets SysEx whole (libremidi's own converted input
// configuration, the path midi_in takes when a MIDI 1 user opens a UMP backend).
// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLibremidiChainMidi1SysexReassemblyTest,
	"Libremidi4UE.ChainEquivalence.Midi1SysexReassembly", Libremidi4UEChainEquivalenceTest::Flags)

bool FLibremidiChainMidi1SysexReassemblyTest::RunTest(const FString& Parameters)
{
	using namespace Libremidi4UEChainEquivalenceTest;

	struct FReader
	{
		std::vector<libremidi::message> Received;
		libremidi::ump_input_configuration Ump;

		FReader()
		{
			libremidi::input_configuration Midi1;
			Midi1.on_message = [this](libremidi::message&& M) { Received.push_back(M); };
			Midi1.ignore_sysex = false;
			Ump = libremidi::convert_midi1_to_midi2_input_configuration(Midi1);
		}

		// One packet per on_message call, as the UMP state machine delivers them.
		void Feed(const FWords& Words, int64_t Ts = 0)
		{
			using namespace libremidi;
			for (size_t At = 0; At < Words.size();)
			{
				const size_t N = cmidi2_ump_get_num_bytes(Words[At]) / 4;
				libremidi::ump P;
				for (size_t I = 0; I < N && At + I < Words.size(); ++I)
				{
					P.data[I] = Words[At + I];
				}
				P.timestamp = Ts;
				Ump.on_message(std::move(P));
				At += N;
			}
		}

		FBytes Bytes(size_t I) const { return FBytes(Received.at(I).bytes.begin(), Received.at(I).bytes.end()); }
	};

	// A Push 3 mode report: F0 00 21 1D 01 01 0A 01 F7, 7 data bytes = Start + End.
	const FWords Start{0x30160021, 0x1D01010A};
	const FWords End{0x30310100, 0x00000000};
	const FBytes ModeReport{0xF0, 0x00, 0x21, 0x1D, 0x01, 0x01, 0x0A, 0x01, 0xF7};

	{
		FReader R;
		R.Feed(Concat({Start, End}));
		TestTrue(TEXT("Start and End in one batch"), R.Received.size() == 1 && R.Bytes(0) == ModeReport);
	}
	{
		FReader R;
		R.Feed(Start, 100);
		const bool bNothingYet = R.Received.empty();
		R.Feed(End, 200);
		TestTrue(TEXT("Start and End in separate callbacks"), bNothingYet && R.Received.size() == 1 && R.Bytes(0) == ModeReport);
		// D10: the message carries the timestamp of the packet that completes it (the fork kept the Start's).
		TestTrue(TEXT("D10: the End packet's timestamp"), R.Received.size() == 1 && R.Received[0].timestamp == 200);
	}
	{
		FReader R;
		const FBytes Data = Pattern(29, 1);
		FBytes Expect{0xF0};
		Expect.insert(Expect.end(), Data.begin(), Data.end());
		Expect.push_back(0xF7);
		R.Feed(Sysex7Of(Data));
		TestTrue(TEXT("Start, Continue, End (29 bytes)"), R.Received.size() == 1 && R.Bytes(0) == Expect);
	}
	{
		FReader R;
		R.Feed({0x30037E7F, 0x06000000});
		TestTrue(TEXT("a complete one-packet SysEx"), R.Received.size() == 1 && R.Bytes(0) == FBytes{0xF0, 0x7E, 0x7F, 0x06, 0xF7});
	}
	{
		FReader R;
		R.Feed(Start);
		R.Feed({0x20903C40});
		R.Feed(End);
		TestTrue(TEXT("a channel message between the packets passes on its own"),
			R.Received.size() == 2 && R.Bytes(0) == FBytes{0x90, 0x3C, 0x40} && R.Bytes(1) == ModeReport);
	}
	{
		FReader R;
		R.Feed(End);
		R.Feed({0x30260A01, 0x02030405});
		TestTrue(TEXT("Continue or End without a Start is dropped"), R.Received.empty());
	}
	{
		FReader R;
		R.Feed({0x30160102, 0x03040506});
		R.Feed(Start);
		R.Feed(End);
		TestTrue(TEXT("a new Start abandons the unfinished message"), R.Received.size() == 1 && R.Bytes(0) == ModeReport);
	}
	{
		// D11: the bound is 4096 bytes, F0 and F7 included (ump_to_midi1_stream<4096>), not 1 MiB.
		FReader R;
		R.Feed(Sysex7Of(Pattern(4094, 1)));
		TestTrue(TEXT("D11: 4094 data bytes (4096 with F0/F7) pass"), R.Received.size() == 1 && R.Bytes(0).size() == 4096);
		R.Feed(Sysex7Of(Pattern(4095, 1)));
		TestTrue(TEXT("D11: 4095 data bytes are dropped"), R.Received.size() == 1);
		R.Feed(Start);
		R.Feed(End);
		TestTrue(TEXT("the next message passes"), R.Received.size() == 2 && R.Bytes(1) == ModeReport);
	}
	{
		// D12: one message is assembled at a time, not one per group. Interleaved SysEx of groups 1 and 0:
		// the group-0 Start abandons group 1's, group 1's End completes group 0's (same payload here), and
		// group 0's End has no Start left. One message comes out instead of two.
		FReader R;
		R.Feed({Start[0] | 0x01000000, Start[1]});
		R.Feed(Start);
		R.Feed({End[0] | 0x01000000, End[1]});
		R.Feed(End);
		TestTrue(TEXT("D12: interleaved groups lose one message"), R.Received.size() == 1 && R.Bytes(0) == ModeReport);
	}
	{
		// D13: a packet claiming more than 6 bytes is dropped on this path (the fork clamped it to 6).
		FReader R;
		R.Feed({0x300F0102, 0x03040506});
		TestTrue(TEXT("D13: a count above 6 drops the message"), R.Received.empty());
		R.Feed(Concat({Start, End}));
		TestTrue(TEXT("D13: the next message passes"), R.Received.size() == 1 && R.Bytes(0) == ModeReport);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
