// Auto-Connecting Power Rails — the terminal.
//
// §4: "Every terminal is open, coupled or capped, never two at once. Only an open terminal accepts
// anything." This is the one component that carries that state, for every buildable in the mod.
// B.3 requires exactly that: "Use one shared terminal component for position, outward axis,
// occlusion radius, state, occupant identity, saved Coupling, candidate registration and
// diagnostics."
//
// ==========================================================================================
// A terminal is a place, not a circuit member.
// ==========================================================================================
//
// Deriving this class from UFGPowerConnectionComponent, so that a Coupling could be a hidden circuit
// edge between the two terminals themselves, would make every terminal a circuit member: a Rail
// would put six of them into the subsystem (two ends and a pool of four Hoverpack nodes), a Junction
// seven, each pair linked by an internal hidden edge, and every hologram would duplicate them all.
// Instead a host owns ONE power connection (UACPRPowerConnectionComponent) and a Coupling is one
// hidden edge between the two HOSTS' connections; the terminal is the scene component that says
// where the coupling happens, which way it faces, and what occupies it. Vanilla's own snap points
// are scene components for the same reason.
//
// What a terminal does: position (its transform), outward axis (local +X), the quantized cell and
// quantized outward direction §6.1 compares, its §4 state, its partner, its private-interface flag,
// registry membership (EndPlay unregisters) and teardown: a terminal that is destroyed by any path
// clears its partner's half through OnComponentDestroyed, the hook where vanilla's own connection
// components leave their circuit (FGCircuitConnectionComponent.h:26).
//
// Events, not polls. SetCoupledTo and SetCapped tell the owner
// (IACPRTerminalHost::OnTerminalStateChanged) the moment a terminal's state changes; the indicators
// are pushed from there and nowhere else. Power arrives on the host's connection (OnHasPowerChanged).

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "ACPRTerminalComponent.generated.h"

/**
 * §4's three states. "Never two at once" is the whole point of an enum here rather than a pair of
 * booleans, which is what makes "open and capped" unrepresentable instead of merely wrong.
 */
UENUM( BlueprintType )
enum class EACPRTerminalState : uint8
{
	/** Accepts a coupling, a Cap, or a private attachment interface. Nothing occupies it. */
	Open		UMETA( DisplayName = "Open" ),

	/** Joined to exactly one other terminal. Invariant 4: exactly one occupant. */
	Coupled		UMETA( DisplayName = "Coupled" ),

	/** Insulated. Invariant 5: a capped terminal is not a geometric snap target. */
	Capped		UMETA( DisplayName = "Capped" )
};

UCLASS( ClassGroup = ( ACPR ), meta = ( BlueprintSpawnableComponent ) )
class AUTOCONNECTINGPOWERRAILS_API UACPRTerminalComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UACPRTerminalComponent();

	// Begin UActorComponent interface
	virtual void EndPlay( const EEndPlayReason::Type endPlayReason ) override;
	virtual void OnComponentDestroyed( bool destroyingHierarchy ) override;
	// End UActorComponent interface

	/**
	 * §4. Derived from the occupant rather than stored twice, so the two cannot disagree — on the
	 * authority. On a client nothing here is ever set (coupling is server-side, invariant 13), so a
	 * client reads the state the host replicated to it (SetReplicatedState) — vanilla's own pattern
	 * of a replicated cached bit on the buildable (FGBuildablePowerPole.h:110).
	 */
	UFUNCTION( BlueprintPure, Category = "ACPR|Terminal" )
	EACPRTerminalState GetTerminalState() const;

	UFUNCTION( BlueprintPure, Category = "ACPR|Terminal" )
	bool IsOpen() const { return GetTerminalState() == EACPRTerminalState::Open; }

	/** The terminal this one is coupled to, or null. Invariant 4: at most one. */
	UFUNCTION( BlueprintPure, Category = "ACPR|Terminal" )
	UACPRTerminalComponent* GetCoupledTo() const { return mCoupledTo; }

	/**
	 * The direction the terminal faces, in world space — the direction a Rail continuing from here
	 * would travel (§5.1: "A snapped Rail continues along the terminal's outward axis").
	 *
	 * Local +X by convention, because the beam axis is the actor's local X.
	 * A terminal at the far end of a Rail is therefore rotated 180° about Z relative to the near
	 * one, and both point AWAY from their own body.
	 */
	UFUNCTION( BlueprintPure, Category = "ACPR|Terminal" )
	FVector GetOutwardAxis() const { return GetComponentTransform().GetUnitAxis( EAxis::X ); }

	/**
	 * The terminal's 1 uu cell: the registry's KEY, and what the log prints. Since 1.1.4 it is no longer
	 * the coincidence test — AreCoincident is.
	 *
	 * Until 1.1.3 two terminals were coincident exactly when their cells were equal (B.3's original
	 * "compare quantized values for equality"). That assumed every terminal comes out of the same
	 * snapping machinery and so produces identical floats. Blueprints (#9), free nudges and off-grid
	 * foundations (#8) break the assumption: they produce terminals a fraction of a unit apart, and an
	 * exact cell compare turns that into a coin toss at every cell edge (0.2 uu apart across a boundary
	 * never coupled; 0.98 uu apart inside one did). The cell stays as the index key; the question
	 * "is this one point" moved to a tolerance measured in the terminal's own frame.
	 */
	static FIntVector QuantizeLocation( const FVector& worldLocation );

	/** The quantum, in uu: two points closer than this are the same point everywhere the mod compares geometry. */
	static constexpr double LatticeQuantum = 1.0;

	/**
	 * §6.1 / B.3: are two points ONE terminal position, seen from a face whose outward axis is
	 * `outward`? The offset b − a is split into its component along the axis (normal: a gap or an
	 * overlap between the faces) and the rest (lateral: a sideways shift across the face), and each is
	 * held to its own tolerance (ACPRSpec::CoincidenceNormalTolerance / CoincidenceLateralTolerance).
	 *
	 * The one coincidence test in the mod. Coupling (CanCoupleWith), the Rail's far-end snap and
	 * highlight, and the blueprint resolver all call this and nothing else, which is what makes "if it
	 * snaps, it couples" true by construction rather than by two numbers happening to agree.
	 *
	 * For two OPPOSING terminals the split is the same from either side (the axes are negatives of
	 * each other up to the direction quantum), so the answer does not depend on who asks.
	 */
	static bool AreCoincident( const FVector& a, const FVector& b, const FVector& outward );

	/** The two halves AreCoincident judges, for the log: |normal| and lateral distance, in uu. */
	static void MeasureOffset( const FVector& a, const FVector& b, const FVector& outward,
	                           double& out_normal, double& out_lateral );

	/** AreCoincident from this terminal's position and outward axis. */
	bool IsCoincidentWith( const UACPRTerminalComponent* other ) const;

	/** The radius that contains every position AreCoincident accepts, for a registry broadphase. */
	static double CoincidenceRadius();

	/** This terminal's cell. */
	FIntVector GetQuantizedLocation() const { return QuantizeLocation( GetComponentLocation() ); }

	/**
	 * B.3: the outward axis, quantized from the owner's real transform onto the direction grid
	 * (QuantizeDirection), so that §6.1's "opposing" test is exact integer equality, `a == -b`,
	 * with no dot product and no angle tolerance anywhere. The owner sets it, because the owner
	 * knows which of its axes is outward (a Rail's actor X, a Junction's rotated face axis).
	 */
	void SetQuantizedOutward( const FIntVector& direction ) { mQuantizedOutward = direction; }
	FIntVector GetQuantizedOutward() const { return mQuantizedOutward; }

	/**
	 * A direction on the grid: each component of the unit vector times ACPRSpec::DirectionQuantum,
	 * rounded half away from zero so that QuantizeDirection( -d ) == -QuantizeDirection( d ) — the
	 * symmetry §6.1's negation test relies on. Zero for a zero vector.
	 */
	static FIntVector QuantizeDirection( const FVector& direction );

	/**
	 * §6.1: coincident (AreCoincident, since 1.1.4), opposing, and both open.
	 *
	 * And §10.1: both owners in the same build space — the world, or one particular Blueprint Designer.
	 * `checkSpace` exists for one caller only: FACPRCoupling::TryCoupleTerminal asks a second time with
	 * it off, so a pair refused ONLY for its spaces can be logged. Nothing may couple on that answer.
	 * `checkCoincidence` likewise exists only for the near-miss log (1.1.4): "would this pair couple
	 * if it were in the same place?" Nothing may couple on that answer either.
	 */
	bool CanCoupleWith( const UACPRTerminalComponent* other, bool checkSpace = true,
	                    bool checkCoincidence = true ) const;

	/** One line of state, for the log. */
	FString Describe() const;

	/**
	 * Runtime state, not saved state. The authoritative record of a Coupling is the owner's explicit
	 * list (invariant 6: "Couplings are stored explicitly. Loading restores them; it never infers them
	 * from geometry"); these are what that list is replayed into, so there is exactly one place a
	 * Coupling can be recorded and therefore exactly one place it can be wrong.
	 *
	 * Both tell the owner when the state actually changes — that call is the indicator event.
	 */
	void SetCoupledTo( UACPRTerminalComponent* other );
	void SetCapped( bool capped );

	/**
	 * A client's view of the state. Written by the owner's OnRep; read by GetTerminalState on a
	 * non-authority owner only. Never set on the server, where the derived answer is the truth.
	 */
	void SetReplicatedState( EACPRTerminalState state );

	/**
	 * §4's private one-sided mounting interface, as a property of the terminal rather than as a rule
	 * every caller has to remember.
	 *
	 * "A terminal-mounted Outlet owns a private one-sided mounting interface; attaching it creates a
	 * Coupling to that interface, keeping the host terminal inside the three-state model. That
	 * interface is not a continuation terminal, not a blueprint candidate, and cannot accept a Rail."
	 *
	 * All three of those are one thing: it is not a target. Marking it here means FACPRTerminalPicker
	 * skips it for every hologram at once, and §10.3's "Outlet-occupied terminals are excluded as
	 * sources" gets the same treatment — rather than four separate places each remembering to
	 * special-case an Outlet.
	 *
	 * It deliberately does NOT affect IsOpen(). The interface must stay open long enough for §6.1's
	 * coincident-pair rule to couple it to the host terminal — the same property every buildable
	 * relies on: place exactly, and let geometry couple.
	 */
	void SetPrivateInterface( bool isPrivate ) { mIsPrivateInterface = isPrivate; }
	bool IsPrivateInterface() const { return mIsPrivateInterface; }

private:
	/** Tells the owner that this terminal's state changed. The owner pushes its indicators from there. */
	void NotifyOwner();

	UPROPERTY( Transient )
	TObjectPtr< UACPRTerminalComponent > mCoupledTo = nullptr;

	/**
	 * §9's Cap. TRANSIENT, and that is the design rather than an omission: the AACPRCap actor is the
	 * saved record and re-applies this at its own BeginPlay. Storing it here as well would be a second
	 * source of truth for one fact.
	 */
	UPROPERTY( Transient )
	bool mIsCapped = false;

	/** §4's private mounting interface. See SetPrivateInterface. Set by the owner at construction. */
	UPROPERTY( Transient )
	bool mIsPrivateInterface = false;

	/** A client's copy of the state (see SetReplicatedState). Meaningless on the authority. */
	UPROPERTY( Transient )
	EACPRTerminalState mReplicatedState = EACPRTerminalState::Open;

	/** Set by the owning buildable; see SetQuantizedOutward. */
	FIntVector mQuantizedOutward = FIntVector( 0, 0, 0 );
};
