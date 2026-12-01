// Auto-Connecting Power Rails — the spec's numbers, spelled once.
//
// Each figure stays an EditDefaultsOnly field on the class that uses it — the editor may still tune
// one hologram — but the default is the spec's figure from here, so a change to the spec is one line
// and the headers say which section the number comes from.

#pragma once

#include "CoreMinimal.h"

/**
 * §15: the name of every host's power connection component is the Wall Outlet's
 * (Build_PowerPoleWall's "PowerConnection"). A save references a connection by actor and component
 * name — the circuit's member list, every Power Line's endpoint, every Coupling's hidden edge — so
 * when the mod is removed and the player's Core Redirects turn each ACPR buildable into a Wall
 * Outlet, the saved connection data lands on the Wall Outlet's own component and the network
 * survives. A macro rather than a constexpr because CreateDefaultSubobject wants a literal-shaped
 * name and the three constructors are the only users.
 */
#define ACPR_POWER_CONNECTION_NAME TEXT( "PowerConnection" )

namespace ACPRSpec
{
	/**
	 * B.3: a terminal's outward direction is quantized per component to 1/DirectionQuantum before
	 * §6.1 compares it — exact negation, no dot product. The quantum must separate every direction
	 * placement can produce (fine rotation steps of 5°: sin 5° = 0.087, so 100 steps per unit tells
	 * them apart with room) and must swallow the floating-point noise between two sides derived
	 * from the same mating transform (~1e-6). The 1 uu position lattice is the same idea for places.
	 */
	constexpr int32 DirectionQuantum = 100;

	/** The build grid: one metre, and the half cell every lattice phase is measured in (§7.1, §11). */
	constexpr float CellSize = 100.0f;
	constexpr float HalfCell = CellSize * 0.5f;

	/** §7: the Junction is a 1 m cube. */
	constexpr float JunctionHalfExtent = HalfCell;

	/** §5: the Rail's profile is 50 uu wide; half of it is how far a body reaches off its axis. */
	constexpr float RailHalfWidth = 25.0f;

	/** §5: the longest Rail (40 m). Build_PowerRail's mMaxLength must agree; the hologram reads the CDO for its own use. */
	constexpr float RailMaxLength = 4000.0f;

	/** §7.2 / §7.3: within 1.5 m of a terminal the hologram is in terminal-snapped mode; also vanilla's attachment threshold. */
	constexpr float TerminalSnapRange = 150.0f;

	/** §7.4: "a clear metre" between a Junction's cell and another Junction or Outlet. */
	constexpr float NeighbourClearance = CellSize;

	/**
	 * §6.1 / B.3 (1.1.4): how far apart two opposing terminals may sit and still be ONE point — the
	 * coincidence tolerance, measured in the terminal's own frame rather than as a sphere, because a
	 * terminal is a face:
	 *
	 *   - Normal:  along the outward axis — a gap between the two faces, or one sunk into the other.
	 *              The Junction's socket is 7 uu deep and hides a few uu of it.
	 *   - Lateral: in the face's plane — one end shifted sideways across the other. The Rail profile
	 *              and the socket are 50 uu wide, so 5 uu is a 10 % edge step and barely visible.
	 *
	 * Both are kept below half of NudgeFine, so one deliberate fine-nudge step still separates a pair,
	 * and far below the 50 uu at which two distinct Rails can stand side by side, so the tolerance
	 * cannot make two separate terminals ambiguous. Every test that promises a Coupling (a snap, a
	 * highlight, a blueprint link) and the test that forms one ask the SAME question through
	 * UACPRTerminalComponent::AreCoincident — "if it snaps, it couples" by construction.
	 */
	constexpr double CoincidenceNormalTolerance = 5.0;
	constexpr double CoincidenceLateralTolerance = 5.0;

	/**
	 * How far the near-miss log looks for an opposing open terminal that did NOT couple. Wide enough to
	 * see every offset worth tuning the tolerances against, far narrower than a Junction (two faces of
	 * one cube are 70 uu apart at the closest).
	 */
	constexpr double NearMissRadius = 50.0;

	/** §12: the nudge steps — a whole cell, and a quarter of one with the fine modifier. */
	constexpr float NudgeCoarse = CellSize;
	constexpr float NudgeFine = 25.0f;

	/**
	 * The reach a search needs to find every Rail whose body can touch a Junction cell: the body may
	 * pass within half a cell plus its own half width of the centre, and its terminals — what the
	 * registry indexes — are at most one full Rail further.
	 */
	constexpr float CrossingSearchRadius = RailMaxLength + JunctionHalfExtent + RailHalfWidth;

	/**
	 * §16.6: the Wireless Outlet's three tiers, as the C++ defaults behind the per-tier values
	 * acpr_buildables.py writes onto Build_PowerRailWirelessOutletMk1..3. The C++ class default is
	 * Mk.1's; the longest is what the outlet index is bucketed and every "outlets near here" query
	 * is bounded by, so it has to be the largest range any tier can carry.
	 */
	constexpr float WirelessRangeMk1 = 800.0f;
	constexpr float WirelessRangeMk2 = 1600.0f;
	constexpr float WirelessRangeMk3 = 3200.0f;
	constexpr float WirelessRangeMax = WirelessRangeMk3;
}
