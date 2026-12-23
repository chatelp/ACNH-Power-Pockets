# ACNH Power Pockets

![Power Pockets: pockets, Bells and designs for ACNH](banner.png)

**Fill your pockets fast, and see every change before a single byte is written.**

<img src="docs/design/readme/features.png" width="880" alt="What it does: ten slots in ten presses; favorites and catalog (69 built-in favorites, about 11,000 items, 113 collections); lists from catalogue.ac; your own designs on the island flag or in My Designs; every resident; Bells, Miles and loan; this week's turnips, read-only; nothing written until you apply">

**[Download the latest release](../../releases/latest)** · [Homebrew App Store](https://hb-app.store/switch/ACNH-Power-Pockets) · [GameBanana](https://gamebanana.com/tools/24975) · [Discussion on GBAtemp](https://gbatemp.net/threads/release-acnh-power-pockets-pocket-bells-editor-for-acnh-on-the-console-fork-of-acnh-save-editor-pre-release.686451/)

ACNH Power Pockets is a homebrew app for the Nintendo Switch (Atmosphère). It edits the pocket slots (20, 30 or 40, as many as you have unlocked), Bells and Nook Miles of any resident of your island, and the house loan, directly on the console. It also puts your own custom designs on the island flag or in My Designs, and shows this week's turnip prices, read from the save without changing it.

It is a fork of [ACNH-Save-Editor](https://github.com/cbreezy210/ACNH-Save-Editor) by cbreezy210. The save engine is the upstream one: the only things changed in it are file paths (the SD folder where it keeps its backups, and the resident whose file it opens). The interface is new, built around inventory work. See [Where it comes from](#where-it-comes-from).

> [!CAUTION]
> **This tool writes directly to your Animal Crossing: New Horizons save. A corrupted island may be impossible to recover.**
>
> - **Back up your save with [JKSV](https://github.com/J-D-K/JKSV) or [Checkpoint](https://github.com/BernardoGiordano/Checkpoint) before every editing session, and copy that backup to a computer.** The app's own SD backups are a safety net, not a replacement.
> - Play offline only, and never trade edited or unreleased items with other players. Editing saves may break Nintendo's terms of service.
> - Provided **as is, with no warranty of any kind** (MIT license). Not affiliated with or endorsed by Nintendo.

![Ten slots in ten presses: Nook Miles Tickets taken from Favorites, Y pressed ten times, then the Review screen and Apply](docs/screenshots/demo.gif)

## What's new

- **1.6.0** (December 2026): your own designs on the island flag or in My Designs, drawn, opened or scanned on your phone. See [Custom designs](#custom-designs).
- **1.5.0** (December 2026): every resident of the island. **ZL / ZR** shows their pockets, **X** edits their pockets, Bells and Nook Miles.
- **1.4.1** (December 2026): installed from the Homebrew App Store, the app leaves updates to the store.
- **1.4.0** (November 2026): lists from catalogue.ac sent from your phone, and updates from the app.

Every version and its notes: [Releases](../../releases).

## Contents

- [What's new](#whats-new)
- [A quick tour](#a-quick-tour)
- [First-use test](#first-use-test)
- [Install](#install)
- [Using it](#using-it)
- [How your save is protected](#how-your-save-is-protected)
- [Known limitations](#known-limitations)
- [Files on the SD card](#files-on-the-sd-card)
- [Troubleshooting](#troubleshooting)
- [Building and testing](#building-and-testing)
- [Where it comes from](#where-it-comes-from)
- [Contributing](#contributing)
- [License and credits](#license-and-credits)

## A quick tour

Eight panels, switched with **L** and **R**: Pockets, Favorites, Catalog, Bells & Miles, Designs, Turnips, Loadouts and System. **A** opens a menu of actions for whatever is selected. **Y** does the most common one directly.

### Ten slots in ten presses

Pick an item once, from your favorites, the catalog, or your own pockets. Each press of **Y** drops it in the next empty slot. Occupied slots are never overwritten: replacing an item takes an explicit *Clear slot* first.

With the pocket upgrades from Nook's Cranny, the grid shows your 30 or 40 slots. The app reads how many you have from the save and never changes that number. Checked in the game (ACNH 3.0.3): items placed in slots 21 to 40 land exactly where they should.

![The Pockets panel with 40 slots in 4 columns](docs/screenshots/pockets-40.png)

| | |
|---|---|
| ![Favorites panel with the YOURS and BUILT-IN groups](docs/screenshots/favorites.png) | ![Action menu of a pocket slot](docs/screenshots/slot-menu.png) |
| **Favorites.** Yours first, then the 69 built-in ones: useful items and tools, fruits, vegetables, common and seasonal materials, and a few rare finds. Add or remove them from the app; they are saved on the SD card. | **One menu per slot.** Fill empty slots, change a quantity, pick the item up, favorite it, revert it, clear it. |

### Every resident of the island

**ZL / ZR** on *Pockets* shows the pockets of the island's other residents, with their name. Viewing them is read-only. To edit them, press **X**: the app restarts on that resident, and *Pockets*, *Bells & Miles*, the Review and Apply work as for the first resident. Each resident's backups go to a folder of their own. Started from the Homebrew Menu, the app opens on the first resident. Checked in the game (ACNH 3.0.3): tickets placed in the second resident's pockets were there in their game.

| | |
|---|---|
| ![Another resident's pockets, read-only, with X to edit them](docs/screenshots/resident-view.png) | ![Edit Marie's pockets? The app restarts on Marie](docs/screenshots/resident-edit.png) |
| **Another resident**, read-only. **ZL / ZR** for the next one. | **X: edit them.** The app restarts on that resident. |

### A picture and a color for every item

98 small original pictures, one per kind of item, tinted with the item's color when its name gives one. Items that never stack (clothes, furniture, fish and bugs, recipes, tools… about 10,500 of them) carry a `1/slot` badge and are never given a quantity they can't hold. For those items the game uses the "quantity" field to pick a variant, so a wrong number there would give you a different item. Items that do stack can't go past the game's own limit: 30 for wood and ores, 10 for tickets and fruit, 50 for fences, and so on.

| | |
|---|---|
| ![Catalog search results for sneakers, each in its own color](docs/screenshots/catalog.png) | ![The Japanese traditional collection, filtered to furniture](docs/screenshots/collections.png) |
| **Catalog.** Search about 11,000 named items by name or by hex ID. | **Collections.** 113 themed lists: a Japanese traditional style, furniture series, HHA themes, clothing styles. **ZL / ZR** keep one type of item. |

### Your catalogue.ac lists, sent from your phone

Plan a room on [The ULTIMATE Catalogue](https://catalogue.ac), then send your lists to the console over your own Wi-Fi, without taking the SD card out. **A › Fill pockets with this list** puts what a list still needs into your empty slots and skips what you already carry. See [Lists from catalogue.ac](#lists-from-catalogueac).

| | |
|---|---|
| ![Your lists in the Catalog: Receive a list, then two lists from catalogue.ac](docs/screenshots/lists.png) | ![A list from catalogue.ac open in the Catalog](docs/screenshots/list-open.png) |
| **Your lists**, above the collections. **A** for Fill pockets or Delete, **Y** to open. | **A list, open.** Take its items with **Y**, like any collection. |

### Bells, Miles and the house loan

Wallet, Bank, Nook Miles and House loan, stepped with the D-pad or typed in. A warning shows above the game's wallet limit (99,999).

![Bells and Miles panel with the number editor open](docs/screenshots/bells-miles.png)

### Your own designs on the island flag

Draw a 32×32 design on your phone, open an `.acnh` / `.nhd` file, or scan the QR code of a New Leaf design (the ones NookLink reads), then send it to the console over your own Wi-Fi. In the **Designs** panel, **Y** puts it on the island flag and **A › Put in My Designs…** in one of your 100 slots. Like everything else, it is a pending change until you apply. See [Custom designs](#custom-designs).

| | |
|---|---|
| ![The Designs panel: designs received on the SD card, the island flag and My Designs](docs/screenshots/designs.png) | <img src="docs/screenshots/design-page.png" width="240" alt="The page served by the console, on a phone: a 32 by 32 editor, the game's colour sliders, Scan a QR code"> |

### This week's turnip prices

The game works out the whole week of Stalk Market prices when the week starts and keeps them in the save. The **Turnips** panel reads them: Daisy Mae's price, the twelve Nook's Cranny prices from Monday to Saturday, the week's pattern, a graph, and what the turnips in your pockets are worth now and at the best price still to come. The current half-day is highlighted from the console clock, past ones are grayed out.

This panel only reads. It has no action and never writes to the save. If the save is from a past week (you haven't played since Sunday), a banner says so, because the prices shown are last week's.

![Turnips panel: a large-spike week, Wednesday afternoon highlighted, and 400 turnips in the pockets](docs/screenshots/turnips.png)

### Five loadouts

Five pocket setups saved on the SD card, with a preview. Loading one is a pending change like any other.

![Loadouts panel with a preview of the saved pockets](docs/screenshots/loadouts.png)

### Nothing is written until you apply

Every edit stays in memory and is marked in amber. **+** opens the Review: each change as *before » after*. **Apply** writes them all in one go, **Discard** drops them, and quitting asks first. The only way to the save goes through this screen.

![Review screen listing pocket and money changes](docs/screenshots/review.png)

### Dangerous actions are hard to trigger

Restoring a backup and the Save Doctor write to the console right away. They live in the System panel, in red. They need **A** held for 1.5 seconds and are blocked while you have unapplied changes. The shoulder triggers do nothing.

| | |
|---|---|
| ![System panel with the direct-write actions and the Info pane](docs/screenshots/system.png) | ![Hold-to-confirm dialog before restoring a backup](docs/screenshots/danger-dialog.png) |
| **System.** Backups, repair, and read-only diagnostics of the save. | **Hold to confirm.** Releasing early cancels. |

## First-use test

Do this once, with a save you can afford to lose. It checks, on your console and your game version, the two things that matter most: the game accepts a save written by this tool, and stack quantities come out exactly as set.

1. Back up the save with JKSV or Checkpoint and copy the backup to a computer.
2. Launch Power Pockets. Put **Nook Miles Ticket** in an **empty** slot with quantity **9** (*Favorites* › *Take with quantity…* › 9, then **Y** in *Pockets*). Press **+**, then **Apply**. Change nothing else. Use a real stackable item: "gold bars", for instance, is a piece of furniture (the stackable material is "gold nugget").
3. Start the game:
   - **The save doesn't load, or the game offers to restore it:** stop. Restore your JKSV/Checkpoint backup and [report it](../../issues/new?template=bug_report.yml) with your game version.
   - **You get 9 tickets:** all good, quantities are exact.
   - **You get 10 tickets:** you are running version 1.0.0, which adds one item to every stack. Update to 1.0.1 or later.
   - **Any other number:** please [report it](../../issues/new?template=test_report.yml), with your game version.
4. Save in the game, quit, reopen Power Pockets and look at **System › Info › Region hashes**. It should read `personal 2/2 · main 19/19`. Report it if it doesn't.

## Install

Requirements: a Switch running Atmosphère, and Animal Crossing: New Horizons **3.0.x** (other save versions open read-only).

1. Download `ACNH-Power-Pockets-v1.6.0.zip` (or whatever is newest) from the [latest release](../../releases/latest) and extract it to the root of the SD card. It creates `switch/acnh_power_pockets/`. Builds of every commit are also in the [Actions tab](../../actions) (GitHub login required).
2. Fully close the game: HOME › highlight Animal Crossing › **X** › Close. A suspended game overwrites your edits on its next autosave.
3. Hold **R** while starting Animal Crossing to open the Homebrew Menu, then launch **ACNH Power Pockets**. Launching from the Album is refused: it doesn't give the app enough access.

The folder should contain:

| File | Needed? |
|---|---|
| `acnh_power_pockets.nro`, `font.ttf` | Required |
| `items.txt` | Strongly recommended: item names, favorites and the `1/slot` protection depend on it |
| `item_glyphs.png`, `item_glyphs.txt` | Strongly recommended: item pictures, and the kinds of items that never stack (without them, the `1/slot` protection only covers tools and the few items listed in `nonstackable.txt`) |
| `item_stacks.txt` | Strongly recommended: the largest stack the game allows for each item (without it, quantities are only kept within 1–99, and the game cuts a stack that is too large in its own way) |
| `item_collections.txt` | Recommended: the collections of *Catalog* and its type filter (without it, *Catalog* only searches) |
| `catalogue_ac.txt` | Recommended: the colors of clothing in lists from catalogue.ac (without it, clothing in those lists is skipped) |
| `jsQR.txt` | Recommended: reading NookLink QR codes on the *Send a design* page (without it, the page can still draw and open design files) |
| `icon.png`, `ui_icons.png`, `author.png`, `nonstackable.txt` | Optional: icons, the picture in *About*, extra `1/slot` rules |

### Updating from the app

From version 1.4.0, *System › About and updates › Check for updates* looks for a newer release on GitHub and can install it.

![System › About and updates: the author, the credits and Check for updates](docs/screenshots/about.png)

- **Nothing happens on its own.** The app connects only when you press that button and confirm, never turns Wi-Fi on, and sends nothing about you or your save. Going online with custom firmware is at your own risk; you can always update by hand instead.
- **What is checked:** the connection is HTTPS with certificate verification, the package must be the one published in this repository, and its SHA-256 must match the one GitHub publishes. A package with anything unexpected in it is refused whole.
- **What is replaced:** the files of the release, in `switch/acnh_power_pockets/`. Your save, backups, loadouts, favorites and your `nonstackable.txt` are not touched. The installation runs when the app closes, after the save was closed.
- **If it goes wrong:** a failed or interrupted installation is undone, at once or at the next launch. Until the new version has started once, the old one stays next to it as `acnh_power_pockets_previous.nro`: launch that one from the Homebrew Menu to go back. Afterwards it is kept as `update/previous.nro`.

It only works for the copy of the app at `switch/acnh_power_pockets/acnh_power_pockets.nro`.

**Installed from the Homebrew App Store?** Then the store updates the app, and the app never updates itself: from version 1.4.1, when the store's record of the app is on the SD card (`switch/appstore/.get/packages/ACNH-Power-Pockets/manifest.install`), *About and updates* has no *Check for updates* button and says to update it in the store. One manager per install keeps the files on the SD card the way the store expects them. If you installed it from the store and want to update by hand instead, uninstall it in the store first.

### Lists from catalogue.ac

From version 1.4.0, the lists you make on [The ULTIMATE Catalogue](https://catalogue.ac) show up in *Catalog › Browse collections › Your lists*. Open one and take its items with **Y**, or use **A › Fill pockets with this list**: what the list still needs goes into your empty slots, with the quantities. What your pockets already hold is skipped, so after a trip home a second Fill brings the rest of the list. As always, nothing is written until you apply.

To get a list onto the console, without taking the SD card out:

| | |
|---|---|
| ![The Receive screen: an address and a 4-digit code](docs/screenshots/list-receive.png) | <img src="docs/screenshots/receive-page.png" width="240" alt="The page served by the console, on a phone: the code, the export file or share link, Send"> |

1. In Power Pockets: *Catalog › Browse collections › Receive a list from catalogue.ac*. The console shows an address and a 4-digit code.
2. On your phone or computer, on the same Wi-Fi, open that address. Drop the file from catalogue.ac's menu › *Export*, or paste a list's share link (`https://catalogue.ac/?l=…`), type the code and send.

The page is served by the console itself, on your own network, and only while that screen is open. Nothing goes through the internet. Five wrong codes close it. You can also copy an export into `switch/acnh_power_pockets/lists/` (SD card, FTP or MTP).

What comes across: furniture, items and clothing in the right color. Furniture comes in its base color or pattern. Recipes and villagers are skipped, and the app says how many.

### Custom designs

The **Designs** panel lists the designs on the SD card (`switch/acnh_power_pockets/designs/`, `.acnh` or `.nhd` files of 680 bytes, the game's own layout) next to your island: the flag and the 100 slots of My Designs.

To get a design onto the console: *Designs › Receive a design…*, then open the address on your phone or computer, on the same Wi-Fi, and type the 4-digit code. The page can:

- **draw** one: 32×32, 15 colours plus transparent, picked with the game's own sliders (30 hues, 15 vividness, 15 brightness) or typed as a hex colour; pen, fill, picker, mirror, undo;
- **open a file**: `.acnh` (ACPatterns), `.nhd` (NHSE) or `.acnl` (New Leaf);
- **scan a QR code** from a photo: the QR codes of New Leaf designs, as NookLink reads them (one QR code; PRO designs, made of four, aren't supported). The phone's camera takes the picture; the page reads it with [jsQR](https://github.com/cozmo/jsQR), served by the console (`jsQR.txt`, JavaScript kept under a `.txt` name);
- **turn a picture** into a design (cropped square, 15 colours).

A received design is only kept on the SD card. In *Designs*, **Y** puts it on the island flag; **A › Put in My Designs…** asks for a slot, and asks again before replacing a design you have (save that one to the SD card first if you want to keep it). On the island side, **A** › *Save to the SD card* copies any design you have to a file.

A design put on the island becomes yours: the island and player of the loaded resident replace the author, as NHSE does. The flag shows it only if your island flag already uses a custom design (set once in the game, at Resident Services).

### Already using ACNH-Save-Editor?

Power Pockets has its own file name and its own folder (`switch/acnh_power_pockets/acnh_power_pockets.nro`). Nothing is replaced and nothing is shared: its backups, loadouts and settings are separate from those of upstream, which stays in `switch/acnh_editor/`. A `.nro` has no application ID, so the two can't clash on the console.

- To bring your loadouts over, copy `l_0.dat` … `l_4.dat` from `switch/acnh_editor/` into `switch/acnh_power_pockets/`.
- Don't copy `backup_*.dat`: Power Pockets only restores backups that match the current save, and makes its own.
- Both apps edit the same save. Use one at a time, and remember that upstream writes on a single press of **A**.

## Using it

### Buttons

| Button | Does |
|---|---|
| **L / R** | Switch panel (it wraps around: **R** on System goes back to Pockets) |
| **D-pad / left stick** | Move (hold to repeat) |
| **A** | Open the action menu for the selected thing |
| **Y** | Its default action (the first line of that menu) |
| **B** | Close a menu, dialog or number editor |
| **+** | Review pending changes, then Apply / Discard / Quit |
| **−** | Discard all pending changes |
| **X** | In *Catalog*: search, from any page or row. In *Pockets*, while viewing another resident: edit their pockets (the app restarts on them) |
| **ZL, ZR** | In *Pockets*: another resident of the island (read-only until you press **X**). In *Catalog*: the type filter (All, Furniture, Walls/floors/rugs, Clothing, Other). Nothing elsewhere, on purpose |

### Panels

| Panel | For |
|---|---|
| **Pockets** | Your 20, 30 or 40 slots, in 2, 3 or 4 columns of 10. **Y** places the item in hand in the next empty slot, or picks up the item under the cursor when your hand is empty. Menu: *Fill empty slots*, *Take in hand*, *Quantity…*, *Held quantity…*, *Enter item ID (hex)…*, *Add/Remove favorite*, *Revert to original*, *Clear slot*. |
| **Favorites** | Two groups, each A to Z: **YOURS**, then **BUILT-IN**. **Y** takes one and jumps back to Pockets. A built-in favorite can be hidden, and comes back with *Restore default favorites*. |
| **Catalog** | Search by name or 4-digit hex ID: **X** opens the keyboard from anywhere in the results. Or, on the top row, **▶** › *Browse collections*: 113 themed lists (a Japanese traditional style, 49 furniture series, 46 HHA themes, clothing styles and themes), each A to Z, and your lists from catalogue.ac. **ZL / ZR** keep only one type of item. ★ marks your favorites. |
| **Bells & Miles** | Wallet, Bank, Nook Miles, House loan. Step with the D-pad (±1,000 / ±100,000, ×10 after holding 2 s) or type a value. A warning shows above the game's wallet limit (99,999). |
| **Designs** | Designs on the SD card, the island flag and My Designs. **Y** puts the selected design on the flag; menu: *Put on the island flag*, *Put in My Designs…*, *Delete from the SD card*; on the island side: *Revert this change*, *Save to the SD card*. Row 0 receives a design from your phone. |
| **Turnips** | Read-only: Daisy Mae's price, the week's prices and pattern, a graph, and the value of the turnips you carry. A banner warns when the prices are from a past week. |
| **Loadouts** | Five saved pocket setups. Loading one is a pending change like any other. |
| **System** | Restore backups, Save Doctor, reload your lists, diagnostics, *About and updates*, quit. |

### Recipes

- **Ten stacks of Nook Miles Tickets:** **R** › *Nook Miles Ticket* › **A** › *Take with quantity…* › 10 › **A**, then **Y** ×10, then **+** › **Apply**.
- **Copy something you already carry:** in *Pockets*, select it and press **Y** with an empty hand to pick it up, then **Y** again to place copies.
- **Fill every free slot:** take an item, then **A** › *Fill empty slots*.
- **Undo one slot:** **A** › *Revert to original*. **Undo everything:** **−**.
- **Add a favorite:** find the item in *Catalog* › **A** › *Add to favorites*.
- **Furnish a Japanese room:** *Catalog* › **▶** › **A** › *Japanese, traditional* › **ZR** (Furniture), then **Y** on what you want.

## How your save is protected

**Every Apply:**
1. Before its first write, copies the console's current save to `session_*.dat` on the SD card: the **pre-edit backup**. It is kept, across relaunches too, for as long as the console still holds what the app wrote last. Once the game has saved again, the next Apply takes a fresh one. So it always holds the last state written by the game itself.
2. Recomputes the save's 21 integrity hashes in memory and checks them all. If one doesn't match, nothing is written.
3. Hands your changes to the upstream engine. The engine first writes `backup_*.dat` (the state before this Apply), then writes and commits the save.
4. Reloads the "original" state only if every step succeeded. If anything fails, your changes stay pending and the app says what happened.

**Before any restore**, the backup is checked on a decrypted copy: sizes and value checksums must match, and it may only differ from the current save where this app writes (pockets and pocket upgrade slots, the four values, eight repair fields, the island flag and My Designs). Otherwise the restore is refused. A backup that is incomplete, damaged, or older than the game's last save is never offered.

**Each resident has their own backups.** When you edit another resident, the backups above go to `Villager1/` (and so on) next to the first resident's files, so a restore only ever puts back the resident you are editing.

**The app's backups are not full backups.** They hold `personal.dat` and `main.dat` only, without the key files. They can't be restored with another tool, and they stop being usable as soon as the game saves again.

**What this does *not* protect you from:** a game version with a different save layout (the app goes read-only when file sizes are unexpected, but that check is not exhaustive), power loss at the wrong moment, or SD card failure. That is why the JKSV/Checkpoint backup at the top of this page matters.

## Known limitations

- **Save hashes.** The game protects each region of the save with a hash and refuses the whole save when one is stale. Power Pockets recomputes all 21 before writing (upstream's unreleased source, which this fork started from, had stopped doing it), and System › Info shows how many match. Checked in the game on ACNH 3.0.3; no problem reported since the first release (November 2026).
- **Slow start on a save with a stale hash.** If a save was written without its hashes (by an earlier build of this app, for instance), the inherited engine rescans the files at launch. The "Reading the save…" screen can then stay up for tens of seconds, or minutes (estimates, not measured on a console). It is not frozen: wait, then run the Save Doctor.
- **Editing another resident restarts the app.** The save is read once, at launch, for one resident: switching with **X** starts the app again on them. Viewing (**ZL / ZR**) needs no restart. The house loan is only shown for the island's first resident.
- **Save versions 3.0.x only**; anything else is read-only.
- **Turnips panel: not yet checked against the game.** The prices and the pattern are read where NHSE documents them for 3.0.x. The date of the last save, used to tell this week from a past one, is read where the Turnips homebrew reads it. Compare with Daisy Mae and Nook's Cranny the first time.
- **Custom designs: normal designs only** (no PRO designs, no Able Sisters). The island flag and My Designs are written where NHSE documents them for 3.0.x, the way NHSE does it; both were checked in the game (ACNH 3.0.3).
- Item names are English, from `items.txt`. About 6 % of the named items have no picture rule yet and show a "?".

## Files on the SD card

All in `sdmc:/switch/acnh_power_pockets/`.

| File | Written by | What it is |
|---|---|---|
| `user_favorites.txt` | the app | Your favorites. Plain text, safe to edit. `.bak` keeps your previous version. |
| `nonstackable.txt` | you | Extra `1/slot` rules (optional) |
| `item_glyphs.png`, `item_glyphs.txt` | you (install) | Item pictures, the rules that pick a picture and a color for each item, and which kinds of items never stack |
| `item_stacks.txt` | you (install) | Largest stack of each item, from NHSE's item data (`tools/make_item_stacks.py`) |
| `item_collections.txt` | you (install) | Catalog collections and the type of each item, from the community ACNH data spreadsheet (`tools/make_item_collections.py`) |
| `backup_personal.dat`, `backup_main.dat` | the app | Save as it was before the last Apply |
| `session_personal.dat`, `session_main.dat` | the app | Pre-edit backup: save as the game last wrote it, before this app's first write |
| `session_mark.txt` | the app | Tells the app whether the pre-edit backup still matches the console (don't edit) |
| `damaged_*.dat` | Save Doctor | Copy taken before a repair |
| `Villager1/` … `Villager7/` | the app | The same backups (`backup_*`, `session_*`, `damaged_*`, `layout_*`) for another resident you edited. The files above are the first resident's |
| `l_0.dat` … `l_4.dat` | the app | Loadouts: 160 bytes for 20 slots (the upstream format), 320 bytes for 30 or 40 slots |
| `layout_*.dat` | the app | Cache of the save's region layout |
| `lists/` | the app, or you | Lists from catalogue.ac: one `.json` file per list received (sending a list again replaces it), and the exports (`.json`) or share links (`.txt`) you copy there yourself. Delete them from *Your lists* or by hand |
| `designs/` | the app, or you | Custom designs: one `.acnh` file per design received or saved from the island, and the `.acnh` / `.nhd` files you copy there yourself |
| `jsQR.txt` | you (install) | The QR code reader of the *Send a design* page (optional) |
| `update/` | the app | A downloaded update, and the previous version after an update (`previous.nro`) |
| `dev_channel.txt` | the app | Developer builds only: tells the app to look for test builds. Delete it to go back to releases |

`user_favorites.txt` format:
```text
+16DB Nook Miles Ticket     a favorite you added (the hex ID counts, the name is a reminder)
-0A4E gold roses            a built-in favorite you hid
```

`nonstackable.txt` format (rules apply top to bottom):
```text
golden axe     exact item name, case-insensitive
0x0A1B         item ID
~wand          every item whose name contains "wand"
-Wandering     undo a match
```
Tools (axes, nets, fishing rods, shovels, watering cans, slingshots, ladder, vaulting pole) are `1/slot`, and so are whole kinds of items (clothes, furniture, fish, recipes…) through `item_glyphs.txt`. `item_stacks.txt` then has the last word for the items it knows: a limit of 1 makes an item `1/slot`, a larger one makes it stack. The shipped `nonstackable.txt` adds wands, saplings and sprouts, and its rules apply last, so it can also take an item off the list.

`item_glyphs.txt` documents its own format at the top of the file. A mistake in it only changes the pictures and which items are treated as `1/slot`.

## Troubleshooting

| Symptom | Fix |
|---|---|
| "The save can't be opened" | The game is still running or suspended. Close it fully (HOME › X › Close), then relaunch through the game holding **R**. |
| Red "missing file" or "unreadable file" text at launch | `font.ttf` is missing from `sdmc:/switch/acnh_power_pockets/`, or its copy is damaged. |
| Names show as `ID 16DB` | `items.txt` is missing. Editing still works, but favorites become read-only and the `1/slot` protection is off: put the file back before placing items. |
| No pictures next to the items | `item_glyphs.png` or `item_glyphs.txt` is missing. System › Info says "no pictures". Put them back: without them the `1/slot` protection only covers tools. |
| A stack shows ⚠ and "more than the game allows" | It was set above the game's limit, by version 1.0.0 or another editor. *Quantity…* › **A** brings it back to the limit. Left as it is, the game shows it wrongly: 50 wood came out as 11, and 61 iron nuggets showed no number at all. |
| The game says the save data is corrupted | Restore your JKSV/Checkpoint backup. Or, in Power Pockets: System › *Restore pre-edit backup* (the state before your edits), or System › *Save Doctor* (keeps your edits and recomputes the hashes). Then please [open an issue](../../issues). |
| Amber banner "Stale integrity hash" | The save on the console has a hash that doesn't match its data, and the game would refuse it. System › *Save Doctor* fixes it; so does any Apply. |
| Stuck on "Reading the save…" | Not frozen. With a stale hash on the console the launch scan is slow (up to minutes). |
| "This backup doesn't belong to the current save" | The game has saved since the backup was made, or the file is damaged. It can't be restored; use your JKSV/Checkpoint backup. |
| "Read-only: unsupported save version" | Your save isn't the 3.0.x layout this engine knows. Nothing will be written. |
| Changes vanished in the game | The game was suspended while you edited, or you quit without **Apply**. |
| "The secure connection to GitHub couldn't be verified" | Usually the console's date is wrong (time travel). Set it right, or update by hand. |
| Restore is blocked | Apply or discard your pending changes first, or the last backup wasn't written completely (System › Info). |

## Building and testing

You need devkitPro with `switch-dev`, `switch-sdl2`, `switch-sdl2_ttf` and `switch-curl`. Then run:
```sh
make
```
Each push builds the `.nro` in GitHub Actions (`devkitpro/devkita64` container) and uploads the SD-card folder as an artifact.

You can check the project without a Switch:
```sh
git remote add upstream https://github.com/cbreezy210/ACNH-Save-Editor.git && git fetch upstream
python3 tools/check_engine_untouched.py upstream/main   # proves the save engine matches upstream, SD folder name aside
sh tests/host/run.sh            # unit tests (updates interrupted at every step, catalogue.ac lists, the Receive server over real sockets), parser fuzzing, item-picture rules vs the design tool, compile check
sh tests/host/engine_bench.sh   # the real main.cpp on a fake console: byte-exact Apply / restore / Doctor, injected failures
PP_REAL_SAVE=<unzipped JKSV backup> sh tests/host/engine_bench.sh real_save   # same checks on a dump of your own save
sh tests/host/ui_shots.sh       # the real UI with a fake engine: flows and failure dialogs, with screenshots
sh tests/host/ui_gallery.sh     # regenerates the screenshots and the demo animation of this README
```
The two `ui_*` scripts need SDL2 and SDL2_ttf (`brew install sdl2 sdl2_ttf`) and Python Pillow. Pillow also enables the item-picture check in `run.sh`.

| Path | Contents |
|---|---|
| `source/main.cpp` | Upstream save engine and the wiring to the UI |
| `source/pp_model.*` | Testable logic: slots, pending changes, favorites, `1/slot` and picture rules, backup checks, turnip prices |
| `source/pp_lists.*`, `source/pp_receive.*` | catalogue.ac lists (export and share-link reader) and the local "Receive a list" server (testable) |
| `source/pp_update.*`, `source/pp_net.*` | Updates: release check, package, installation and its undo (testable), and the HTTPS client |
| `source/pp_ui.*`, `source/pp_strings.h` | Panels, dialogs, every on-screen string |
| `tools/` | Engine check, the scripts that draw the logo, icons and item pictures, and the ones that build `item_stacks.txt` from NHSE and `item_collections.txt` from the community spreadsheet |
| `docs/design/` | Visual design system, item pictures, HTML mockups, the features card of this README (`docs/design/readme/`, rendered by its `render.sh`) |
| `docs/ux/UX_SPEC.md` | Interaction spec |
| `docs/engine/AUDIT_ECRITURE.md` | Read-only audit of the save-writing code |
| `docs/review/BUG_HUNT.md` | Pre-console bug hunt: findings, fixes, remaining risks |

The documents in `docs/` are written in French.

## Where it comes from

Power Pockets starts from [ACNH-Save-Editor](https://github.com/cbreezy210/ACNH-Save-Editor) v1.4.1 (commit `731c228`) by cbreezy210, a native Switch save editor for Animal Crossing. Everything that reads, decrypts, encrypts and writes the save is upstream code. Two things were changed in it, both in file paths: the SD folder of its own files (`backup_*.dat`, `damaged_*.dat`, `layout_*.dat`), so that Power Pockets and upstream never share a file; and, from version 1.5.0, the resident whose `personal.dat` it reads and writes (`Villager0` upstream), with that resident's backups in a folder of their own. The resident is chosen once, at launch, before the save is read. A script checks on every push that these are the only differences, down to the byte.

One step was added around the engine, not inside it: just before each write, Power Pockets recomputes the save's integrity hashes in memory. The engine then writes those bytes as they are.

What changed is everything you see and touch:

| ACNH-Save-Editor | ACNH Power Pockets |
|---|---|
| **A** saves to the console immediately | Changes are prepared, reviewed, then applied together |
| One slot per save | Any number of slots per Apply, **Y** fills the next empty slot |
| The first 20 pocket slots | All the slots you have unlocked (20, 30 or 40), read from the save |
| Favorites compiled into the app | Favorites editable in the app, stored on the SD card |
| Item names only | A picture and a color for each item |
| Quantity asked for every item, up to 99 | `1/slot` items flagged, no quantity asked; stacks kept within the game's limit for each item |
| **ZL** restores in one press, **ZR ZR** runs the Doctor | Both in the System panel, hold-to-confirm, blocked with pending changes |
| One rolling backup | Rolling backup plus a pre-edit backup kept until the game saves, both validated before restoring |
| Integrity hashes: rewritten for regions guessed by scanning (v1.4.0 release), not rewritten at all (later, unreleased source) | Rewritten from the fixed 3.0.x region table, and all 21 checked before anything is written |

The logo, icons and item pictures are original drawings made for this project. They are not taken from the game.

Upstream's own history and plans: [ROADMAP.md](ROADMAP.md) (kept unchanged).

## Contributing

The most useful contribution right now is a **first-use test report**: [open one here](../../issues/new?template=test_report.yml). It asks for your game version, your firmware/Atmosphère version, how many tickets you got, and what System › Info showed. For anything that went wrong, use the [problem report](../../issues/new?template=bug_report.yml).

Pull requests are welcome for the interface, tests and docs. Changes to the save engine (`source/main.cpp` engine blocks) need a strong case and a way to test them. `tools/check_engine_untouched.py` fails on purpose when the engine changes.

## License and credits

MIT. See [LICENSE](LICENSE). Copyright cbreezy210 (upstream) and the Power Pockets contributors.

Five shipped data files keep their own license (details in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md), texts in [`licenses/`](licenses)): `items.txt` and `item_stacks.txt`, item data from NHSE (GPL-3.0), `item_collections.txt`, from Norviah's JSON of the community spreadsheet (MIT), `font.ttf`, the Varela Round font (SIL OFL 1.1), and `jsQR.txt`, the jsQR library (Apache-2.0).

- **cbreezy210** — [ACNH-Save-Editor](https://github.com/cbreezy210/ACNH-Save-Editor), the save engine this project runs on.
- **kwsch and [NHSE](https://github.com/kwsch/NHSE)** — the ACNH save-format research everything here relies on, the item names table (`items.txt`) and the item kinds and stack limits behind `item_stacks.txt` (GPL-3.0).
- **The [Animal Crossing: New Horizons data spreadsheet](https://docs.google.com/spreadsheets/d/1mo7myqHry5r_TKvakvIhHbcEAEQpSiNoNQoIS8sMpvM) community and Norviah's [animal-crossing](https://github.com/Norviah/animal-crossing) JSON (MIT)** — the series, themes, styles and tags behind the Catalog collections (`item_collections.txt`).
- **[The ULTIMATE Catalogue](https://catalogue.ac)** — the lists this app can import, and the color table of its clothing (`catalogue_ac.txt`, `tools/make_catalogue_ac.py`). Not affiliated.
- **averne and [Turnips](https://github.com/averne/Turnips)** — the turnip prices previewer that inspired the Turnips panel, and the location of the save date. No code was taken from it.
- **Cosmo Wolfe and [jsQR](https://github.com/cozmo/jsQR)** — the QR code reader of the *Send a design* page (Apache-2.0).
- **[devkitPro](https://devkitpro.org) / libnx**, **SDL2**, **SDL_ttf**, **stb_image**, **[curl](https://curl.se)** (`licenses/curl.txt`).
- The portrait in *About* (`author.png`) is not under the MIT license; please replace it in a fork.
- **Varela Round** font by The Varela Round Project Authors (SIL Open Font License 1.1).
