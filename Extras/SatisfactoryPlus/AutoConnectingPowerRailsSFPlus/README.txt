Auto-Connecting Power Rails - SatisfactoryPlus patch (KDataForge pack)
=====================================================================

What it does
------------
With SatisfactoryPlus installed, the "Power Rails" package never shows up in the AWESOME Shop,
for two reasons:

- SatisfactoryPlus rebuilds the game's list of schematics and keeps only the ones registered with
  it. Other mods' schematics, like the Power Rails package, are dropped. This pack registers it.
- The package waits for the vanilla "Basic Steel Production" milestone, which SatisfactoryPlus
  replaces with its own. This pack makes it wait for SatisfactoryPlus's Tier 3
  "Basic Steel Production" milestone instead.

Nothing else changes: same price (4 FICSIT Coupons), same recipes, same place in the shop
(Management > Power).

It only does anything when both SatisfactoryPlus and Auto-Connecting Power Rails are loaded.
KDataForge is already installed with SatisfactoryPlus; nothing else is needed. It works with
every version of Auto-Connecting Power Rails.

Install
-------
1. Close the game.
2. Copy this whole folder (AutoConnectingPowerRailsSFPlus, with pack.yml inside it) to

     <Satisfactory install folder>\FactoryGame\DataForge\AutoConnectingPowerRailsSFPlus\

   For Steam that is usually
     C:\Program Files (x86)\Steam\steamapps\common\Satisfactory\FactoryGame\DataForge\AutoConnectingPowerRailsSFPlus\
   Create the DataForge folder if it does not exist. Afterwards pack.yml must be at
     ...\FactoryGame\DataForge\AutoConnectingPowerRailsSFPlus\pack.yml
3. Start the game and load your SatisfactoryPlus save.

Check that it worked
--------------------
- Type  /kdf report  in chat. The pack "AutoConnectingPowerRailsSFPlus" should be listed with
  its two documents applied and no errors.
- Once SatisfactoryPlus's Tier 3 "Basic Steel Production" milestone is bought (or if it already
  is), "Power Rails" appears in the AWESOME Shop under Management > Power.

Multiplayer: every player and the host/server need the same pack installed.

Remove
------
Delete the AutoConnectingPowerRailsSFPlus folder. If you already bought the Power Rails package,
it stays bought.
