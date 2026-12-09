// Copyright Epic Games, Inc. All Rights Reserved.

#include "AutoConnectingPowerRails.h"

#include "ACPRBlueprintTerminalManager.h"
#include "ACPRShopGate.h"
#include "ACPRWirelessLinkSubsystem.h"
#include "ACPRWireAutoOutlet.h"
#include "ACPRWirelessPreviewComponent.h"
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableBlueprintDesigner.h"
#include "Buildables/FGBuildableWire.h"
#include "Equipment/FGBuildGunBuild.h"
#include "FGConstructionMessageInterface.h"
#include "FGRecipe.h"
#include "FGBuildableSubsystem.h"
#include "FGLightweightBuildableSubsystem.h"
#include "HAL/IConsoleManager.h"
#include "Misc/EngineVersion.h"
#include "Hologram/FGBlueprintHologram.h"
#include "Hologram/FGBuildableHologram.h"
#include "Hologram/FGHologramBuildModeDescriptor.h"
#include "Patching/NativeHookManager.h"

DEFINE_LOG_CATEGORY( LogAutoConnectingPowerRails );

namespace
{
	// Spelled without a comma so it can appear inside a hook macro argument.
	using FACPRChildHologramMap = TMap< FName, TObjectPtr< AFGHologram > >;
}

// Set by AutoConnectingPowerRails.Build.cs from the Starter Project's Source/FactoryGame/currentVersion.txt.
#ifndef ACPR_HEADERS_CL
#define ACPR_HEADERS_CL 0
#endif

static TAutoConsoleVariable< int32 > CVarACPRTrace(
	TEXT( "acpr.Trace" ), 0,
	TEXT( "Power Rails: 1 turns on the diagnostic lines (timing, cost meter, placement/nudge traces, bridge anatomy). 0 in play." ),
	ECVF_Default );

bool FACPRTrace::Enabled()
{
	return CVarACPRTrace.GetValueOnGameThread() != 0;
}

#define LOCTEXT_NAMESPACE "FAutoConnectingPowerRailsModule"

void FAutoConnectingPowerRailsModule::StartupModule()
{
	// Which game the binary was laid out for. The mod's classes derive from FactoryGame's, so their
	// vtables are emitted HERE, from the headers of ACPR_HEADERS_CL (Build.cs, currentVersion.txt).
	// A game update that adds a virtual to one of those classes or their interfaces leaves an old
	// binary with a shorter table than the game calls into — CL520140's IFGUseableInterface::
	// GetDependantHighPriorityReplicationActors did exactly that to 1.1.1 (issue #4: the call landed
	// on a destructor). Nothing can detect that at runtime; a mismatch here is the line to read first.
	//
	// Only the game has a game changelist: in the editor FEngineVersion's changelist is the modding
	// engine's own build number (87 for 5.6.1-css-87), so the editor prints the header changelist alone
	// and compares nothing.
	const uint32 headersChangelist = static_cast< uint32 >( ACPR_HEADERS_CL );
	if( WITH_EDITOR )
	{
		ACPR_LOG( Display, MODULE, TEXT( "module loaded | BUILD=%s | headers CL%u (editor)" ),
			ACPR_BUILD_STAMP(), headersChangelist );
		return;
	}
	const uint32 gameChangelist = FEngineVersion::Current().GetChangelist();
	ACPR_LOG( Display, MODULE, TEXT( "module loaded | BUILD=%s | headers CL%u, game CL%u" ),
		ACPR_BUILD_STAMP(), headersChangelist, gameChangelist );
	if( headersChangelist != 0 && gameChangelist != 0 && headersChangelist != gameChangelist )
	{
		ACPR_LOG( Warning, MODULE,
			TEXT( "built against the game headers of CL%u, running on CL%u — if this game update changed a class the mod derives from, this build can crash; a build against the current headers is needed" ),
			headersChangelist, gameChangelist );
	}

	// SML's native hooks patch the shipping game's code. In the editor there is nothing to patch and no
	// blueprint hologram to register on, so the hook is not installed there (the WITH_EDITOR return
	// above) — the same guard Vertical Conveyor Auto-Connect ships with.

	// §10: register our manager on every blueprint hologram, before its BeginPlay, so it is in
	// AFGBlueprintHologram::mOpenConnectionManagers (FGBlueprintHologram.h:159) when vanilla's
	// BeginPlay initializes the managers with the blueprint's buildables.
	//
	// The route is a proven one, which is the point of choosing it. Vertical Conveyor Auto-Connect
	// 1.0.2 registers its own manager exactly this way, in shipping:
	// SUBSCRIBE_METHOD_VIRTUAL on AFGBlueprintHologram::BeginPlay (a virtual, so its symbol is already
	// referenced by every subclass vtable), and a Friend entry in Config/AccessTransformers.ini for the
	// protected RegisterOpenConnectionManager< T >() (FGBlueprintHologram.h:105, defined inline at
	// :180-189). A lambda inside a member function has that member's access, so the friendship covers it.
	mBlueprintBeginPlayHook = SUBSCRIBE_METHOD_VIRTUAL(
		AFGBlueprintHologram::BeginPlay,
		GetMutableDefault< AFGBlueprintHologram >(),
		[]( auto& /*scope*/, AFGBlueprintHologram* hologram )
		{
			if( IsValid( hologram ) )
			{
				hologram->RegisterOpenConnectionManager< FACPRBlueprintTerminalManager >();

				ACPR_LOG( Display, BP,
					TEXT( "manager registered on %s" ), *hologram->GetName() );
			}
		} );

	// The build-mode change, after vanilla has handled it, handed to whichever manager is
	// registered on that hologram. Same route as the BeginPlay hook above — a virtual, an after-hook
	// (no scope, cannot alter vanilla's own handling), the CDO as the vtable sample.
	mBlueprintBuildModeHook = SUBSCRIBE_METHOD_VIRTUAL_AFTER(
		AFGBlueprintHologram::OnBuildModeChanged,
		GetMutableDefault< AFGBlueprintHologram >(),
		[]( AFGBlueprintHologram* hologram, TSubclassOf< UFGHologramBuildModeDescriptor > buildMode )
		{
			if( IsValid( hologram ) )
			{
				FACPRBlueprintTerminalManager::OnBuildModeChanged( hologram, buildMode );
			}
		} );

	// §14: leave the bridge child holograms out of the blueprint's construct message. Each is a whole
	// child hologram, and a blueprint with many boundary terminals keeps one per candidate it ever showed,
	// so they could push a client's placement request past the size the game delivers — and the game
	// drops a larger request silently. The server's manager rebuilds the bridges from its latch bits
	// (FACPRBlueprintTerminalManager::PostConstructMessageDeserialization). Vertical Conveyor
	// Auto-Connect 1.1.0's hook, which ships this exact route.
	mBlueprintSerializeConstructMessageHook = SUBSCRIBE_METHOD_VIRTUAL(
		AFGBlueprintHologram::SerializeConstructMessage,
		GetMutableDefault< AFGBlueprintHologram >(),
		[]( auto& scope, AFGBlueprintHologram* interfaceThis, FArchive& archive, FNetConstructionID id )
		{
			// The hooked body overrides an IFGConstructionMessageInterface function, so SML passes that
			// interface sub-object as `this`, not the hologram. Convert it back; the void* step keeps
			// clang (-Wreinterpret-base-class, the Linux server build) quiet.
			AFGBlueprintHologram* hologram = static_cast< AFGBlueprintHologram* >(
				static_cast< IFGConstructionMessageInterface* >( static_cast< void* >( interfaceThis ) ) );
			if( !IsValid( hologram ) || !archive.IsSaving() )
			{
				return;
			}

			const FString prefix = FACPRBlueprintTerminalManager::BridgeChildNamePrefix;
			const TArray< TObjectPtr< AFGHologram > > children = hologram->mChildren;
			const FACPRChildHologramMap childrenByName = hologram->mChildrenNameLookupMap;
			int32 hidden = 0;
			for( auto it = hologram->mChildrenNameLookupMap.CreateIterator(); it; ++it )
			{
				if( it.Key().ToString().StartsWith( prefix, ESearchCase::CaseSensitive ) )
				{
					hologram->mChildren.Remove( it.Value() );
					it.RemoveCurrent();
					++hidden;
				}
			}

			scope( interfaceThis, archive, id );

			if( hidden > 0 )
			{
				hologram->mChildren = children;
				hologram->mChildrenNameLookupMap = childrenByName;
				ACPR_LOG( Verbose, BP, TEXT( "%s construct message: %d bridge child hologram(s) left out" ),
					*hologram->GetName(), hidden );
			}
		} );

	// The game drops a placement request over the replicated array limit without any message. Say so,
	// on the client that sends it, so "the blueprint would not place" has a line to point at.
	mConstructHologramRequestHook = SUBSCRIBE_METHOD(
		UFGBuildGunStateBuild::Server_ConstructHologram,
		[]( auto& /*scope*/, UFGBuildGunStateBuild* /*state*/, FNetConstructionID /*id*/, FConstructHologramMessage message )
		{
			constexpr int32 maxBytes = FACPRBlueprintTerminalManager::MaxConstructMessageBytes;
			if( message.SerializedHologramData.Num() > maxBytes )
			{
				ACPR_LOG( Error, BP,
					TEXT( "placement request for %s is %d bytes (%lld bits), over the %d byte limit; the game will drop it" ),
					*GetNameSafe( message.Recipe.Get() ), message.SerializedHologramData.Num(),
					static_cast< int64 >( message.NumBits ), maxBytes );
			}
		} );

	ACPR_LOG( Display, BP,
		TEXT( "hooks installed | before AFGBlueprintHologram::BeginPlay valid=%d | after OnBuildModeChanged valid=%d | "
		      "SerializeConstructMessage valid=%d | Server_ConstructHologram valid=%d" ),
		mBlueprintBeginPlayHook.IsValid() ? 1 : 0, mBlueprintBuildModeHook.IsValid() ? 1 : 0,
		mBlueprintSerializeConstructMessageHook.IsValid() ? 1 : 0, mConstructHologramRequestHook.IsValid() ? 1 : 0 );

	// §16.4's four events without a broadcast, and §16.5's preview on vanilla holograms. Each
	// handler hands the fact to the world's link subsystem and nothing else; the subsystem's header
	// says why each of these is the right call to listen to.

	// A foundation or wall became an instance: after AddFromBuildable, so the instance exists. The
	// actor is still alive here (its BeginPlay destroys it right after), which is where the class
	// and the transform come from.
	mLightweightAddedHook = SUBSCRIBE_METHOD_AFTER(
		AFGLightweightBuildableSubsystem::AddFromBuildable,
		[]( const int32& index, AFGLightweightBuildableSubsystem* /*subsystem*/, AFGBuildable* buildable,
		    AActor* /*buildEffectInstigator*/, AFGBlueprintProxy* /*blueprintProxy*/ )
		{
			if( index != INDEX_NONE && IsValid( buildable ) )
			{
				if( UACPRWirelessLinkSubsystem* links = UACPRWirelessLinkSubsystem::Get( buildable ) )
				{
					links->LightweightArrived( buildable->GetClass(), buildable->GetActorTransform() );
				}
			}
		} );

	// A Power Line is being dismantled — by the player, or by a machine's own dismantle, which
	// dismantles its wires first (FGBuildable.cpp, Dismantle_Implementation). Before vanilla's
	// handling, with the flag it sets first (mIsDismantled) still clear, so a repeat is skipped;
	// the wire's removal is never broadcast otherwise.
	mBuildableDismantleHook = SUBSCRIBE_METHOD_VIRTUAL(
		AFGBuildable::Dismantle_Implementation,
		GetMutableDefault< AFGBuildable >(),
		[]( auto& /*scope*/, AFGBuildable* buildable )
		{
			const AFGBuildableWire* wire = Cast< AFGBuildableWire >( buildable );
			if( wire && !wire->GetIsDismantled() )
			{
				if( UACPRWirelessLinkSubsystem* links = UACPRWirelessLinkSubsystem::Get( wire ) )
				{
					links->WireDismantling( wire );
				}
			}
		} );

	// A foundation or wall is being removed: before its instance goes, while the lightweight
	// system still holds its transform under that class and index.
	mLightweightRemovedHook = SUBSCRIBE_METHOD(
		AFGLightweightBuildableSubsystem::RemoveByInstanceIndex,
		[]( auto& /*scope*/, AFGLightweightBuildableSubsystem* subsystem, TSubclassOf< AFGBuildable > buildableClass, int32 instanceIndex )
		{
			if( !IsValid( subsystem ) || !buildableClass || instanceIndex == INDEX_NONE )
			{
				return;
			}
			const FRuntimeBuildableInstanceData* data = subsystem->GetRuntimeDataForBuildableClassAndIndex( buildableClass, instanceIndex );
			if( UACPRWirelessLinkSubsystem* links = data ? UACPRWirelessLinkSubsystem::Get( subsystem ) : nullptr )
			{
				links->LightweightLeaving( buildableClass, data->Transform );
			}
		} );

	// A buildable began play inside a Blueprint Designer (AFGBuildable::BeginPlay routes Designer
	// buildables here instead of AddBuildable) / is being dismantled inside one (AFGBuildable::EndPlay).
	mDesignerSpawnedHook = SUBSCRIBE_METHOD_AFTER(
		AFGBuildableSubsystem::OnDesignerBuildableSpawned,
		[]( AFGBuildableSubsystem* /*subsystem*/, AFGBuildable* buildable )
		{
			if( UACPRWirelessLinkSubsystem* links = IsValid( buildable ) ? UACPRWirelessLinkSubsystem::Get( buildable ) : nullptr )
			{
				links->DesignerBuildableSpawned( buildable );
			}
		} );
	mDesignerDismantledHook = SUBSCRIBE_METHOD(
		AFGBuildableBlueprintDesigner::OnBuildableDismantledInsideDesigner,
		[]( auto& /*scope*/, AFGBuildableBlueprintDesigner* /*designer*/, AFGBuildable* buildable )
		{
			if( UACPRWirelessLinkSubsystem* links = IsValid( buildable ) ? UACPRWirelessLinkSubsystem::Get( buildable ) : nullptr )
			{
				links->DesignerBuildableDismantled( buildable );
			}
		} );

	// A machine's hologram began play: after AFGBuildableHologram::BeginPlay, so its connection
	// components are set up. Same route as the blueprint hologram hooks above (a virtual, the CDO as
	// the vtable sample).
	mMachineHologramHook = SUBSCRIBE_METHOD_VIRTUAL_AFTER(
		AFGBuildableHologram::BeginPlay,
		GetMutableDefault< AFGBuildableHologram >(),
		[]( AFGBuildableHologram* hologram )
		{
			UACPRWirelessPreviewComponent::AttachToMachineHologram( hologram );
		} );

	// §8.4: the wire hologram's third automatic pole. Installed from the friend class, which the
	// private setter it hooks requires (Config/AccessTransformers.ini).
	FACPRWireAutoOutlet::Install();

	ACPR_LOG( Display, WIRELESS,
		TEXT( "hooks installed | after AddFromBuildable valid=%d | before RemoveByInstanceIndex valid=%d | before AFGBuildable::Dismantle valid=%d | after OnDesignerBuildableSpawned valid=%d | before OnBuildableDismantledInsideDesigner valid=%d | after AFGBuildableHologram::BeginPlay valid=%d" ),
		mLightweightAddedHook.IsValid() ? 1 : 0, mLightweightRemovedHook.IsValid() ? 1 : 0, mBuildableDismantleHook.IsValid() ? 1 : 0,
		mDesignerSpawnedHook.IsValid() ? 1 : 0, mDesignerDismantledHook.IsValid() ? 1 : 0, mMachineHologramHook.IsValid() ? 1 : 0 );

	// §13: the shop package's milestone requirement, re-pointed when a progression overhaul has
	// removed the milestone it names (issue #6). Installed from the friend class, which the protected
	// fields it rewrites require (Config/AccessTransformers.ini).
	FACPRShopGate::Install();
}

void FAutoConnectingPowerRailsModule::ShutdownModule()
{
	if( mBlueprintBeginPlayHook.IsValid() )
	{
		UNSUBSCRIBE_METHOD( AFGBlueprintHologram::BeginPlay, mBlueprintBeginPlayHook );
		mBlueprintBeginPlayHook.Reset();
	}
	if( mBlueprintBuildModeHook.IsValid() )
	{
		UNSUBSCRIBE_METHOD( AFGBlueprintHologram::OnBuildModeChanged, mBlueprintBuildModeHook );
		mBlueprintBuildModeHook.Reset();
	}
	if( mBlueprintSerializeConstructMessageHook.IsValid() )
	{
		UNSUBSCRIBE_METHOD( AFGBlueprintHologram::SerializeConstructMessage, mBlueprintSerializeConstructMessageHook );
		mBlueprintSerializeConstructMessageHook.Reset();
	}
	if( mConstructHologramRequestHook.IsValid() )
	{
		UNSUBSCRIBE_METHOD( UFGBuildGunStateBuild::Server_ConstructHologram, mConstructHologramRequestHook );
		mConstructHologramRequestHook.Reset();
	}
	FACPRWireAutoOutlet::Uninstall();
	FACPRShopGate::Uninstall();
	if( mLightweightAddedHook.IsValid() )
	{
		UNSUBSCRIBE_METHOD( AFGLightweightBuildableSubsystem::AddFromBuildable, mLightweightAddedHook );
		mLightweightAddedHook.Reset();
	}
	if( mLightweightRemovedHook.IsValid() )
	{
		UNSUBSCRIBE_METHOD( AFGLightweightBuildableSubsystem::RemoveByInstanceIndex, mLightweightRemovedHook );
		mLightweightRemovedHook.Reset();
	}
	if( mBuildableDismantleHook.IsValid() )
	{
		UNSUBSCRIBE_METHOD( AFGBuildable::Dismantle_Implementation, mBuildableDismantleHook );
		mBuildableDismantleHook.Reset();
	}
	if( mDesignerSpawnedHook.IsValid() )
	{
		UNSUBSCRIBE_METHOD( AFGBuildableSubsystem::OnDesignerBuildableSpawned, mDesignerSpawnedHook );
		mDesignerSpawnedHook.Reset();
	}
	if( mDesignerDismantledHook.IsValid() )
	{
		UNSUBSCRIBE_METHOD( AFGBuildableBlueprintDesigner::OnBuildableDismantledInsideDesigner, mDesignerDismantledHook );
		mDesignerDismantledHook.Reset();
	}
	if( mMachineHologramHook.IsValid() )
	{
		UNSUBSCRIBE_METHOD( AFGBuildableHologram::BeginPlay, mMachineHologramHook );
		mMachineHologramHook.Reset();
	}

	ACPR_LOG( Display, MODULE, TEXT( "module unloaded" ) );
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FAutoConnectingPowerRailsModule, AutoConnectingPowerRails)
