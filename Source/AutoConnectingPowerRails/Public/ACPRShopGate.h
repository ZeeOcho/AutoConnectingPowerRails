// Auto-Connecting Power Rails — §13: the Power Rails package is gated on the milestone that makes Steel Beam.

#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"

class AFGSchematicManager;
class UClass;
class UFGSchematic;

/**
 * The Power Rails package (Schematic_PowerRails, AWESOME Shop) is authored with one requirement:
 * the vanilla milestone "Basic Steel Production" (Schematic_3-4), hidden until it is bought. A
 * progression overhaul can take that milestone out of the game — Satisfactory Plus replaces every
 * vanilla milestone with its own (issue #6) — and then the requirement can never be met and the
 * package never appears.
 *
 * What the requirement means is "after Steel Beam becomes available", so when a milestone the
 * package requires is not among the game's schematics, it is replaced by the milestone that unlocks
 * a recipe producing Steel Beam (Desc_SteelPlate). Matching is by the recipe's product — an
 * overhaul brings its own recipe classes but keeps the item — and never by display name, which is
 * localized and which Satisfactory Plus reuses for its own milestone. Only milestones count (not
 * alternates, MAM research or shop entries, which can unlock Steel Beam recipes too); the lowest
 * tech tier wins, then the class path, so every process picks the same one. If no milestone
 * unlocks Steel Beam, the missing milestone is dropped, and with nothing left the requirement is
 * removed and the package is available from the start.
 *
 * A requirement whose milestones are all present is never touched: in vanilla nothing changes, and
 * a KDataForge pack that already re-points it (KPatchwork's for Satisfactory Plus) stays as it is.
 *
 * The rewrite is on the package's class defaults, where the game reads the requirement from, and
 * happens on every process (server and each client: the shop is drawn and filtered locally, and
 * AFGSchematicManager::mAllSchematics is "populated early on both server and clients"). It runs
 * after AFGSchematicManager::BeginPlay — on the next tick, and again a few times during the first
 * minute, because an overhaul can remove milestones later than BeginPlay (KBFL's remover edits the
 * schematic manager's list from its own lifecycle). A pass that finds every required milestone
 * present costs one scan of the schematic list and logs nothing after the first.
 *
 * The protected fields it writes — UFGSchematic::mSchematicDependencies and
 * UFGSchematicPurchasedDependency::mSchematics — are reached through Config/AccessTransformers.ini.
 */
class FACPRShopGate
{
public:
	static void Install();
	static void Uninstall();

private:
	/** One pass over the package's requirement against the game's schematic list. Pass 0 also reports an unchanged requirement. */
	static void Check( AFGSchematicManager* manager, int32 pass );

	/** The lowest-tier milestone among `all` that unlocks a recipe producing `item`; null if none. */
	static TSubclassOf< UFGSchematic > FindMilestoneUnlocking( const TArray< TSubclassOf< UFGSchematic > >& all, const UClass* item );

	/** Does `schematic` unlock a recipe one of whose products is `item`? */
	static bool UnlocksRecipeProducing( TSubclassOf< UFGSchematic > schematic, const UClass* item );
};
