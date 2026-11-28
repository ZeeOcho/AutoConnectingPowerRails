// Auto-Connecting Power Rails — §13: the Power Rails package is gated on the milestone that makes Steel Beam.

#include "ACPRShopGate.h"

#include "AutoConnectingPowerRails.h"
#include "AvailabilityDependencies/FGSchematicPurchasedDependency.h"
#include "Engine/World.h"
#include "FGRecipe.h"
#include "FGSchematic.h"
#include "FGSchematicManager.h"
#include "Patching/NativeHookManager.h"
#include "TimerManager.h"
#include "UObject/SoftObjectPath.h"
#include "Unlocks/FGUnlock.h"
#include "Unlocks/FGUnlockRecipe.h"

namespace
{
	/** The package, as Scripts/acpr_buildables.py creates it. */
	const TCHAR* SHOP_GATE_PACKAGE = TEXT( "/AutoConnectingPowerRails/Schematics/Schematic_PowerRails.Schematic_PowerRails_C" );

	/** Steel Beam. The descriptor's internal name has not matched its display name for years. */
	const TCHAR* SHOP_GATE_STEEL_BEAM = TEXT( "/Game/FactoryGame/Resource/Parts/SteelPlate/Desc_SteelPlate.Desc_SteelPlate_C" );

	/**
	 * Re-checks after the first, in seconds after BeginPlay. A milestone removed after BeginPlay is
	 * caught by the next one; a pass with nothing to do is one scan of the schematic list.
	 */
	const float SHOP_GATE_RECHECK_DELAYS[] = { 1.0f, 5.0f, 15.0f, 30.0f, 60.0f };

	FDelegateHandle gShopManagerBeginPlayHook;

	FString ShopGateNames( const TArray< TSubclassOf< UFGSchematic > >& schematics )
	{
		TArray< FString > names;
		for( const TSubclassOf< UFGSchematic >& schematic : schematics )
		{
			names.Add( GetNameSafe( schematic.Get() ) );
		}
		return names.Num() > 0 ? FString::Join( names, TEXT( ", " ) ) : FString( TEXT( "nothing" ) );
	}
}

void FACPRShopGate::Install()
{
	gShopManagerBeginPlayHook = SUBSCRIBE_METHOD_VIRTUAL_AFTER(
		AFGSchematicManager::BeginPlay,
		GetMutableDefault< AFGSchematicManager >(),
		[]( AFGSchematicManager* manager )
		{
			UWorld* world = IsValid( manager ) ? manager->GetWorld() : nullptr;
			if( !world )
			{
				return;
			}
			// Weak lambdas: a timer that outlives its world's schematic manager does not run.
			FTimerManager& timers = world->GetTimerManager();
			timers.SetTimerForNextTick( FTimerDelegate::CreateWeakLambda( manager, [manager]() { Check( manager, 0 ); } ) );
			for( int32 index = 0; index < static_cast< int32 >( UE_ARRAY_COUNT( SHOP_GATE_RECHECK_DELAYS ) ); ++index )
			{
				FTimerHandle handle;
				timers.SetTimer( handle,
					FTimerDelegate::CreateWeakLambda( manager, [manager, pass = index + 1]() { Check( manager, pass ); } ),
					SHOP_GATE_RECHECK_DELAYS[ index ], false );
			}
		} );

	ACPR_LOG( Display, SHOP, TEXT( "hook installed | after AFGSchematicManager::BeginPlay valid=%d" ),
		gShopManagerBeginPlayHook.IsValid() ? 1 : 0 );
}

void FACPRShopGate::Uninstall()
{
	if( gShopManagerBeginPlayHook.IsValid() )
	{
		UNSUBSCRIBE_METHOD( AFGSchematicManager::BeginPlay, gShopManagerBeginPlayHook );
		gShopManagerBeginPlayHook.Reset();
	}
}

void FACPRShopGate::Check( AFGSchematicManager* manager, int32 pass )
{
	TArray< TSubclassOf< UFGSchematic > > all;
	manager->GetAllSchematics( all );
	if( all.Num() == 0 )
	{
		// Not populated yet on this process; a later pass looks again.
		ACPR_LOG( Verbose, SHOP, TEXT( "pass %d: the schematic list is empty, nothing checked" ), pass );
		return;
	}

	const TSubclassOf< UFGSchematic > shop = FSoftClassPath( SHOP_GATE_PACKAGE ).TryLoadClass< UFGSchematic >();
	if( !shop || !all.Contains( shop ) )
	{
		if( pass == 0 )
		{
			ACPR_LOG( Warning, SHOP, TEXT( "the Power Rails package (%s) is not among the game's %d schematics — nothing to check" ),
				SHOP_GATE_PACKAGE, all.Num() );
		}
		return;
	}

	UFGSchematic* defaults = shop.GetDefaultObject();
	const auto isMissing = [ &all ]( const TSubclassOf< UFGSchematic >& schematic ) { return !schematic || !all.Contains( schematic ); };

	bool searched = false;
	TSubclassOf< UFGSchematic > replacement;
	int32 checkedRequirements = 0;
	TArray< FString > present;

	// Backwards, so a requirement left with nothing can be removed in place.
	for( int32 index = defaults->mSchematicDependencies.Num() - 1; index >= 0; --index )
	{
		UFGSchematicPurchasedDependency* requirement = Cast< UFGSchematicPurchasedDependency >( defaults->mSchematicDependencies[ index ] );
		// UFGSchematicNotPurchasedDependency derives from it and means the opposite; it is not ours.
		if( !requirement || requirement->IsA< UFGSchematicNotPurchasedDependency >() )
		{
			continue;
		}
		++checkedRequirements;

		TArray< TSubclassOf< UFGSchematic > > missing;
		for( const TSubclassOf< UFGSchematic >& schematic : requirement->mSchematics )
		{
			if( isMissing( schematic ) )
			{
				missing.Add( schematic );
			}
		}
		if( missing.Num() == 0 )
		{
			present.Add( ShopGateNames( requirement->mSchematics ) );
			continue;
		}

		if( !searched )
		{
			if( const UClass* steelBeam = FSoftClassPath( SHOP_GATE_STEEL_BEAM ).TryLoadClass< UObject >() )
			{
				replacement = FindMilestoneUnlocking( all, steelBeam );
			}
			searched = true;
		}

		const FString before = ShopGateNames( requirement->mSchematics );
		requirement->mSchematics.RemoveAll( isMissing );
		if( replacement )
		{
			requirement->mSchematics.AddUnique( replacement );
		}

		if( requirement->mSchematics.Num() > 0 && replacement )
		{
			ACPR_LOG( Display, SHOP, TEXT( "pass %d: the Power Rails package required %s, missing from this game: %s — it now requires %s; %s (tier %d) is the lowest-tier milestone that unlocks a Steel Beam recipe" ),
				pass, *before, *ShopGateNames( missing ), *ShopGateNames( requirement->mSchematics ),
				*GetNameSafe( replacement.Get() ), UFGSchematic::GetTechTier( replacement ) );
		}
		else if( requirement->mSchematics.Num() > 0 )
		{
			ACPR_LOG( Warning, SHOP, TEXT( "pass %d: the Power Rails package required %s, missing from this game: %s, and no milestone unlocks a Steel Beam recipe — it now requires %s" ),
				pass, *before, *ShopGateNames( missing ), *ShopGateNames( requirement->mSchematics ) );
		}
		else
		{
			defaults->mSchematicDependencies.RemoveAt( index );
			ACPR_LOG( Warning, SHOP, TEXT( "pass %d: the Power Rails package required %s, none of it in this game, and no milestone unlocks a Steel Beam recipe — the requirement is removed and the package is available from the start" ),
				pass, *before );
		}
	}

	if( pass == 0 && present.Num() > 0 )
	{
		ACPR_LOG( Display, SHOP, TEXT( "the Power Rails package requires %s — present, unchanged" ), *FString::Join( present, TEXT( "; " ) ) );
	}
	else if( pass == 0 && checkedRequirements == 0 )
	{
		ACPR_LOG( Display, SHOP, TEXT( "the Power Rails package has no milestone requirement — nothing to check" ) );
	}
}

TSubclassOf< UFGSchematic > FACPRShopGate::FindMilestoneUnlocking( const TArray< TSubclassOf< UFGSchematic > >& all, const UClass* item )
{
	TSubclassOf< UFGSchematic > best;
	int32 bestTier = MAX_int32;
	FString bestPath;
	for( const TSubclassOf< UFGSchematic >& schematic : all )
	{
		if( !schematic || UFGSchematic::GetType( schematic ) != ESchematicType::EST_Milestone || !UnlocksRecipeProducing( schematic, item ) )
		{
			continue;
		}
		const int32 tier = UFGSchematic::GetTechTier( schematic );
		const FString path = schematic->GetPathName();
		if( !best || tier < bestTier || ( tier == bestTier && path < bestPath ) )
		{
			best = schematic;
			bestTier = tier;
			bestPath = path;
		}
	}
	return best;
}

bool FACPRShopGate::UnlocksRecipeProducing( TSubclassOf< UFGSchematic > schematic, const UClass* item )
{
	for( const UFGUnlock* unlock : UFGSchematic::GetUnlocks( schematic ) )
	{
		const UFGUnlockRecipe* recipes = Cast< UFGUnlockRecipe >( unlock );
		if( !recipes )
		{
			continue;
		}
		for( const TSubclassOf< UFGRecipe >& recipe : recipes->GetRecipesToUnlock() )
		{
			if( !recipe )
			{
				continue;
			}
			for( const FItemAmount& product : UFGRecipe::GetProducts( recipe ) )
			{
				if( product.ItemClass.Get() == item )
				{
					return true;
				}
			}
		}
	}
	return false;
}
