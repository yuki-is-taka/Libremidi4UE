// Copyright (c) 2025-2026, YUKI TAKA. All rights reserved.
// Licensed under the BSD 2-Clause License. See LICENSE file for details.

#pragma once

#include "Subsystems/EngineSubsystem.h"
#include "LibremidiInput.h"
#include "LibremidiOutput.h"
#include "LibremidiTypes.h"

#include <atomic>

THIRD_PARTY_INCLUDES_START
#if defined(__APPLE__)
// UE 5.8: Carbon's NumberFormatting.h (pulled in transitively by CoreMIDI -> CoreServices ->
// CarbonCore) defines a vestigial `struct FVector` that collides with UE's FVector type alias.
// libremidi/CoreMIDI never reference Carbon's FVector, so shadow the symbol for the duration of
// the libremidi include only, then restore it.
#define FVector FVector_CarbonShadow_DoNotUse
#endif
#include <libremidi/libremidi.hpp>
#if defined(__APPLE__)
#undef FVector
#endif
THIRD_PARTY_INCLUDES_END

#include "LibremidiEngineSubsystem.generated.h"

class ULibremidiSettings;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLibremidiObserverRestarted);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLibremidiInputPortChanged, const FLibremidiInputInfo&, PortInfo);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLibremidiOutputPortChanged, const FLibremidiOutputInfo&, PortInfo);

DECLARE_MULTICAST_DELEGATE(FOnLibremidiObserverRestartedNative);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLibremidiInputPortChangedNative, const FLibremidiInputInfo&);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLibremidiOutputPortChangedNative, const FLibremidiOutputInfo&);

UCLASS()
class LIBREMIDI4UE_API ULibremidiEngineSubsystem : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category = "MIDI|Observer")
	TArray<FLibremidiInputInfo> GetInputPorts() const;

	UFUNCTION(BlueprintPure, Category = "MIDI|Observer")
	TArray<FLibremidiOutputInfo> GetOutputPorts() const;

	libremidi::API GetObserverApi() const;

	UFUNCTION(BlueprintCallable, Category = "MIDI|Ports")
	ULibremidiInput* CreateInput(
		ELibremidiMidiProtocol Protocol,
		bool bInIgnoreSysex,
		bool bInIgnoreTiming,
		bool bInIgnoreSensing,
		ELibremidiTimestampMode Mode,
		bool bInMidi1ChannelEventsToMidi2);

	UFUNCTION(BlueprintCallable, Category = "MIDI|Ports")
	void DestroyInput(ULibremidiInput* Input);

	UFUNCTION(BlueprintCallable, Category = "MIDI|Ports")
	ULibremidiOutput* CreateOutput(
		ELibremidiMidiProtocol Protocol,
		ELibremidiTimestampMode Mode);

	UFUNCTION(BlueprintCallable, Category = "MIDI|Ports")
	void DestroyOutput(ULibremidiOutput* Output);

	UPROPERTY(BlueprintAssignable, Category = "MIDI|Observer")
	FOnLibremidiObserverRestarted OnObserverRestarted;

	FOnLibremidiObserverRestartedNative OnObserverRestartedNative;

	// The port-change delegates below are broadcast on the game thread (a change libremidi reports on
	// its watcher thread is queued there; a change of an observer stopped before it ran is dropped).

	UPROPERTY(BlueprintAssignable, Category = "MIDI|Observer")
	FOnLibremidiInputPortChanged OnInputPortAdded;

	FOnLibremidiInputPortChangedNative OnInputPortAddedNative;

	UPROPERTY(BlueprintAssignable, Category = "MIDI|Observer")
	FOnLibremidiInputPortChanged OnInputPortRemoved;

	FOnLibremidiInputPortChangedNative OnInputPortRemovedNative;

	UPROPERTY(BlueprintAssignable, Category = "MIDI|Observer")
	FOnLibremidiOutputPortChanged OnOutputPortAdded;

	FOnLibremidiOutputPortChangedNative OnOutputPortAddedNative;

	UPROPERTY(BlueprintAssignable, Category = "MIDI|Observer")
	FOnLibremidiOutputPortChanged OnOutputPortRemoved;

	FOnLibremidiOutputPortChangedNative OnOutputPortRemovedNative;

private:
	friend struct FLibremidiEngineSubsystemTestAccess;

	void StartObserver();
	void StopObserver();
	void LogObserverInfo() const;
#if WITH_EDITOR
	void HandleSettingsChanged(UObject* SettingsObject, struct FPropertyChangedEvent& PropertyChangedEvent);
#endif
	void BroadcastOnGameThread(uint32 Generation, TUniqueFunction<void(ULibremidiEngineSubsystem&)> Broadcast);
	// Generation: the observer generation the reporting observer was built under.
	void HandleInputPortAdded(const libremidi::input_port& Port, uint32 Generation);
	void HandleInputPortRemoved(const libremidi::input_port& Port, uint32 Generation);
	void HandleOutputPortAdded(const libremidi::output_port& Port, uint32 Generation);
	void HandleOutputPortRemoved(const libremidi::output_port& Port, uint32 Generation);

private:
	TUniquePtr<libremidi::observer> Observer;
	/** Bumped each time the observer is stopped; a port change queued for the game thread under an older value is dropped. */
	std::atomic<uint32> ObserverGeneration{0};
#if WITH_EDITOR
	FDelegateHandle SettingsChangedHandle;
#endif

	UPROPERTY()
	TArray<TObjectPtr<ULibremidiInput>> Inputs;

	UPROPERTY()
	TArray<TObjectPtr<ULibremidiOutput>> Outputs;
};
