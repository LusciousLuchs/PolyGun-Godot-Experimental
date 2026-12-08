# Changelog

Versions are `MAJOR.MINOR.PATCH-stage`, for example `0.1.0-alpha`.

- **Stage** is how finished a version is: `dev` (in progress, things change daily), then `alpha`, `beta`, `rc` (release candidate), then no label for a full release.
- **MINOR** goes up for each release with new features while the game is in early access (0.x). **PATCH** goes up for fixes to a released version. **MAJOR** becomes 1 at the first full release.
- **Blueprint format** is a separate number saved inside every blueprint. It only goes up when older versions of the game would load a design wrongly, so blueprints keep working across most updates. Opening a blueprint from a newer version shows a warning.

The version is set in one place, at the top of `CMakeLists.txt`.

## 0.10.20-alpha

### Stripper clips you can see
- A stripper clip is now a real object: a spring-steel channel with curled lips holding the rims.
- When you load with one, it sits in its guides over the magazine and the rounds are pushed down into it one at a time. Then the empty clip is flicked away: it lands on the table on the bench, and on the floor on the range.
- The test bench shows all of this even when there's no animation: R holds the bolt open while the clip goes in.
- A built-in box magazine now takes stripper clips from the start (a tube or a belt doesn't). Older guns keep what they had. You can change it under **Loaded with**.
- The **Build a bolt-action rifle** lesson now loads with clips.

## 0.10.19-alpha

### Build your first real guns, step by step
- Two new lessons under **Start here**: **Build a pistol** (a 9 mm self-loader fed from a magazine) and **Build a bolt-action rifle** (5.56, a turning bolt, a built-in magazine).
- Each one goes a small piece at a time: barrel, slide or bolt, track, spring, magazine, ejector, grip or stock. Every step has **Do it for me**, so you're never stuck.
- The finished guns really work: they feed, fire, throw out the empty cases and keep going until the magazine is empty. They still work if your parts are drawn a little off.

### Smaller things
- **Lips let go at** (Magazine section): how far the bolt pushes the top round forward before the lips let it go. Long rifle rounds feed better at about 15%.
- A magazine you make yourself no longer bumps into the frame and stops the gun firing.
- The test bench no longer counts a jam while a self-loader is chambering a round that then fires fine.
- The test bunker's walls no longer flicker when the camera is far out.

## 0.10.18-alpha

### Tutorials, rewritten
- Every lesson now matches the editor as it is today: Block, Push/pull and Move, Points, Edges and Faces, the bottom bar, the Look and Operation tabs.
- **28 lessons**, sorted under headings: Start here, Building, Making it fire, Working actions, Testing and playing, Bigger and stranger, Maps.
- New lessons: **Shaping parts**, **Joining parts and making them move** (with Wiggle and Is it stable?), **More building tools**, **Layers and reference pictures**, **Colours, materials and finishes**, **Sights**, **The firing range**, **Attachments**, **Launchers, rockets and cannons**, **Muzzle loaders** and **Energy weapons**.
- The older lessons are rewritten: feeding and magazines, extraction, fire control, locking the breech, the test bench, animations (with Made for you and versions) and the level editor (flying the camera, arrows, rotating, corners).
- Lessons about firing start with a barrel already on the frame, so there's something to set up.
- More steps tick themselves off when you do them, and the glowing outline points at the right button.
- The lesson list shows each lesson's whole description (long ones were cut off).
- Fixed: the working-action lessons showed "\n" in their text.

## 0.10.17-alpha

### Bigger weapons
- New kinds of round: **recoilless** (the gas goes out the back through a vent and cancels the kick) and **rockets** (a motor that keeps pushing after it leaves the tube, with fins). Any projectile can carry **explosive**: high explosive, fragmentation or shaped charge, with an impact or time fuze.
- New built-in rounds: 30mm cannon, 37mm solid shot, 40mm grenade, 75mm field gun, 57mm and 84mm recoilless, 66mm and 70mm rockets, and a little hobby rocket.
- A breech can have a **vent** behind it. Open wide enough, the tube loads from behind at any time.
- On the range, rockets fly under thrust, shells explode and hurt anyone nearby (you too), and standing behind a recoilless gun or rocket tube is dangerous.
- New barrels are weighed as tubes: their bore no longer counts as solid metal, so big launchers aren't absurdly heavy. Older guns keep their weight.

### 3D round designer
- **Open it in 3D** in the cartridge designer: turn the round round, cut it in half to see the case, powder, core, explosive or rocket motor inside, and drag handles on its outline. The flat designer stays as it was.

### Designing
- **Pick several parts**: Shift or Ctrl click in Part mode, or drag a box. Move, nudge, colour, weld, copy or delete them together.
- **Leaned parts** can be pushed, pulled and reshaped corner by corner, like flat ones.
- **Scaling a hollow part** scales its walls with it.
- Holes inside **3D-vertex parts** now count in the physics: things can pass through them.
- **Swings out**: a part can turn out of the side view on a hinge (a swing-out crane, a side-folding stock, a flip-up cover). It stops against anything in its way, and can spring back. On the bench, drag it with Shift.
- **Is it stable?** runs the gun for a moment and says, in plain words, what shakes and against what, what falls or drifts away, which pins or tracks are pulled apart, and what's drawn inside something else. It's in How it moves and on the Wiggle panel.

## 0.10.16-alpha

### Wiggle
- **Wiggle** is now only for trying how the parts move: the gun is empty there and nothing fires. Rack the slide, swing a lever, push the trigger and watch the parts follow their pins, slots and springs.
- Loading and firing stay on the **Test bench**. Switching between the two sets the gun up again for each.

## 0.10.15-alpha

### Report a problem
- **Report a problem** (main menu, pause menu, About) opens the feedback form in your browser.
- After a crash, the game asks once if you'd like to report it, and copies the crash details for you to paste into the form.

### Locking the slide back
- **K** now locks the slide back by hand: press it, pull the slide back, and it stays there. Press K again (or rack it) to let it go. The gun needs a bolt catch (Operation tab > Bolt catch).
- Animation keys can **Lock the slide back** and **Let the slide go**.
- Made reload animations where the same hand opens the action and loads it now lock the slide back while the hand is away, so stripper clips and loose rounds go into an open action and a round gets chambered. Remake a gun's reload in *Made for you* to get this.

### Feeding
- Each gun has a **Feeding** choice: *Realistic* (real rounds pushed by your parts) or *Simple* (rounds go straight in). After a feeding jam on the bench you're offered the switch.

### Editor
- The Bolt tab is now the **Bolt** section of the Operation tab.
- **Picture angle** (Look tab > Finish) turns a part's finish picture.
- The **Stained wood** and **Blued steel** finishes now take the part's colour like the others. Guns already using them look the same as before.
- Main menu buttons no longer show a thin line through their orange bar.

## 0.10.14-alpha

### Barrels
- The Barrel tool now makes four kinds: **rifled, bored through** and **smoothbore, bored through** (open at the back, chambered for a cartridge, loaded from the breech), and **smoothbore musket** (.69) and **rifled musket** (.58, Minie ball), loaded from the muzzle.
- A barrel's panel picks between the four in one list, and turning one into another keeps it working.
- Fixed: changing a barrel's cartridge could make the whole barrel vanish. A barrel now grows round a bigger cartridge or bore; one you shaped yourself is only thickened where the chamber would break through.

### Several calibers on one gun
- Every chamber can take its own cartridge, with or without the Barrel tool: a rifle over a shotgun, a pistol with a shotgun barrel under it. The magazine feeds the first.
- The Firing tab shows each chamber as a row: what closes its breech, and its cartridge right beside it. The breech list puts bolts first and shows which cartridges each part already closes.

### Parts that name themselves
- A part you haven't named is named from its job, and follows along: *Bolt (9x19mm)*, *Magazine (17 rounds, 9x19mm)*, *Barrel 2 (12 gauge)*. Change the cartridge or the magazine size and the name changes too.
- Type a name of your own and it's kept.

## 0.10.13-alpha

### Finishes with real depth
- Every built-in finish now has its own shape: knurling has sharp ridges, waffle and diamond rubber have raised blocks, hammered metal has dents, checkering has cut grooves, wood shows its grain and pores.
- Deep finishes look sunk into the part when you see them at an angle: the raised bits hide the grooves behind them, instead of looking painted on.
- Rust stands up off the metal, pits and cracks sink in, and scratches cut a little into the surface.
- Your own pictures get a gentle relief from their light and dark.
- The Relief slider in the Look tab still sets how deep it all is (the middle is how the finish is made).
- Settings > Display > *Deep finishes* turns the angled depth off on slow graphics cards.

## 0.10.12-alpha

### Mirroring keeps cuts mirrored

- **Mirrored parts keep their cuts as a true mirror image.** Before, a cut on a mirrored part could come out flipped or turned the wrong way, mostly angled cuts and round-over cuts. Now every cut lands exactly where the mirror puts it, whichever way you mirror: across the gun, front to back, top to bottom, or over a mirror plane.
- The *Mirror X / Y / Z* buttons on a single cut use the same fix.

## 0.10.11-alpha

### Picking points, edges and faces

- **Part, Points, Edges and Faces** buttons at the top of the right-hand panel set what a click in the view picks. Part is the usual: a press on a part only moves it. It no longer grabs a corner or an edge and reshapes it by mistake.
- **Points**: click a corner, Shift-click for more, or drag a box over them. Drag a picked one to move them all.
- **Edges**: click anywhere along an edge, Shift-click for more, or drag a box. Drag to move them all. Ctrl-drag one edge pulls out a new step.
- **Faces**: click a face, Shift-click for more, or drag a box over its sides. Drag a picked face to push or pull them all together. Ctrl-drag extrudes one.
- **Drag parts across the gun**: a selected part shows arrows. Red moves it along, green up, and blue across the gun (its Z offset), no typing needed. Z is also in *Size and place* with X and Y.

## 0.10.10-alpha

### The attachment designer catches up

- Everything new in 0.10.9 works when designing attachments too: the bottom-left bar, the Look tab with bumpy finishes, mirror planes, read-only sizes and two-click holes. Attachments fitted to a gun show their relief on the bench and the range.
- A magazine attachment's settings are under its Attachment tab now, instead of a separate Mag tab.
- The Attachment tab has the same clear section headers as the rest of the panel, and the Look tab says "attachment" instead of "gun" there.

## 0.10.9-alpha

### A cleaner designer

Based on feedback from a 3D modeller who found building confusing.

- **The buttons moved to the bottom left**: undo and redo, history, Move / Rotate / Scale, sizes, snapping, units and the view buttons now sit in a bar at the bottom left of the view. The top bar keeps the menu, the modes and firing.
- **A Look tab**: colour, material, finish, relief, rust and grime, see-through and smooth shading moved out of the Part tab into their own tab, in separate sections. The Part tab's Material row opens it.
- **An Operation tab**: Firing, Magazine and Feeding are one tab now. Pick what it feeds from, and the magazine's settings are right there under it.
- **Clearer panels**: section headers stand out from the settings under them, and *How it moves* has big buttons.
- **Sizes you can read, not click**: with sizes on, the picked part shows the length of each edge and its thickness. They no longer get in the way of pushing faces. Type exact sizes in the Part tab's *Size and place*.
- **Fewer pop-ups**: the hover help is off by default (Settings > Interface turns it back on).

### Mirror planes

- **Mirror over any of the three directions**: the Part tab's *Mirror* section mirrors across the gun (side to side), front to back, or up and down.
- **Planes you place by number**: the Parts tab has *Mirror planes*. Add an X, Y or Z plane and type where it sits. Planes show in the view, and moving one moves the parts mirrored over it.
- Mirror over a saved plane, the gun's middle, its faces, its ends or its top and bottom. *Mirrored copy* makes a linked twin. *Flip it here* flips the part in place.

### Holes in two clicks

- The Holes tool works in two clicks: the first click sets the size, the second sets the angle (15-degree steps, Alt for free). Enter cuts it, Esc cancels. Dragging to size still works. Circles cut after the first click.

### Bumpy finishes

- Finishes have real relief now. Wood grain, stippling, knurling, checkering, cast metal and rust pits catch the light, and their hollows are a little rougher. The Look tab's *Relief* sets how deep it looks per part. Settings > Display > *Bumpy finishes* turns it off on slow computers.

## 0.10.8-alpha

### A better icon

- The PolyGun icon is redone: a faceted orange gem with a white crosshair on it, and POLYGUN under it. At small sizes, like the taskbar, it shows just the gem so it stays clear.

## 0.10.7-alpha

### A PolyGun icon

- The game's icon (the window, the taskbar, shortcuts, the installer and the Linux menu) is now a PolyGun one: a low-poly pistol on a steel plate with an orange rim, and POLYGUN under it. It's a stand-in until your own icon art is ready.

## 0.10.6-alpha

The Alpha 10 to-do list.

- **Extended magazines**: on a gun's Magazine tab, *Make an extended magazine* saves a longer copy that holds more rounds to your Attachments. Fit it on the test bench (Attachments) or take it from an attachment crate on the range: it goes into the magazine well in place of the gun's own, and fresh magazines on reload are the long ones too. Open it in the attachment designer to reshape it.
- **Working-action lessons**: six new tutorials build a working gun step by step: blowback, short recoil, long recoil, bolt action, gas operated, and gas with a rotating bolt. Every step has *Do it for me*, so you always end up with a gun that fires.
- **Joints are easier to place**: pin points, slot ends and spring ends snap onto corners and other joints. A picked slot has a square to move it whole and a ring to turn it.
- **Easier shaping**: a dragged corner snaps to other parts' corners and edges and shows its edges' lengths and angles. With corners picked: *Level*, *Upright* and *Even* line them up.
- Fixes: ready-made levers and toggles no longer flop about; a tilting barrel held by its shape isn't reported as about to fall; the single-shot reload animation no longer tries to load a closed chamber.

## 0.10.5-alpha

Tripods stand on their own.

- **A tripod is now a thing in the world**, not something bolted to the gun. Take one from a weapon crate, the gun spawner or an attachment crate and carry it.
- **U sets it down** where you're facing; the legs unfold. **F at it puts the gun in your hands on it**: you get down behind it, it swivels 60 degrees either way, and the gun hardly sways or kicks. F (or U) gets you up again; U at a tripod picks it back up.
- **Heavy guns** (machine guns over 15 kg or 1.5 m) still only fire from a tripod, but now any tripod on the map will do.
- A gun sits on the tripod by its **Tripod mount point** if it has one, else under its balance point.
- **Level editor**: a new Tripod tool places them on your maps, the ready-made one or your own.
- Your own tripod designs from the attachment designer work the same way.

## 0.10.4-alpha

Attachments catch up with the gun editor.

- **Wiggle in the attachment designer**: a new Wiggle button lets you grab and move an attachment's moving parts (a folding bipod, a flip-up sight) to check they work, then put it back as drawn.
- **mm / in switch and reference pictures** now work while designing attachments too: trace a photo of the real optic or light.
- **Fitted attachments look right on the gun**: glowing parts (tritium dots, lit strips) glow and light the range at night, engravings show, and an ammo counter on an attachment shows the gun's rounds.
- Fitted on a gun, an attachment still moves as one piece with the part it's mounted on.

## 0.10.3-alpha

More finishes:

- **Finishes are grouped** into Metal, Wood, Polymer and Rubber tabs. The picker opens on the tab that suits what the part is made of. Your own pictures have their own tab.
- **13 new metal finishes:** polished, bead blasted, parkerized, Cerakote, lathe turned, fly-cut, jeweled (engine turned), knurled, Damascus, case hardened, hammered, sand cast and diamond plate.
- **8 new polymer finishes:** matte, sand texture, grip tape, checkered, hex pattern, carbon fibre, serrated and dimpled.
- **7 new rubber finishes:** soft rubber, ribbed (recoil pad), waffle, cobblestone, diamond grip, honeycomb and raised dots. Pebbled grain moved into Rubber.
- Like the wood grains, they all take the part's colour.

## 0.10.2-alpha

Muzzle loaders, percussion caps and paper cartridges:

- **Four kinds of barrel.** When you pick the Barrel tool, a strip beside it offers *Rifled*, *Smooth bore*, *Bored through* (a plain tube with a hole, no chamber) and *Musket* (loaded from the muzzle).
- **Any bore you like.** A musket barrel isn't tied to a round from a list. Pick a common calibre (.31 to .75) or type your own, then choose the powder, the projectile (round ball, Minié or conical bullet), patched or bare, and the ball's size. Soft lead lets a slightly oversized ball go down, but it's slower to ram. Too big won't start. A loose ball rattles and loses speed and accuracy. The panel shows how it fits and the speed and energy you'll get.
- **Percussion caps** in the standard sizes (#10, #11, #12, musket). The nipple takes one size; drag its dot to place it. Caps sometimes fail.
- **Loading by hand, step by step.** On the bench or the range, R loads it: powder, ball, ram, cap. Each step takes time, and you can watch the ramrod. B cocks the hammer. The bench's *Muzzle loading* card lets you do each step yourself.
- **Mistakes do what they would.** A ball with no powder under it just pops the cap. Two charges can burst the barrel. A ball not rammed home can bulge it. Powder poured on top of a ball does nothing until you pull the ball.
- **Paper cartridges** for breechloaders: a new round type that burns away and is fired by a cap.

## 0.10.1-alpha

Designer clean-up, part 1:

- **Press and drag.** Pressing on any part picks it and moves it in one go: no more clicking first, then dragging. Corners, spring ends, pins and slot points work the same way, and they no longer jump to the mouse when you grab them. Click a part again for the one behind it.
- **Size and place** at the top of a part's panel: where it is (X, Y, Z), how big it is (length, height, thickness) and how it's turned, all typed or dragged in one small block.
- **Corners and edges**: round the corners with one slider (only the picked corners if you've picked some), soften the edges, or bevel them.
- **A tidier panel.** The tab names fit. A part's ticks (Fixed, Bolt, Fire control, Ammo counter, Glows, Heat sink) sit in two columns. The finish is one row that opens the swatches, and *Paint it as it looks* / *Whole piece* moved into the material list. A welded part says how many parts it's welded to instead of listing them all.
- Long setting names get their own line instead of running into their boxes.
- The picked spring or pin has bigger dots, so they're easier to grab.

## 0.10.0-alpha (Alpha 10)

- **Sights.** Firing tab > *Sights*: a sight line from the rear sight to the front sight, with green dots to drag in the side view. It can sit off to the side of the gun, like a Bren's or a Chauchat's. Aiming puts your eye on it, in Pose and on the range, and the gun is sighted in so its bullets meet the line (100 m for two-handed guns, 25 m for one-handed, or a distance you set).
- **Animations made for you, all of them.** Pose > Animations has a *Made for you* list: working the action, reloading (empty or not), inspecting and clearing a jam, each made with one click, or *Make the missing ones*. Guns with a built-in magazine, or none at all, now get a reload too: the action is opened, rounds are pushed in by hand, and it's closed again.
- **They keep clear of you.** The made animations now check your arms, head and body as well as your hands: against the gun, and against its moving parts as they move (a slide coming back into your hand, a bolt into your face). Clashes are moved out of the way, and the note says if any are left.
- **Stripper clips load properly.** R on a clip-fed gun plays a reload of its own (open the action, a clip from your belt, strip the rounds in, throw the clip away, close), even if you haven't made one. You can see each round slide off the clip into the magazine.
- **Hold-open fixed.** Racking the action while it's held open now lets it go forward; you don't need K.
- **Wiggle** on the top bar: drag any part in the designer's room to see how it moves on its pins, slots and springs, without the bunker.
- **Ready-made mechanisms** in Parts: a toggle lock, a lever and a cam slot, ready to move and reshape.
- New animation steps to place yourself: *Load a round* and *Fill it up*.

## 0.9.40-alpha

- **Fixed: a magazine made in the Magazine tab didn't count.** *Make ... a magazine* left the magazine without a magazine well, so Firing said there was no magazine and the gun couldn't feed from it. New magazines now get a well straight away.
- **Guns already saved this way can be repaired in one click.** The Magazine and Firing tabs now say when a magazine has no well, with buttons to *Give it a magazine well* or *Make it built in*.
- A new magazine well now attaches to the part of the frame the magazine sits in, including a drawn magazine well welded to the frame.

## 0.9.39-alpha

- **Rotation is now absolute, at any angle.** A part's panel has one *Rotation* block with X, Y and Z angles. Type an angle, drag it, or step it by 15 or 90 degrees. *Back to 0, 0, 0* puts it straight. The old Tilt fields and their 85-degree limit are gone. A part leaned 90 degrees or more now has working physics.
- The rotation rings are labelled X, Y and Z.

## 0.9.38-alpha

- **The editor tells you what's wrong with a mechanism.** A part's *How it moves* section (and a joint's panel) now warns, in plain words, when a moving part has nothing holding it, two parts are pinned together twice, a pin and a slot fight, a pin sits outside its part, a slot doesn't start where its part is, the frame rides a moving part's slot, or moving parts are drawn into each other. Each warning has a button to pick the joint or part.
- **Pin it to...**: a new button in *How it moves* pins the part to any other part, moving ones too, for linkages like toggles and levers. The pin goes where the two overlap.
- **Hover a joint's dot** to see which parts it holds.

## 0.9.37-alpha

- **Pins hold as many parts as you like.** Click with the Pin tool and every part under the mouse goes on one pin. The pin's panel adds or removes parts. Deleting a part keeps the pin on the rest.
- **Tracks slide the right part.** The Track tool picks the part that can move, not the frame drawn over it. Before, a bolt under the frame could get a track that let it slide only a few millimetres. Older tracks set up that way get a warning and a button to fix them.
- **Round-over cuts are clean.** They used to leave jagged teeth and slivers along the rounded edge.

## 0.9.36-alpha

- **Smoother feeding:** a round no longer gets flung out of the action, spinning, when the next round pops up under it. That's what made rounds jump around on the bench.
- **Long feeds work:** a chamber a long way ahead of the magazine now feeds. The bolt lifts the round level with the chamber as it pushes it, and steers its nose in, even when it pushes with a step under the bolt rather than the bolt face. Measured on the bolt-action example with its chamber moved 20 to 60 mm further forward: it used to stick after the first shot, now every round feeds at 20, 30 and 60 mm. At 45 mm, 8 rounds in 12 still misfeed, but working the bolt clears them. *Feeding* on the Magazine tab set to None turns this help off.

## 0.9.35-alpha

- **Parts can slide across the gun:** in a part's *How it moves*, press *Slides across the gun* for things like a cross-bolt safety or a push-button. Set how far it goes toward you and away from you, and an optional spring to push it back. It really stops other parts while it's in their way, and stops against the parts beside it.
- **Move things sideways on the test bench:** while you hold a round, a magazine or a part that slides across, hold Shift and drag, or turn the mouse wheel, to move it across the gun. Rounds and magazines bump into the gun instead of passing through it. A magazine held off to one side won't go into the magazine well.

## 0.9.34-alpha

- **Pins look the part:** pins are now as long as the parts they hold, instead of sticking out as odd bits. Each pin can be a plain rod, have flat or round heads, be a split roll pin, or be hidden. You can set its length and colour.
- **Springs get their own guide rod:** tick *Has a guide rod* in a spring's settings. You don't need to draw a part for it. Pick which end it's fixed to, its thickness, length and colour. It really works: a long spring on a rod that fills it doesn't bow out and keeps pushing at full strength, while a short rod only helps a little.
- **Spring colour:** any colour you like.
- **Picking springs and pins inside a gun:** click right on a spring or pin to pick it, even through the parts around it. Hold Alt to pick the part instead. While a spring or pin is picked, the whole gun turns see-through so you can see what you're doing.

## 0.9.33-alpha

- **Split side edges:** the edges across a part's thickness (at each corner) can now be split, just like the edges along it. Turn the view a little and click a side edge's blue diamond, or pick corners and press *Split side edge* in the Shape settings. *Split all side edges* puts a ring of corners round the middle of the thickness. The part becomes a 3D mesh with the new corners picked: drag them out to bevel or point that side, in for a waist.
- **Split any edge of a 3D mesh:** in 3D vertices, every edge has a small diamond in its middle. Click it to add a corner there, and drag straight away to pull it.

## 0.9.32-alpha

- **Moving parts doesn't grab faces any more:** Move only moves. Dragging a part moves the whole piece, wherever you grab it. Reshaping by faces is Push/pull's job.
- **Move comes first:** it's at the top of the left toolbar and the tool you start with. Drawing a new block, circle or outline drops you back into Move.
- **Finishes you can see:** the finishes are big swatches in the part's own colour, each with its name under it. The one in use is ringed in orange. Rust and grime has its own heading under them.
- **How it moves is at the top** of a part's settings, above the list of parts it's welded to.

## 0.9.31-alpha

- **Guns full of holes open fast:** the game now saves each part's finished shape with its holes cut, and reads it back the next time instead of cutting every hole again. A test pistol with 40 holes in each part took 12.6 seconds to open; it now opens in under 4 (most of that is drawing, not loading).
- **No more waiting the first time either:** a gun whose shapes aren't saved yet opens straight away and its holes appear a moment later, all parts cut at once in the background.

## 0.9.30-alpha

- **Rust and grime:** a slider on every part (by Material), from clean to the worst. Steel gets rust blotches, pits and scratches down to bare metal; copper, brass and bronze darken and go green; aluminum goes dull and chalky; wood and plastics get scratched, pitted and cracked. *Whole gun* wears every part alike, *Clean the gun* takes it all off.
- **Rust is real:** rusty steel parts grip harder as they slide. A fully rusted bolt-action rifle jammed 4 times in 20 rounds against 2 when clean; the pistols shrugged it off.
- **New materials:** copper, bronze and gunmetal.
- **New finishes:** nine wood grains (straight, wavy, cathedral, burl, quartersawn, curly, flame, knotty, fine), brushed metal, stippling and a pebbled leather grain. They take the part's colour, so any wood or metal tone works. Pick them under *Finish*, now right under Material.

## 0.9.29-alpha

- **Spent cases no longer stick to the gun** on the range: every case that leaves the gun now drops into the world, even one that stopped on part of the gun or flew out at an odd angle.

## 0.9.28-alpha

- **The game is now called PolyGun.** Your designs, maps, careers and settings stay exactly where they were.
- **Ammo counters, many more options:** which face they're on (sides, top, bottom, back, front), turned, nudged, digit count and size, a label (AMMO, CELL...), a backing panel, a low-ammo colour that can flash, and new displays: percent, a bar, a battery gauge with cells, or the gun's heat.
- **Glowing parts:** tick *Glows* on any part for tritium sights or glowing bits. Pick the colour and how much light it gives; it lights up your hands and the room in the dark. Works on regular guns.
- **Bigger muzzle flash:** a brighter flame and glow that lights up the range for a moment, more for bigger cartridges.
- **Careers keep to their kind:** the Neon career only takes energy weapons, the Gunsmith career only real guns.
- **Metric sizes in cm, dm or m:** click the mm button again to choose millimetres, centimetres, decimetres, metres, or by size (small things in mm, bigger in cm, long ones in m). Any box takes any unit: 4.5 cm, 2 dm, 0.3 m.
- **Tripods:** a new attachment job. A gun over 15 kg or 1.5 m long can't be fired from the shoulder: carry it, press U to set it down on its tripod (it unfolds), then aim and fire with very little kick. U packs it up again.

## 0.9.27-alpha

- **Heat glows from the muzzle**: a hot barrel now glows from the muzzle back. At first only the tip is dull red; as it gets hotter the glow turns orange and then yellow-white, and creeps back toward the chamber. It gives off its own light, so it shows in the dark too. Energy weapons glow from their muzzle the same way.

## 0.9.26-alpha

- **Parts welded to a barrel share its heat**: anything welded to the barrel (fins, a shroud, a heavy block) warms up with it, soaks up heat and sheds it. Tick *Heat sink* on welded fins to shed three times as much. Small parts welded to a light pistol barrel used to make no difference; now every part counts.
- **They glow with it too**: from about 420 °C the barrel and everything welded to it glow dull red, then orange.

## 0.9.25-alpha

- **Size labels switch**: a new ruler button on the designer's top bar hides or shows the Length, Height, Thick and Across labels beside a selected part, for when they get in the way of the arrows or a face. They're still there when you switch them back on, and the game remembers your choice.
- **Cutting holes is much faster**: a new hole is cut into the part straight away, about 1 to 10 ms, without the part's other holes vanishing and being worked out again. The game also no longer freezes when you change a part while it's still finishing an earlier cut.
- Fixed: after you resized or moved a part, its old edge lines could stay drawn where it used to be.

## 0.9.24-alpha

- **Heat**: every weapon now heats up as you fire it.
  - **Energy weapons**: heat is the main thing to fight. Every shot warms the gun, and a gauge shows how hot it is.
    - At 100% the safety cut-out stops it until it has cooled.
    - Switch the cut-out off and it keeps firing, misfires more and more, and finally melts and breaks.
    - Plasma runs hottest and melts first. Laser bolts run coolest.
  - **What you build sets how much heat it takes**:
    - Heavier parts soak up more heat.
    - Parts that carry heat well shed it faster.
    - Any part can be ticked as a **heat sink** (cooling fins), which sheds three times as much.
    - The emitter's material sets the melting point.
    - The Energy tab shows heat per shot, how fast it cools, and how many shots it takes to overheat.
  - **Guns**: barrels warm with every shot and cool slowly.
    - Over 350 °C shots wander.
    - Over 500 °C rounds start to misfire.
    - Over 750 °C the barrel is ruined, and shots go wide and slow.
    - A hot barrel glows. Heat sinks help guns too.
- **Space-age materials** for energy weapons: titanium, ceramic composite, graphene, tungsten, phase-change heat sinks, superconducting coils and carbon fibre. Each handles heat its own way.
- **Railguns**: a new energy weapon that throws a real slug far faster than any bullet.
  - Longer rails and more magnet coils make it faster.
  - Superconducting coils waste almost nothing until the gun is past half heat.
  - Hungry for power and very hot. New > A new railgun.
- **Make an energy weapon from any gun**: one button turns a copy of your gun into a blaster, for Star Wars-style builds.
  - It keeps every part and shoots along the gun's own bore.
  - Its magazine becomes the battery.
  - Your gun stays as it was.
- Fixed: energy weapons no longer show a cartridge at the breech.
- Fixed: parts welded to a battery now come out with it when you change it.

## 0.9.23-alpha

- **The Neon career has its own world now**, darker and grimier than the gunsmith's:
  - A new starting shop: a cramped unit on a wet back alley between tall blocks, with stained concrete and steel inside, pipes and cable trays overhead, graffiti, and a roller shutter.
  - Outside, neon is everywhere: your pink ARMS sign, a noodle bar, a pawn shop, a clinic, a giant ad screen, strings of lights across the alley.
  - Also on the street: dumpsters, steam, fire escapes, a dead streetlight, a burnt-out car. And it rains.
  - New customers from the city: street names, dyed hair, dark gear, visors and tinted lenses.
  - The screens turn magenta and cyan on near-black violet, and your ranks are the city's own, from "Back-alley nobody" up.
- **Level editor**: a new *neon* surface that glows in its own colour, for signs, screens and lit windows.
- **Energy weapon sounds, made again from scratch**:
  - Laser bolts have a sharp crack and a falling zap with an echo; scatter guns sound rougher.
  - Plasma has a deep thump under a bubbling crackle, and the beam hums and powers down when you let go.
  - Changing the battery clicks it out and charges the new one up to a ping.
  - The empty-gun beep is now a soft click and a quiet two-note blip instead of a harsh buzz.

## 0.9.22-alpha

- **A second career: Neon.** When you start a new career, pick *Gunsmith* or *Neon: energy weapons*. The neon shop opens at night in a neon-lit city and sells the energy weapons from the energy weapon designer.
  - Energy weapons are rated in **watts** (from their damage and rate of fire: a stock plasma rifle is about 40 W). They never jam, so rating one is instant.
  - **No paperwork**: customers walk in and ask for what they want ("a bolt pistol for the night shift", "something that'll stop a combat drone"), by kind and wattage. Sell power cells and accessories, and take in old blasters to recalibrate.
  - No contracts yet. Money, reputation, taxes, staff, properties and the machines work as in the gunsmith career.
  - Some nights, **a tall stranger** in a black leather jacket and dark glasses is waiting at your counter. He wants a plasma rifle in the 40-watt range, and nothing else will do. He keeps coming back until he gets one.

## 0.9.21-alpha

- **Energy weapons**, for fun: New > A new energy weapon. Sci-fi, so none of a real gun's needs: no cartridge, breech, feeding or fire control. Shape it however you like; the Energy tab sets how it shoots.
  - Four kinds: **Plasma** (slow, glowing balls that hit hard), **Laser bolts** (fast streaks), **Laser beam** (a steady beam that burns whatever it's on for as long as you hold the trigger) and **Scatter** (a spread of bolts at once).
  - You set the shots per battery, rate of fire, full auto, damage, speed, spread and colour.
  - **Power**: a battery that plugs into its socket (pick the part; R slides it out and a fresh one in, and you carry as many as you like), or a power source inside it that recharges by itself when you stop firing.
  - They fire on the test bench and on the range, light up what's around them, and hurt NPCs. Saved in their own Energy weapons folder; not part of career mode.
- **Ammo counter displays** on any gun: tick *Ammo counter display* on a part and it shows the rounds left (an energy weapon's shots left) in glowing digits on its sides. Red when an energy weapon is running low.

## 0.9.20-alpha

- **New gun displays for your shop** (Workstation tool in build mode):
  - Tall rifle rack: six long guns standing in a slotted foot.
  - Short rifle rack: four.
  - Glass gun cabinet: three, lit inside behind glass doors.
  - Showpiece stand: a round plinth under a spotlight that slowly turns the one gun you're proudest of. Customers notice it most and ask for it twice as often.
- Racks and cabinets have a place for each gun: pick one per place in the display's panel, or fill them all at once. Handguns hang muzzle down on pegs.
- More kinds of display raise your store's rating, and every gun on show counts.
- Guns in the glass display case now show through the glass.

## 0.9.19-alpha

- **Make your guns yourself**: a copy on your workbench is now made in steps worked out from its parts: milling, turning (round parts and barrels), plastic parts, welding, bending thin parts and heat treating. Walk up to the machine in your shop and press F to do a step by hand, in real time: much faster than waiting for the day's hours, and free.
  - Mill: run the cutter round the part's outline. Lathe: cut the spinning bar down to the drawing. Welding table: run the bead along the seam at an even speed. Brake press: bend to the angle, allowing for springback. Furnace: hold it in the band to soak, then quench.
  - How well you do it is the copy's quality: good work comes out clean, rough work may leave a flaw, botched work is scrapped (you lose that bit of material and do it again).
- New workstations to place: welding table, brake press, heat-treating furnace.
- **Machines** (Computer > Supplies > Machines): a CNC mill, an automatic lathe, a 3D printer and a welding robot. Buy one, place it in a workshop, and it does its step for several copies every night. They cost power and upkeep each day.
- Your workbench list shows each copy's steps: which are done and where to do the rest.

## 0.9.18-alpha

- **Side magazines for any magazine**: build a magazine below the gun as usual (fitted, curved, drawn by hand, with your own round path), then set it to stick out of the left or right side, like a Sten's or a Sterling's. On the bench it swings out across the gun about its top round and feeds from the side; released, it slides out sideways.
- Magazine tab: *Sticks out* (Where it's drawn / Left side / Right side) on any box magazine; a fitted one's *Position* Left/Right now keeps its curve, length and width.
- In the designer the magazine stays where you drew it so you can shape it, with a see-through copy showing where it goes.

## 0.9.17-alpha

- The studio logo and title picture at start-up no longer zoom in: they just fade in and out.

## 0.9.16-alpha

- **New graphics engine**: the game now draws with Vulkan, DirectX 12 or OpenGL instead of the old OpenGL-only engine. Everything looks the same as before; this is the groundwork for better looks and speed in the next updates.
- Settings > Display > *Graphics* picks which one to use. *Automatic* tries Vulkan first. If the game looks wrong or won't start on your computer, pick another one there and restart.
- Edges of parts no longer flicker into dashes where they meet a surface.

## 0.9.15-alpha

- **Shading in corners**: corners, crevices and the places where parts meet now darken softly, the way real light can't reach into them. Your gun's parts look like they sit together instead of floating, and rooms and the range look solid. On the bench, in the designer, on the range and walking round your shop.
- **Shadows in the designer**: the gun now shades itself and casts onto the workbench while you build, not just on the test bench.
- Settings > Display > *Shading in corners* turns it off on a slow computer.

## 0.9.14-alpha

- **New lighting**: surfaces are now lit like real materials. Steel, aluminium and brass shine and pick up the room round them; wood, polymer and rubber stay matte. Set a part's *Material* to change how it looks.
- **Better exposure**: bright light and deep shade both keep their detail instead of washing out or going muddy.
- **Shadows on the test bench**: your gun shades itself and casts onto the table and vise.
- **Flat colours**: walls, floors, ground and the rest are plain colours now, for the game's simple look. Pictures you load yourself stay as they are.

## 0.9.13-alpha

- **The bench can't grind to a halt any more**: when the physics can't keep up, the gun runs in slow motion instead of freezing the game.
- **It clears the jam itself**: if it stays overloaded, loose rounds and cases lying about are cleared away first; if two of your parts are pressed into each other and eating all the time, they stop colliding and a message names them so you can fix the overlap.
- **Parts flung off into space** by a physics blow-up are put back where you drew them (loose rounds are taken away).

## 0.9.12-alpha

- **Mark where the bolt is caught open**: with *Bolt hold-open* on, a blue dot on the bore shows where the catch holds the bolt; drag it anywhere along the bolt's travel (an open bolt's sear has an orange one). The panel warns if it's past the end of the bolt's track.
- **Stripper clips load for real**: set the magazine's *Loaded with* to stripper clips (Magazine tab) and R opens the action, strips a clip in and closes it on the top round, on the bench and the range. *Make it for me* in Animations now makes a clip reload: the bolt held back, a clip from the belt, thumbed in, thrown away.
- **Feeding is much easier**: rounds are steered into the chamber and stop bouncing about, as if the feed ramp were always just right. Set it in the Magazine tab under *Feeding* (Full, Some, or None for only what you drew).
- **Fixed**: the picked finger no longer turns the hand orange.

## 0.9.11-alpha

- **The starter guns are gone**: no example guns in Open, the test bench and range pickers, the range's gun spawner, the practice range's table or the download. The game starts on a blank frame. Copies of the two sample guns an earlier download put in your Blueprints are removed, unless you changed and saved them.
- **Action kits are gone** from the Parts menu.
- **Tutorials start on a blank frame**; steps that pointed at an example's parts were rewritten or dropped, and the tube-magazine lesson is gone.

## 0.9.10-alpha

- **The test bunker is a closed room**: four walls, floor and ceiling, and the camera stays inside it however far you zoom out.
- **No more flickering** on the bunker's walls, hazard stripes and notice board.
- **A proper firing port**: a bolted steel plate with a round mouth, and a lined tube running back into the dark past baffle rings to the bullet trap.
- **The vise always holds the gun**, even when no clear spot under the frame is found (the gun sat on the table without one).
- **Fix: stray circles and lines inside cuts** (on a cut's flat floor) are gone; only real edges are outlined.

## 0.9.9-alpha

- **Points keep straight**: dragging a track's end, a pin, a spring's end, the breech face or the muzzle now obeys X and Y (one axis only), like parts do, and Shift keeps it in a straight line from where it started (level, upright or 45 degrees).
- **Move arrows on points**: click a point once and arrows appear on it; drag one to move it exactly along or up (Ctrl or the snap steps by the grid).
- **Tracks to the millimetre**: a track's panel can make it level, line it up with the bore, set its length exactly, and type each point's position.

## 0.9.8-alpha

- **The test bench is a test-firing bunker**: a concrete room with the gun clamped in a vise on a steel table, firing into a tube through the wall. The vise grips somewhere a magazine or trigger isn't in the way. The studded floor and the old gun holder are gone; the designer has its workbench (without the gun stand).
- **A Bolt tab** with everything about the bolt in one place:
  - **How it opens**: a turning bolt, a straight pull with a turning head (Steyr-Mannlicher, Schmidt-Rubin), a straight pull with a tilting bolt (Lee Navy), or no lock.
  - **How far it turns**: any amount, with quick 45/60/70/90 degree buttons.
  - **Locking lugs**: how many, length, height, width, at the head or the back, and colour. Wide lugs need a longer turn, and lugs wider than the turn never let it open. Lugs too small for the cartridge shear on the shot, and the bolt blows back.
  - **The handle**: length, straight / bent down / swept back / butter knife, a ball / pear / flat knob, its size, where it sits, how far it hangs, and its colour.
- **Two new examples**: straight-pull rifles with a turning head and with a tilting bolt (15 of 15 rounds each in the reliability test).
- **Rotating barrels and other parts that turn on a cam**: in *How it moves*, a part can *Turn on the bore*, be *Turned by a cam* as it slides (choose where it starts and stops turning, and how far), and *Lock to* another part until it has turned. A new example, a rotating-barrel pistol in the style of the Steyr-Hahn: barrel and slide recoil locked together until the frame's cam turns the barrel free (15 of 15 rounds).
- **Round-over cut**: a new cut shape, the space between a square's corner and the circle through it. Put it on an edge to round the edge over.
- **Round parts' thickness can be typed** (tubes, rods, barrels): it scales the part across, bore and cuts included.
- **Fix: cut parts' black outlines** follow the cut shape instead of floating where the uncut box's edges used to be.

## 0.9.7-alpha

- **Fix: turning bolts lock.** A bolt turned shut can no longer be pulled back or blown back by a shot when nothing was drawn to lock it. It has to be turned most of the way up first, and can only be turned shut once it's home. Lugs you draw yourself still lock it by their shape, as before.
- **Arms hang beside the body** instead of reaching in through the hips.
- **People walk properly**: heel strike, the knee folding through the swing, a push off the toes, the hips turning, and free arms swinging against the legs. Someone holding a gun keeps their hands on it; only their legs walk.

## 0.9.6-alpha

- **Glasses styles**: round sunglasses, aviators, square frames with clear lenses, wrap-round shooting glasses and safety glasses with side shields. Pick the lens tint too: clear, dark, yellow, amber, green or blue.
- **Workwear and hunting clothes**: a blaze-orange hunting jacket (pocket flaps, dark collar and cuffs), a hi-vis jacket with reflective bands and braces, a camo jacket, and one-piece coveralls with knee pads.
- **Pants**: camo and cargo (pockets on the thighs).
- **Footwear**: shoes, work boots, or green wellies up to under the knee.
- **Hats**: a cap or a knitted beanie.
- **Shop customers** now include hunters, people in hi-vis and coveralls, and a mix of glasses.

## 0.9.5-alpha

- **Ears**: a rounder outline instead of a teardrop, with the inner ridge, the bowl, the flap at the front and a rounded lobe; the crease down the middle is gone.
- **Eyes** sit in the face instead of bulging out.
- **Lips**: crisp edges, a bow to the upper lip, a fuller lower lip and a line where they meet, instead of a smudge.
- **Nose**: a gentler underside and smaller nostrils, so it no longer shades like a moustache.
- **Glasses** sit in front of the eyes with the bridge resting on the nose (they floated out in front of its tip).

## 0.9.4-alpha

- **Real ears**: a rolled rim, a hollow bowl and a lobe, standing out a little from the head, at the height between the brows and the nose. They were flat pills.
- **Glasses that fit**: the lenses sit round the eyes, in front of the brow and nose; the arms run along the side of the head, clear of the skin and hair, and hook over the tops of the ears. They used to go straight into the ears.

## 0.9.3-alpha

- **Better faces** for your character, customers and staff: a real forehead (the hairline sat almost on the eyebrows), bigger eyes with a white, an iris and a pupil, set closer together and less sunken, a softer nose, a fuller chin and mouth, and a wider jaw.
- The face's paint (eyebrows, lips, lash lines) now sits where it belongs: it was stretched sideways, so lips and lash lines landed off their shapes. It's twice as sharp too.

## 0.9.2-alpha

The building rework, part 2: easier to get right.

- **Snapping**: a face you push clicks into line with nearby parts' corners and faces, and a dashed line shows what it lined up with. Moving a part snaps its edges and middle to nearby parts'. Hold Alt for free movement.
- **Exact moves and turns**: while moving a part, type a number and press Enter to move it exactly that far (or type it just after the move). On the Rotate rings, type the angle.
- **A shorter part panel**: the everyday settings first. *Every setting* at the bottom shows the rest.
- **How it moves**: a new section on every part. One click makes it part of the frame, slide in a slot, turn on a pin, or spring back home, joined to the part around it. It also lists what it's joined to, each with a button to select or remove.
- **Trace a part**: in Reference pictures, *Trace a part over it* looks flat at the side and picks Outline, so you can click round a part on the photo and get it at real size.
- **More starter shapes**: Block has Plain, Rounded, Wedge and Slotted; Circle has Lengthwise, Tube and Across.
- **History**: a clock button beside undo/redo lists every step in words ("Pushed Slide 4.0 mm", "Moved Trigger 12.5 mm"). Click one to go back to it.
- **Hover help**: rest the mouse a moment and a line tells you what a click or a drag will do there. Turn it off in Settings > Interface.

## 0.9.1-alpha

- **Circles go lengthwise too**: the Circle tool has a choice beside the tools. Lengthwise: drag out its side view and it's round along its longer side (rods, pins, tubes). Across: a round plate, as before.
- **Round parts push and pull like the rest**: drag either end to make it longer or shorter, drag its round side to make it thicker or thinner (it stays on its middle line). Type a number for an exact size. A round plate's edge grows or shrinks all round.
- Size labels on round parts show Length and Across; typing Across keeps it on its middle line.
- The box at the bottom right is gone; a number you type shows by the cursor instead.

## 0.9.0-alpha

The building rework, part 1: push and pull.

- **Push/pull is the main tool** (top of the left rail, and where the designer starts). Press on any face of any part and drag: no more picking a face first. Ctrl-drag pulls out a new piece.
- **Exact numbers**: type a number while dragging, or just after, and press Enter. The box at the bottom right shows the last push. Inches work too (4.5 in, 4 1/2").
- **Size labels**: the selected part shows its length, height and thickness beside it. Click one and type the real size.
- **A shorter tool rail**: Push/pull, Move, then Block, Outline, Circle, Barrel, Holes, Measure and the joins. The rest (3D vertices, knife, mirror, engraving, rails, mounts) is under More.
- Drawing a block, circle or outline goes straight to Push/pull, ready to shape.

## 0.8.62-alpha

- **Reference pictures**: a new button on the designer's top bar (the picture icon) puts a photo or drawing of the real gun behind your work, one for the side view and one under the top view. Set its real size by clicking both ends of something you know and typing the length, level it by clicking two points along the bore, drag it into place, then trace over it. Fade it, flip it, or show it in front of the parts. Pictures are kept in your References folder and saved with the blueprint. You can also drop a picture on the window.

## 0.8.61-alpha

- **Fixed: the line across the bore.** A round part with smooth shading off still drew its flat side-on outline through its middle, which showed as a straight line across the barrel's end and bore when seen from the front. Round parts now only outline their real edges (the rims at each end and any shoulders).

## 0.8.60-alpha

- **Fixed: lines all over barrels.** Barrels (and any round part or round hole) no longer show stripes down their sides or hatching inside the bore. Edge lines are only drawn at real corners now, not between the small flat strips a round surface is made of, which got lines when smooth shading was set to a low angle.
- **Better-looking rifling.** The grooves are now narrow strips spiralling down the bore in a slightly darker shade of the barrel, instead of thin dark lines. Looking down the muzzle you see the twist.

## 0.8.59-alpha

- **Fixed: the ugly wrist.** The hand no longer ends in a round knob stuck on the forearm. The wrist now bends to follow the arm, a little wider than the forearm's end so there's no step, and blends into it.

## 0.8.58-alpha

- **Hands are one smooth shape.** No more chains of cylinders: the palm, thumb and fingers are a single skin that blends where the fingers meet the palm, with tapered, rounded fingertips. Used everywhere hands show: posing, animations and first person on the range. The finger you've picked is tinted.
- **Easier finger posing.** Every joint now has its own dot. Drag a blue knuckle dot to bend the finger up to that joint only (the rest stays as it was), or roll the mouse wheel over any finger dot to bend that joint (Shift + wheel spreads the finger). Finger dots drag straight away, no need to click them first. In Fingers mode, the picked finger has a slider for each joint, and the thumb one more for swinging across the palm.

## 0.8.57-alpha

- **Faster physics for detailed guns.** Parts shaped freely in 3D with straight sides are no longer split into many identical slices for the physics, and cut parts are checked faster. A detailed pistol with a 3D-shaped frame, grip and bolt and 50 cuts on its slide went from 25 ms to 13 ms of physics a frame, so the frame rate roughly doubles on the test bench and range.
- The performance overlay (F3) now counts each part's real physics slices in its "heaviest parts" list.

## 0.8.56-alpha

- **Magazine tab** (next to Layers and Firing): every setting for the gun's magazines in one place. With several magazines, pick one at the top. A gun with no magazine says it's loaded by hand, and can turn the selected part into one. The part's own panel just points here now.
- **Magazines get their own layer**: a gun's magazines go into a *Magazine* layer, so you can hide them, lock them or see through them while you work on the rest.
- **No magazine = loaded by hand, and it always works.** The test loads each round straight into the open chamber, so any gun with no magazine fires every shot (a self-loader without its magazine used to fire once and give up: now 8 of 8 for the tilting, gas, long-recoil and blowback pistols). On the bench, R loads a gun with no magazine (working the action first if a case is in it).
- **Fixed: streaky smooth shading.** Thin slivers of faces no longer drag the shading sideways, and surfaces that were already smooth (round parts) keep their own shading.

## 0.8.55-alpha

- **Fixed: scratchy lines round cuts.** Since 0.8.54 a cut part (serrations, holes) drew hairy lines under each cut and stray lines across flat faces. Edge lines now only follow real corners, and a part that's only cut keeps its plain outline.

## 0.8.54-alpha

- **Smooth shading** (Part section): lights a part as a smooth surface where its faces meet at a gentle angle, so curves, rounded edges and 3D-shaped parts look round instead of faceted; corners sharper than the angle you set stay crisp. *Whole piece* and *Every part* buttons. Looks only.
- **Fixed: a ghost outline round rounded or 3D-shaped parts.** The edge lines followed the flat shape the part started from; now they follow the part as it really is (rounded, sculpted, leaned, cut or hollow).
- **Several versions of an animation**: under *Animation* in Pose, *Version* shows 1, 2, 3... with *+ New* (an empty one), *+ Copy* (start from this one) and *Delete*. Make a few reloads (or inspects, or ways of working the action) and the game picks one at random each time, on the bench and on the range. Versions with no keys are left out; *Play on the gun* plays the one you're editing. *Make it for me* works on any version.

## 0.8.53-alpha

- **A new practice range.** Same lanes, targets and pickups, built properly:
  - a block-walled shed with painted bands, acoustic panels, a rules board, a bench, lane boards over each bench, rubber-matted benches and padded dividers, a yellow firing line;
  - timber target stands on block bases, motor boxes and earth banks for the moving targets, steel plates on stands;
  - grass-topped berms, a railway-tie backstop, overhead safety baffles, distance boards, floodlight towers, a range flag;
  - trees all round, a parking lot with an office and trucks, and the ground runs to the edges (you can't walk off the world).
- **Faster collision on detailed maps**: people and enemies only check the blocks near them (64 enemies on the new range: 17 ms a frame down to 1.3).
- **Day or night, your choice**: the practice range no longer runs its clock. Pick *Light: Day / Night* when you choose the range (other maps: as they have it, or day, or night), or switch with *Make it night / Make it day* in the pause menu.

## 0.8.52-alpha

- **Make it for me** (animation panel): Work the action, Reload, Reload (empty), Clear a jam and Inspect worked out from your gun. The hand comes in lifted clear of the gun with its fingers open, takes hold with its fingers curled round the part until they touch it, and leaves the same way; where it would pass through the gun it's lifted off the side. Then it's played through the physics to check it works (the action opens as far as it should and comes home, a fresh magazine goes in), trying a longer, slower pull if not. Every key can be changed afterwards; undo brings yours back.
- **Choose what a hand holds**: a gripping key now has *Firing / Support hand holds*, a list of the gun's moving parts (slide, bolt, handle, magazine, lever...). The rest of that grip follows. A hand dropped on a fixed part still takes the slide or bolt under it.

## 0.8.51-alpha

- **Rings and arrows switch on and off right in the editors**, not in Settings: the designer's top bar (next to Move, Rotate, Scale), the character maker's and NPC editor's top bar (Rings, Arrows), the Level editor's tool bar (next to Corners), and the Pose view's own strip.

## 0.8.50-alpha

Animations that rack the slide, move arrows everywhere, easier fingers.

- **Fixed: your own animations didn't move the gun on a paused test bench.** B (work the action), R (reload) and control keys played your animation's hands while the gun stayed frozen, so a slide never racked. They now run the bench, like the built-in ones. Also, a hand gripping over the slide or bolt takes hold of it even if it was dropped "on" the frame or a barrel underneath.
- **Move arrows (Sprocket-style)**: a picked point gets red, green and blue arrows; drag one to slide it that way only (Ctrl or the snap steps). In Pose and animations: fingertips, hands on or off the gun, the gun itself. In the designer: picked corners (Select tool; the blue one moves depth-shaped corners in depth) and 3D vertices. In the character maker and NPC editor: a picked bone end. In the Level editor's Corners mode: the corner you clicked last.
- **Pose and animations: switches over the view** for the rotation rings and the move arrows, so they stop crowding a hand. Also in Settings > Controls > Editors.
- **Fingers mode** (the same switches): only the fingertips to grab (bigger, dragged straight away), a Grip slider for the whole hand, and each finger's Curl and Spread as sliders, with the hand presets and Zoom in.
- **Garage**: the fridge no longer stands in front of the door into the house (it's by the shelving now).

## 0.8.49-alpha

A new home garage street, and a much better Level editor.

- **New careers start on a proper street**: your brick house and garage among five neighbours' houses (windows with glass, porches with lights, chimneys, gutters), a road with curbs and lines, street lights, trees, hedges, fences and parked cars. The garage is fitted out: an open roll-up door, a window, shelving, a pegboard, a water heater, lights. (An existing career keeps its garage; File > the empty workshop brings in the new one.)
- **Level editor camera**: much faster and smoother. Right mouse + WASD flies (Q/E down and up, Shift 4x, Ctrl slow, the wheel sets the speed, also a speed slider on the top bar); the middle mouse orbits round what you're looking at, Shift+middle pans, the wheel zooms toward the mouse.
- **Move arrows**: drag the red, green or blue arrow on the selection to slide it along that axis (snaps to the grid).
- **Box select**: drag on empty space to pick every block inside.
- **Corners** (next to Rotate): drag a block's corners to reshape it into any (convex) shape.
- **New shapes**: pyramids, cones and balls.
- **Everything in the map**: a list (Edit tab) to find, pick, hide and show blocks and things; Hide selected / Show all.
- **Invisible walls**: the "invisible" texture makes a block you can't walk through but can't see in play (bullets and eyes go through it).
- **Developer tools** (Settings > Files): make a map the built-in one for a career property or the practice range (with its build area, storefront and locked walls), and make your settings what new players start with.

## 0.8.48-alpha

Linux catches up with Windows, block colours, and leaving the garage.

- **Linux**: the game now updates itself from inside, like on Windows: it checks when it starts, downloads and installs a new version, then restarts. **Check for updates** is on the main menu and in Settings. *Add a picture...* and choosing your files folder open your desktop's file box (zenity or kdialog), and a crash leaves a report in your Crashes folder. `gunsmith3d --update` works again.
- **Colour blocks in the Level editor**: in the Texture section, pick a colour (or a swatch) for the selected blocks, or one face (Ctrl+click it first). None goes back to the plain texture.
- Messages at the bottom of the screen (like "Saved") now go away after a few seconds everywhere; before, outside the designer they could stay up for good. The Level editor's status line clears after 8 seconds too.
- **Career**: your home garage is only where you start. Buy a strip-mall unit or a warehouse and you move out of it, straight into the new place.

## 0.8.47-alpha

Career: money from day one, and easier paperwork. Level editor: windows and rotation rings.

- **Customers who don't need a gun**: some come in for ammunition, accessories, or their own gun cleaned. Sell from your stock (order more on the computer, new **Supplies** tab), or take the gun in: it's cleaned at your bench at the end of the day and they pay then. New careers start with a little stock.
- **Paperwork help** (counter, or Settings > Interface > Accessibility): *Fill it in for me* types the check in and spells out anything wrong in plain words; *Do it for me* does the whole lot with one button.
- **Walk away from the counter without losing anything**: what you typed and the step you were on stay with each customer, even after saving.
- Cleaner shop screens: a strip of day, money, reputation and queue at the top; the counter's queue shows what each person wants; Today is a to-do list.
- **Glass** for the Level editor: a see-through block material for windows. You can't walk through it, but bullets and NPCs' eyes go through.
- **Rotate** in the Level editor (next to Select): rings round the selection, drag one to turn blocks about any axis (Ctrl: 15 degree steps), or a thing about up.

## 0.8.46-alpha

Stripper clips.

- A magazine loaded with stripper clips now has a **Rounds per clip** slider (up to the magazine's size). R tops up one clip's worth instead of one round at a time.
- The reload animator has three new key events: **Clip in hand** (a clip of rounds appears in the support hand), **Strip the rounds in** (they go into the magazine one by one until the next key, so push the thumb down over that time) and **Throw the clip away**. The clip and its rounds are drawn in the hand while you edit, on the bench and in first person.
- A clip only gives the magazine what fits: the rest stay on it.
- On the bench, R on a gun with a built-in magazine now loads it (it used to do nothing without a removable magazine).

## 0.8.45-alpha

3D vertices, easier and stronger.

- Press G with a part selected to shape it freely in 3D, or use the new "Shape it freely in 3D" button in its panel. Clicking a part with the tool converts it straight away.
- Shift-click to pick several faces, then E pushes them all out together: faces next to each other stay joined as one block.
- M joins the picked corners into one. J connects two corners across a face with a new edge, splitting it in two.

## 0.8.44-alpha

- A cleaner main menu: the small notes beside the menu items are gone.

## 0.8.43-alpha

Fixes.

- Parts can be clicked and picked from any angle in the designer: from above, the front, or anywhere in between, not only the side.
- Cutaway (C) only cuts away the near outer skin of the gun now: small parts inside on the near side, like an ejector, stay solid instead of turning see-through.
- Check for updates is back on the main menu.
- Layers are easier to work with:
  - The eye now cycles shown, faint (see-through and can't be picked: shape a receiver round the internals) and hidden.
  - The new "work on this layer only" button makes every other layer faint.
  - Each layer lists its parts, and a button on each row moves the selected part into that layer.
  - A strip in the corner of the view shows your layers without opening the tab.
  - Clicking a part in a locked or faint layer tells you why it didn't pick.
- The Faces, Carve and Measure tools no longer reach parts in hidden, locked or faint layers.

## 0.8.42-alpha

Better people.

- Customers, staff, NPCs and your own character have proper faces now: a jaw and chin, a real nose, eyes set under the brow with lids, lips, eyebrows and ears.
- Hair sits on the head instead of a helmet, and long hair hangs down the back.
- Bodies are smooth, with rounder shoulders, fuller arms and a proper neck.
- Modelled characters: put a .glb or .gltf with a skeleton in the new Models folder and pick it under 3D model in the character maker or the NPC editor. It follows the bones as they stand, walk and fall.
- Models in Models/Shop people walk into your career shop as customers and staff.

## 0.8.41-alpha

Bug fixes.

- Pasted parts and action kits now land in the layer you're working in, instead of wherever they were copied from.
- Pasting or adding a kit no longer gives a gun a second fire control group.
- Moving a part into a hidden or locked layer lets go of it, and the Outline list greys out those parts instead of letting you pick something you can't see.
- Quitting while a radio station search is running no longer hangs the game.
- If the game can't restart itself after updating, it tells you to start it again instead of sitting on "Restarting".

## 0.8.40-alpha

- **Layers in the gun designer.** A new Layers tab: put parts in layers (say Internals and Receiver), then hide or lock a whole layer while you work on another. Hidden parts aren't drawn and can't be clicked; locked parts show but can't be picked or changed, so you can shape a receiver round your internals without knocking them. New parts go into the layer you've picked (the orange one), "Selected part here" moves a part (and what's welded to it) into it, and each part's panel shows its layer. Layers are only for editing: the test bench and the range always use every part.
- **Updates are required.** The game always updates itself when it starts; while it's fetching a new version the main menu waits, then the game restarts into it. Offline, you can still play the version you have.

## 0.8.39-alpha

- **Fire control groups and selectors.** A gun now needs fire control to fire, not just a bolt. Either tick **Fire control group** on a part (the trigger, say: the trigger, sear and hammer or striker live there, nothing to draw), or draw them as real parts if you're brave. Its **Selector** has the positions you tick (Safe, Semi, Burst, Auto), and **J** turns it on the bench and the range (the range shows SAFE / SEMI / BURST / AUTO). A drawn selector lever can be a control pressed by Selector. Guns saved before this keep firing as they did; the examples have their trigger set up as one.
- **A new look.** The game's own icon, a title splash when it starts (Settings > Interface > Title splash turns it off), and a new main menu in the workshop: the logo, icons, orange highlights. Settings > Interface > Main menu background switches back to your gun turning in 3D. Orange is the game's accent colour everywhere now.
- The GitHub release page now says how to install on Windows and Linux.

## 0.8.38-alpha

- **Linux version.** Gunsmith3D now runs natively on Linux. Install it with one line in a terminal: `curl -fsSL https://github.com/LusciousLuchs/Project-Gunsmith-3D/releases/latest/download/install-linux.sh | bash`. It puts the game in your app menu and a `gunsmith3d` command, updates itself each time you start it, and `gunsmith3d --uninstall` removes it. Your designs and settings go in Documents/OAB Foundry/Gunsmith, as on Windows.
- The Windows installer is now always called `Gunsmith3D-Setup.exe` (no version in the name, so one link always gets the newest). Windows' Apps list shows which version you have.

## 0.8.37-alpha

- **An installer.** New players can download `Gunsmith3D-0.8.37-alpha-setup.exe` and run it: it installs for your Windows account (no administrator prompt), adds a Start menu entry, a desktop shortcut if you want one, and an entry in Settings > Apps to uninstall it. The game still updates itself afterwards, and Windows' Apps list shows the new version. Your designs, maps and settings (in Documents) are never touched by installing or uninstalling.
- The game has an icon now (the window, the taskbar, the Start menu).
- The zip is still there for anyone who prefers it.

## 0.8.36-alpha

- **Radios.** Place a radio on any map or in your shop (the new Radio tool) and it plays an internet radio station out of where it stands. It's louder up close, comes from the side it's on as you turn, sounds duller from behind and muffled through walls and shut doors. Walk up and press F to tune it: a few built-in stations, a search of thousands of public stations by name or genre, or paste any stream link. It shows the song playing. Volume and how far it carries are per radio; there's also a Radios volume in Settings > Sound.
- There's one playing on top of the shelf on the practice range.
- MP3 stations only for now (most stations have one); AAC/Ogg stations say so. Spotify and YouTube Music will come with the in-game browser, next.

## 0.8.35-alpha

- **Shop build mode only has shop tools.** Building your career shop no longer offers armour, ammo, NPCs, gun spawners, crates, targets or a player start. The Level editor no longer offers workstations (they only mean something in career mode).
- **Level editor quality of life:**
  - The block under the mouse is outlined before you click, so you know what you'll pick.
  - Placing things shows a marker where they'll land and which way they'll face.
  - Ctrl+C / Ctrl+V copy and paste blocks or a thing to where the mouse points; Ctrl+A selects every block.
  - Ctrl+D duplicates things too (lights, furniture, props...), not just blocks.
  - Shift+arrows nudge 4 grid steps; Alt+R turns 15 degrees instead of 90.
  - Dragging a thing stands it on whatever is under the mouse: tables, shelves, upstairs.
  - The shortcuts are listed in the panel when nothing is selected.
- Fixed: things placed by clicking a wall dropped to ground level even upstairs; they now stand on the floor below.
- Fixed: in your shop you can now paint the property's own walls (Ctrl+click a face). They still can't be moved, copied or deleted.

## 0.8.34-alpha

- **Turning round parts no longer breaks them.** Rotating a round part (a cylinder, a barrel) at an angle used to turn its outline but not the axis it's spun about, so it came out as an hourglass or worse. Its axis now turns with it (new Axis setting "Turned with the part", with an Axis angle). Mirroring and scaling keep it right too.
- **Customers queue.** People buying stuff now stand in a line behind the counter, each facing the one ahead, keep the doorway clear, and wait outside the door when the shop is full. They step round each other instead of walking through one another.
- **People cast shadows.** Customers, staff, NPCs on the range and you yourself cast a simple body shadow in the sun (no gun shadow).
- Fixed: walking round your shop showed only sky since the sun shadows came in.

## 0.8.33-alpha

- **Level editor units.** The toolbar has a units list: metres, centimetres, feet (with inches), inches or yards. Every length in the Level editor uses it: sizes, positions, the new-block height, wall thickness, door widths, light reach, moving targets, fog and texture shifts. The grid steps change with it (1/2 in to 4 ft, or 1 cm to 2 m), and your choice is remembered.

## 0.8.32-alpha

- **Sun shadows.** In sunlight, walls, roofs, furniture and things you can pick up now cast shadows on maps, in the Level editor (as played) and on the range. Shade under a roof is properly darker and the sun is stronger, so maps look crisper in daytime.
  - Shadows follow the time of day: long and low in the evening, and none at night (only the moon then).
  - They cover about 90 m around you, looking ahead.
  - Settings > Display > Sun shadows switches them off if a slow computer struggles.
  - Not yet: lamps cast no shadows (they still shine through walls), and people and guns don't throw shadows.

## 0.8.31-alpha

- **Day and night.** Maps can now have a time of day (Level editor, Map tab > Light > Time of day). The sun rises at 6, is high at noon and sets at 18. Dawn and dusk glow orange, and nights are dark blue, lit by a faint moon and your lamps.
  - Each map either stays at the hour you set (for a mood) or **runs**: time passes while you play, and you choose how many minutes a whole day takes. The time shows top right on the range.
  - The practice range now starts at 17:00 with the day running: the sun sets a couple of minutes in, then its lamps take over.
  - **Career:** your shop opens at 8:00 and the clock runs while you're there. When the business day is over it stops at midnight until you close up at the door.
  - Maps made before this look exactly as they did.
  - Not yet: shadows (lights still shine through walls). They're next.

## 0.8.30-alpha

- **Action kits fitted to other rounds.** In Parts > Action kits, each kit now opens a list: drop it in as it comes, or fitted to another round. A fitted kit is resized for that round (longer for a longer round, taller and wider for a fatter one), with its springs and magazine refitted.
  - Tested, 10 of 10 rounds with no jams: the blowback and belt-fed pistols on 9 mm and .45; the bolt action and single shot on 7.62x39 and 7.62x54R; the long-recoil gun on 5.56 and 7.62x39; the pump on 9 mm and .380; the revolver on 9 mm, .380 and .45; the gas pistol on 9 mm; the derringer on .38 Special.
  - Not working yet: the tilting-barrel pistol on other rounds, .38 Special in the self-loading pistols, the gas pistol on .45, and the derringer on smaller rounds. They go in, but they jam. Test a fitted kit on the bench before you rely on it.

## 0.8.29-alpha

- **Bolt checkbox.** Every part now has a *Bolt* box under *Fixed*. Tick it and the part becomes your gun's bolt (it closes the breech), and its bolt settings appear right there:
  - **Kind:** Fixed (a standing breech face that never moves), Closed bolt, or Open bolt.
  - **Rotates:** turns about the bore to lock, with how many **degrees** it turns and its handle length.
  - These are the same settings as before, gathered in one place.

## 0.8.28-alpha

- **Cheats** (Settings > Cheats). Not realistic, just fun, and they work everywhere: test bench, range, reliability tests and career.
  - **Auto feed:** whenever the action opens far enough, a round goes from the magazine into the chamber, however the magazine and feed path are built. A tilting-barrel pistol whose rounds sat nose down fired 1 of 10; with auto feed, 10 of 10.
  - **Brute force:** an action that didn't cycle after a shot, or that jammed, is worked straight away by an unseen strong hand. The gas pistol with its gas port taken away jammed every shot; with brute force, none. A bolt action or a pump works itself after each shot.
  - Anything tested with a cheat on says so: reliability reports, career ratings ("(cheats)"), and a line on the bench and the range.
- **Furniture** (Level editor). A new Furniture tool: shelf unit, wall shelf, display table, workbench, counter, gun rack and display cabinet. Click the floor (it faces you) or a wall (its back against it). It moves and turns as one piece and stays solid.
  - **Make your own:** select some blocks, then *Make furniture*. Props and guns standing on it come with it. Save it in your new Furniture folder to use in any map, or break it back into blocks to change it.
- **Things to pick up.** A new tool places crates, boxes, ammo cans, tin cans, bottles, paint buckets and bricks, or any gun (examples or your own), on shelves, tables or the floor. Select blocks and *Make a prop* to make your own.
  - **On the range:** F picks a thing up (your gun goes away while your hands are full). F puts it down; a click throws it. They fall, slide, stack and land on each other. Shots knock them about, you kick small ones as you walk, and big ones are in your way.
  - **Guns on furniture:** pick them up with F, like a dropped gun. Dropped guns now lie on the ground as themselves instead of as a case.
  - The practice range has a shelf of things, stacked crates and a table with two guns on it, by the back wall.
  - Not yet: things stay upright (they don't tip over), you can't stand on them, and picking up works on the range only.
- Fix: the Level editor's hint line showed nonsense for the newer tools.

## 0.8.27-alpha

- **Hollow parts.** Any part can now be a shell: tick *Hollow* in its panel and set the wall thickness. Pick two neighbouring corners to give that edge its own wall, or leave that side open (a slide's underside, the ends of a tube). *Side walls* sets the walls on the gun's left and right; 0 opens it right through. The physics treats the inside as real empty space: parts sit and slide inside it, and the part weighs only its walls. One setting instead of dozens of cuts, so it's quick for the physics too. (Not yet for round or leaned parts.)

## 0.8.26-alpha

- **Action kits.** Parts (top bar) now lists eleven ready-made working actions: straight blowback, tilting barrel, gas-operated, long recoil, turn bolt (magazine or single shot), pump (rifle or shotgun), double-action revolver, break-open and belt-fed. Pick one and its whole mechanism (breech, barrel, feeding, extraction, fire control and the frame they run in) drops into your gun at your breech face, and becomes your gun's action. Build your own shape round it. Every kit fires exactly as its example does (tested: 15 of 15 each, moved and renamed). On a brand-new gun the kit takes the starting bar's place, which would otherwise sit in its way. Undo takes it out.

## 0.8.25-alpha

- **Fix: some guns' cases stayed stuck to the gun.** Guns using simplified feeding (like the long-recoil example) threw their cases along with the gun instead of into the world. Now every gun's cases land on the floor.
- **Spent cases: calmer and longer-lasting.** A case now makes one small hop when it lands, then lies still for five minutes (it used to bounce around and vanish after two). No gun throws them more than a few metres any more: the tilting-barrel pistol was sending them nearly 8 m sideways.

## 0.8.24-alpha

- **Moving targets.** The practice range has two paper targets sliding across on rails (at 11 m and 20 m, one faster than the other). Your holes ride along with the paper and score rings like the others.
- **Paper targets in the Level editor.** A new Paper target tool (the bullseye): click a floor to stand one at chest height, or a wall to put it flat on the wall. Pick it to make it move side to side, and set how far and how fast.

## 0.8.23-alpha

- **Spent cases land in the world.** On the range, a fired case now leaves the gun with the speed and spin it was thrown at (plus your own movement), tumbles through the air, bounces off floors and walls and lies where it stops. They used to fly along with the gun and vanish. Up to 150 lie around at once, each for two minutes. Shotgun hulls keep their colour.

## 0.8.22-alpha

- **Guns no longer go through walls.** Walk up to a wall or a shut door and the gun slides back toward you, then tips its muzzle up out of the way, instead of poking through. You can't fire while it's tipped up. A long rifle feels it sooner than a pistol.

## 0.8.21-alpha

- **Holstering.** H puts the gun away (down and out of sight) and draws it again; clicking either mouse button draws it too. While it's away you can't fire, reload, work the action or inspect it. Switching guns now draws the new one up into your hands.

## 0.8.20-alpha

- **Your arms on the range.** You now see your own arms and hands holding the gun, exactly as you posed them on the test bench, and they follow your animations (reloads, working the action, inspecting). They use your character's skin and shirt colours if you've made one. Turn them off in Settings > Controls (Show your arms).
- **The support hand no longer blocks your sights.** On a slim fore-end the hand used to sit high, with its fingers standing up into your sight picture. It now slides down until its knuckles are level with the top edge, and the fingers wrap over it. The example rifles use this; in the poser it's *Knuckles at the top edge* under the support hand.

## 0.8.19-alpha

- **Point shooting.** Hold the middle mouse button on the range to bring the gun up under your eye without using the sights: it comes up about twice as fast as aiming, held a little low and canted in, with no crosshair. In between for accuracy, measured on the blowback pistol: from the hip shots now wander about 1.4 degrees, point shooting about 0.4, through the sights under 0.1. A keyboard key can be set for it in Settings > Controls.
- **Hip fire is less accurate now.** Before, a shot from the hip went exactly where the gun pointed. Now each shot wanders a couple of degrees, less when crouched or prone.

## 0.8.18-alpha

- **High ready and low ready.** The poser's three holds are now Aim, High ready (muzzle up, the gun in front of your chest) and Low ready (muzzle down; the old Lowered). The old Hip hold becomes the high ready, with a new starting pose.
- **Carry the gun at the ready on the range.** X goes to high ready, then low ready, then back. The gun takes the muzzle angle you posed. Aiming or pulling the trigger brings it back up first: you can't fire until it's level. Sprinting and crawling lower the gun to low ready by themselves.
- **Crouching and prone shooting.** Crouched (C) the gun sways about 30% less and kicks 15% less; prone (Z), 60% less sway and 30% less kick. The gun dips and swings back as you get down or up, and the corner of the screen says how you're standing and carrying.

## 0.8.17-alpha

- **Poser: move the gun to the side.** The orange dot over the head now follows the mouse whichever way you're looking. From the side it moves along and up the gun as before; turn the view to look from the front or from above and it moves across too, so the gun can sit off to one side of the shooter (a hip hold at the side, a pistol held out to the right). The arm turns red if a hand can no longer reach.

## 0.8.16-alpha

- **Counter paperwork looks like real paper.** The transfer form is now a printed Form 7140 from the AFRaC (Agency of Firearm Regulation and Control), filled in by hand in blue ink: boxed fields, black section bars, Yes and No tick boxes, and a signature. The ID is a proper plastic licence with a coloured band, the customer's photo and printed labels.
- **Customers hand you their papers.** When a customer reaches the counter they lay their form down, then their ID beside it, ready for you to check.

## 0.8.15-alpha

- **Fix: single-shot guns failed the reliability test.** A new gun starts on "Feeds from: Magazine", so a gun with no magazine was never loaded and the test gave up. The test now loads by hand any gun without a magazine, whatever that setting says, and refills a built-in counter when it runs dry.
- **Test it by hand:** a new button by *Run reliability test*. Shoot the gun on the bench yourself (load, fire, work the action, clear jams) and every shot, dry click and jam is counted. After the chosen number of rounds, or when you press *Done*, your shots stand as the test's result. Useful for actions the automatic test can't work, like a lever or a falling block.

## 0.8.14-alpha

- Tidied the notes.

## 0.8.13-alpha

- **Fix: the Knife and "Combine with another part" on a 3D mesh part.** They change a part's outline, which a mesh part ignores, so the result snapped back (a cut gave two whole copies). Now the result becomes an ordinary flat part with the new outline, and a message tells you.

## 0.8.12-alpha

- **Fix: customers stood inside each other at the counter.** In a small shop the queue ran into the wall, and everyone squeezed onto the same spot. Anyone pushed onto someone else's spot now steps aside.

## 0.8.11-alpha

- **Fix: guns loaded one round at a time couldn't be reloaded on the range** (the single-shot rifle, the derringer). R now opens the action, puts a round in each empty chamber, and closes it again.

## 0.8.10-alpha

- **Fix: the range's ammo counter ignored revolver cylinders.** It read 0 and "empty: R to reload" even with a full cylinder. It now shows the rounds in the cylinder, like "4 / 6".

## 0.8.9-alpha

- **Fix: the long-recoil example couldn't be reloaded.** After its first magazine you couldn't rack it again, on the bench or in the reliability test. Its bolt stays locked to the barrel until it's 55 mm back, so racking means pulling the barrel against its stiff spring, and the hand was capped at 150 N. A firm pull is now 250 N (the bench's hand-strength slider starts there). It now fires 30 of 30.

## 0.8.8-alpha

- **Revolver cylinders.** Tick *Revolving cylinder* under Firing > Feeding, set how many chambers it has (2 to 12), and draw the cylinder as a Round part. It turns one chamber at a time, about its own middle line, bringing the next round in line with the barrel.
  - **Turned by:** every trigger pull (double action), or a hammer or trigger you drew, once it has moved far enough.
  - The fired cases stay in their chambers until you reload.
  - **R** swings it out: the cases are dumped and every chamber is filled.
  - On the range, reloads come out of your ammo reserve.
  - The other chambers hold their rounds out of the side view, so they don't collide. That's a simplified treatment.
- **New example: double-action revolver** (.38 Special, six shots). The bench test fires 30 of 30.
- New cartridge: **.38 Special**.
- **New example: gas-operated pistol.** The blowback pistol with its slide locked shut. A gas port in the barrel drives an operating rod: its first push unlocks the slide, then it shoves the slide back. The rod is also the charging handle. It fires 30 of 30. Shrink the port to 3 mm and it stops cycling, so the gas settings matter.
- **The reliability test** now counts it as a jam when a self-loading gun fires but never opens.
- **New slide sounds.** Racking a slide by hand now uses your own slide recordings: a clack when it hits the back, and another when you ease it home. A released slide that slams home still uses the slide recordings from before. Turning bolts keep the Mosin sounds.
- **No more freezes when cutting parts.** A part with lots of cuts used to stall the editor after every change while its holes were re-cut (a 30-cut part took about a seventh of a second). The cutting now happens in the background: the part shows without its holes for a moment, then they appear.

## 0.8.7-alpha

- **3D vertices: a new tool for free 3D shaping.** Pick a part and press *Make a 3D mesh*. Every corner can then go anywhere in 3D:
  - Click a corner (Shift picks more), or click a face to pick all its corners.
  - Drag what's picked in the plane you're looking at. Hold Z to move it in depth.
  - **Add a ring** of corners round the part (through its thickness, front to back, or top to bottom). Make the ring smaller to cave the sides in, like a grip's waist, or bigger to bulge them out.
  - **E** pushes a picked face out, **Delete** removes corners, and **Ctrl+A** picks every corner.
- Mesh parts collide by their real 3D shape on the bench, just like carved parts. Cuts, welds, mirrors, moving, rotating and scaling all work on them.
- *Back to a flat part* turns a mesh part back into an ordinary outline.

## 0.8.6-alpha

- **Shoot through wood.** Thin wood no longer stops a bullet: plywood, planks, parquet floors and wooden doors let a shot through if it has the power, and it comes out slower and slightly off its line. Each round has its own limit:
  - about 9 cm of wood for a buckshot pellet;
  - 11 to 15 cm for pistol rounds;
  - about 31 cm for a 5.56 rifle round.
- Bullets that come through still hurt whoever is behind the wood, just less. Thick wooden beams and walls still stop them. Steel doors, concrete, brick and stone stop everything.

## 0.8.5-alpha

- **Doors stop bullets.** A shut wood or steel door takes the shot (steel ones ding). Glass doors don't stop anything.
- **Doors hide you.** NPCs can't see you through a shut wood or steel door, but they can still hear your shots.
- **NPCs open doors.** An NPC that walks into a shut door opens it and comes through, so closing a door won't keep a chasing enemy out. Customers in your shop open doors on their way in and out too.
- NPCs are kept out of shut doors the same way you are.

## 0.8.4-alpha

### Maps
- **Doors that open.** The Level editor's new **Door** tool puts a door in a doorway: panelled wood, steel with a wired window and kick plate, or glass, any width. On foot (on maps, the range and in your shop) press **F** to open or shut the one you face; it swings away from you and blocks you when shut. (NPCs and bullets aren't stopped by doors yet.)
- **Sharper, more textures.** Every map texture is now twice as sharp, and there are 15 new ones: institutional two-tone wall, formwork concrete, cinder block, old brick, riveted metal panels, rust, wallpaper, parquet, carpet, checker tile, stone wall, roof shingles, marble, and wood and steel door faces for walls.

## 0.8.3-alpha

### Career
- **Customers walk.** They come in through your front door, walk round your furniture to the displays and look them over, join the queue at the counter and step up as it moves, then walk back out once you've served them (or sent them away). Their legs swing as they go.

## 0.8.2-alpha

### Career: selling over the counter
- **Real paperwork, in four steps.** (1) **Their form**: read the transfer form they filled in. Hand it back if a question is left blank, it isn't signed, or the address or date of birth doesn't match their ID. (2) **Their ID**: look at it and scan it (valid, expired, or a fake that won't read). (3) **Check system**: type their name, date of birth and licence number in by hand; a typo comes back NO MATCH, the right details come back PROCEED, DELAYED (not today) or DENIED. (4) **Sell**, with your state's sales tax shown.
- Some customers can't buy: the check denies them, the ID isn't theirs or has run out or is fake, they answer Yes to a disqualifying question, or No to buying it for themselves. Sell to them anyway and you're fined.
- **Records inspections**: sales made on forms with mistakes are on record, and an inspector who turns up fines you for each one.
- Customers have made-up addresses (mostly near your shop) and licence numbers in the game's own format.

## 0.8.1-alpha

### Career
- **Big clients pay big.** Agencies, the military and security firms now pay well over shelf price per gun: from about $1,300 (security firms, bank guards) and $1,600 to $3,100 (sheriffs, state police, a new SWAT team client) up to $3,900 to $4,400 (a new private military contractor, the Army, the Marines). A Marines order can be worth half a million.
- **Your shop is on the map.** Pick a city when you start a career and when you buy a property; each place gets a made-up street address there.
- **Taxes.** Each week you pay tax on that week's profit: 21% federal plus your state's rate (Texas none, California nearly 9%). The computer's Today page shows the week so far.
- **Accessories.** Buy boxes of magazines, ammunition, holsters and the like wholesale (Properties & staff) and your stores sell them to customers and passers-by each day: small money that adds up, more in better-rated stores. You set the price.

## 0.8.0-alpha

### Career: properties
- **You start in your home garage**: a bench or two and a counter by the open door, no room for staff. Grow into a **workshop shack**, a **strip-mall unit** (a real store at the front, a workshop out back) and a **warehouse** (an office store by the entrance, a big production floor). Buy them on the computer's **Properties & staff** page; you can own several.
- **Each property is a store, a workshop, or both.** Stores get walk-in customers; workshops' workstations and staff room count toward your building. Each costs upkeep every day. Travel between them from the front door or the properties page; sell one for 60% back.
- **Fixed buildings, free inside.** The walls and storefront come with each place (build mode shows the floor in white and the storefront in gold); place anything you like inside, but nothing outside its walls.
- Older careers keep their workshop as their first property.

### Career: displays and store rating
- **Gun display cases and wall racks** (pick one of your guns in the display's panel: it's shown on it), **accessory stands**, and decoration: **plants, posters, rugs, shop signs, bench seats** (Workstation tool).
- **Store rating** (0 to 5) from what's in the storefront: guns on display most, then accessories, decoration (variety counts), light and a counter. The counter tells you what would raise it. Measured: a five-star store gets about twice the walk-ins of a bare one, and they bring bigger budgets.
- **Customers browse your displays** while they wait, and some ask for a gun they saw on display (they'll pay a little more for it).
- **People stand at ease** now: arms relaxed, hands loosely curled, each a little different.

## 0.7.9-alpha

### Designer
- **Move, Rotate and Scale switch** on the top bar (next to Undo). **Move**: drag parts, corners and faces as before, with no rings in the way. **Rotate**: the rings round the selected part appear (blue turns it in the side view, red and green lean it). **Scale**: the box round the part. The rings no longer show up on their own, and Scale has left the tool bar on the left.

## 0.7.8-alpha

### Bolt hold-open
- **Holds open when empty** (Firing > Feeding): once the magazine runs dry, the bolt or slide is caught open on its way back. Let it go with the new **slide release key (K)**, by pulling the slide back a little and letting go, or (tick *A loaded magazine lets it go*) by seating a loaded magazine. *Catches at* sets how far open it's held.
- **Or draw your own catch:** set a control part's *Pressed by* to **The empty magazine's follower**. It's pushed up whenever the seated magazine is empty, so a catch you draw (with a spring to bring it back down) blocks the bolt for real. *Slide release* is also a new choice there, for a release lever you draw.

### Fixes
- In the flat side view, clicking a corner no longer grabs the back corner (the blue circle) hidden behind the front one.

## 0.7.7-alpha

### See-through parts
- **Opacity** for every part (Inspect, under Material): lower it and the part turns see-through everywhere, on the bench, the range and in attachments. Make a magazine you can see the rounds in, a clear grip, a sight window.
- **New materials: Glass and Clear polymer.** Picking one makes the part see-through straight away (change the opacity to taste).

## 0.7.6-alpha

### Attachment designer
- **Drag the sight line in the view.** Grab either end of an optic's sight line (or a light's or laser's beam) to move that end, the line itself to move it whole, or the green diamond to move where it mounts. Snaps to the grid with the magnet on; hold Alt for free movement. The number fields in the Attachment tab still work too.

## 0.7.5-alpha

### Fixes
- **The reliability test no longer gets stuck.** A gun that can't fire and reload within 10 seconds is given up on, rated on what it managed, and you're told why. This applies both to rating a gun in career mode and to the designer's reliability test. It was also what made the cursor go missing in career mode.

## 0.7.4-alpha

### Career
- **More varied customers and staff.** People used to come in long runs of the same look. Now men and women, ten skin tones from light to deep, and hair, clothes and glasses are all evenly mixed, and everyone's body matches their name.

### Fixes
- The mouse cursor no longer goes missing in career mode: it hides only while you walk and look around.

## 0.7.3-alpha

### Career
- **Several careers.** Career on the main menu lists your gun businesses (day, money, how well known): play one, start a new one with its own name, or delete one. Your old career carries on as "My shop".
- **Save and load your workshop.** In build mode, the File tab saves copies of your workshop and loads them back (Ctrl+Z undoes a load), or starts again from the empty workshop.
- **Your shop checks itself.** The Edit tab lists anything your shop still needs: where you start, your workbench, the counter, the computer, the front door, and a light if it's dark. Walking in with something missing asks first, and "Put them in for me" places them.

### Fixes
- The Fullbright view button in the level editor no longer gets stuck.

## 0.7.2-alpha

### Rotation rings
- **Rings turn things exactly as far as you drag.** In Pose, the body's turn and tilt and a hand's roll used to go 20-35% too far or not far enough; now every ring matches the angle it shows. A finger's spread stops at the finger's real limit.

## 0.7.1-alpha

### Rotation rings
- **Turn joints and parts with rings.** Pick something and red, green and blue circles appear round it: drag along one to turn it about that axis. Hold **Ctrl** for 15° steps. The angle shows while you turn.
  - **NPC editor and character maker:** the picked bone, at its joint: bend, twist and swing. Everything hanging off it comes along. Your character keeps the angles you give it.
  - **Pose and animations:** a hand on the gun (its angle and its roll), an elbow (swung round the arm), a finger (curl and spread), the body (turned and tilted) and, in an animation, the gun itself (muzzle up, turn, roll).
  - **Designer:** the selected part (Select tool): turn it in the side view, or lean it toward or away from you (Tilt X and Y).

## 0.7.0-alpha

### Career mode: your shop in 3D
- **You walk round your shop now.** Career mode starts on foot in your workshop. Walk up to things and press **F**:
  - the **office computer**: your online store, contracts, staff and building (and the designer)
  - a **workbench** or other workstation: your guns: rate them, build copies
  - the **counter**: the customer in front of you: their form and ID, the background check, the sale
  - the **front door**: the day's news, and **close up for the day**
- **Customers queue at your counter** and **your staff stand at their workstations**: real people you can see.
- **B is build mode:** the level editor's tools on your shop (walls, lights, and the Workstation tool, which now also places the office computer and the front door). B again and you're back on foot where you stood.
- Older workshops get a computer, a front door and two more lights added.

### Updates
- **Check for updates** button on the main menu (and Settings > Interface > Updates).

## 0.6.4-alpha

- **Click through holes:** where you've cut a hole or slot through a part, clicking there picks the part behind it, as you'd expect. Clicking the solid part still picks it (Alt-click for the part behind).
- Updates now come from the public download page (Gunsmith3D-Releases), so they reach everyone while the game's code stays private.

## 0.6.3-alpha

### Fixed
- **Parts see-through in X-ray when you never asked:** a new design's frame started out see-through, and every part made from it (Duplicate, Mirror, Knife, Copy to the other side, extruding a face) copied that. New designs now start solid, and new parts made from another start solid too. The **See-through** box is now near the top of a part's panel (under Fixed), so you can see and change it. Parts already marked in your saved designs keep it: untick the box.
- A part cut with the Knife again is named "Frame 3", not "Frame 2 2".

## 0.6.2-alpha

- **The game updates itself.** When it starts it looks for a newer version online, downloads it and installs it in the background. You'll see "Updated to ..." at the bottom of the main menu: the new version runs next time, or press Restart now. Your designs, maps, character and settings are never touched. Switch it off in Settings > Interface > Updates.
- **This is the last time you need to download a zip by hand:** updates after this one arrive on their own.

## 0.6.1-alpha

### Magazines
- **Round angle** and **Feed direction** (magazine panel, under Rounds inside): tick one to set it by hand. Round angle is how the top round lies (0 = parallel to the bore, + nose up); feed direction is the way the follower pushes the rounds out (90 = straight up). Unticked, they're worked out from the magazine as before. Rounds lying nose down stub on the way in, so a raked magazine usually wants its rounds set level or a little nose up.
- **Double stack on any magazine**, including ones you reshaped or drew yourself. You no longer have to switch back to Fit to cartridge.

### Fixed
- **Cuts in parts didn't count for the round being fed:** a slot or pocket you cut into a bolt, a barrel's end or a ramp was still solid to the top round on its way to the chamber. It's open now, as it is for everything else.

## 0.6.0-alpha

### New: the rest of career mode
- **Your workshop:** Workshop & staff > Build your workshop opens it in the level editor: walls, lights, and the new Workstation tool for workbenches, lathes, milling machines, test benches and your shop counter. Walk around it on foot too. Office (top left) takes you back.
- **Your building holds only so many workstations:** a garage 3, a small shop 6, a workshop 10, a factory floor 16. Move up when you can afford it.
- **Hire gunsmiths.** Each has a wage, a skill level and a speciality:
  - Machinists work fastest at a lathe or a mill.
  - Assemblers work fastest at a bench.
  - Finishers at a test bench check copies and catch most flaws.

  Everyone needs a workstation; you take a bench. Staff get better with the days.
- **Flawed copies:** green hands make more of them (in a test: 12.5% from an unskilled crew, 1.5% from a skilled one, 0.8% with a finisher checking). A flawed copy jams more, and its buyer says so in their review.
- **The counter:** customers come in each day, each after something (a first handgun, a deer rifle...) with a budget. Read their form and ID, run the background check, then sell or send them away. About one in a hundred can't buy: the check denies them, or their ID doesn't match the form, or it's expired (the check won't catch those two: you have to). Refuse and call the police. Selling to them anyway costs a fine and some reputation.
- **Reputation has names**, from garage gunsmith to defense supplier. Police orders come at 35, the military at 60: tens of guns at a time, which needs staff.
- **Range demonstrations:** big orders pass the bench test, then you shoot a course for them on the range: 12 hits on paper in 20 rounds. Miss, and you can try again before the deadline.

### Fixed
- **A career from 0.5 had no counter or bench:** it now starts with both, plus people to hire and customers.
- **Women's chests** were two round balls stuck on the shirt. They're now shaped into the body, in the same faceted style.
- **Guns with a tilting or hinged barrel shot about 2° high on the range:** the shot left along the barrel as it was unlocking, not as it fired. Now the shot leaves along the barrel as drawn, in battery.

## 0.5.1-alpha

### New: materials
- **Every part has a material** (the part's panel, above Mass): steel, iron, brass, aluminum, aluminum alloy, wood, polymer or rubber. Parts you've already made stay steel.
- **It changes how the gun works.** A part weighs what its material weighs, so the gun kicks differently and its moving parts move at different speeds. Measured on the blowback pistol with its whole slide changed: steel 9.1 m/s, brass 8.4, aluminum 24.8, polymer 44.1. Light slides slam back hard, which is why real blowback slides are steel.
- **It changes how parts slide on each other:** rubber grips, polymer and brass slip easily, aluminum rubs harder.
- **Career mode:** the material sets each part's cost, and how long it takes to make (wood is slow to shape, polymer is quick).
- **Its usual colour** with one click, and **Whole piece** to give every part welded to it the same material (a slide is often several parts).
- A weight you type in still wins over the material.

### New: your recorded Mosin bolt
- **Actions worked by hand now sound like your Mosin:** the lift click, the clack at the back, the clack as it goes home, and the click as it locks down.
- **Chosen by how the action moves, not by the kind of gun:** anything worked at hand speed gets the bolt sounds; slides and carriers driven by the shot keep the pistol slide recordings.

## 0.5.0-alpha

### New: Career mode (a first, basic version)
- **Run your own gun shop** in a post-NFA America, where every gun is legal to own. Main menu > Career.
- **Design freely:** every tool is yours from day one. Open the designer from your office, save your gun, and come back with **Office** (top left).
- **Rate your guns on the bench:** the test fires each gun 30 times and works out its jam rate, accuracy, recoil and weight, and what it's worth.
- **Build copies:** each copy takes hours of your 8-hour working day, worked out from the gun itself (parts, cuts, turned parts, springs, rifling), and its material is paid up front.
- **Sell online** through GunBench, your online store. Set a price; buyers order at the end of each day, depending on how good the gun is for the money, and leave reviews that say how it really ran.
- **Contracts:** customers write in with a brief (a pocket pistol, a deer rifle, a competition pistol, something cursed for a YouTube channel...). Take one on, build it, and deliver: they test it against their brief before they pay. Bigger orders come with reputation.
- **End the day** when you're done.
- Coming next: employees and workstations in your workshop, a storefront with walk-in customers and background checks, military contracts and range demonstrations.

## 0.4.21-alpha

### New: light and dark
- **Maps can be dark now, lit by their own lights.** Each map has a **Daylight** setting (Level editor > Map > Light): 1 is broad daylight, 0 is night. Maps you've already made stay in daylight; new maps start dark with one lamp.
- **The Light tool** in the Level editor: click a ceiling, a wall or the floor to hang a lamp. Set its colour, brightness and reach, or make it a **spotlight** with a cone you aim. Up to 16 lights shine at once (the nearest). They don't cast shadows yet, so a light shines through walls: keep its reach to its room.
- **The practice range is now an evening range**, lit by lamps under the roof, a light over each paper target, floodlights on the steel and the firing line.
- **Weapon lights are real spotlights:** they light up whatever they point at, as bright as their lumens and beam width say. **Muzzle flashes** light the room for a moment.
- **Level editor view:** the light button at the top right goes round three views: **as played**, a **work light** (dark maps still show while you build), and **fullbright** (every face in its own colour, no shading, no fog: easiest for placing things).

### New: ammunition
- **Magazines never run out; rounds do.** Each gun carries spare ammunition: ten magazines' worth (at least 10 rounds). Reloading takes a full magazine's worth from it. A magazine taken out with rounds in it gives them back. When the spare runs short, the new magazine only gets what's left. The spare count is on screen.
- **Ammo boxes** (Level editor, and by the practice range's start): press F by one to fill the spare ammunition of every gun you carry.
- **Weapon crates:** press F by one to take any of your guns, as from a gun spawner.

### Changed: your character
- **One-piece body:** the torso, neck, arms and legs are one continuous, faceted body that bends at the shoulders, elbows, hips and knees with no gaps, in a low-poly style. Sleeves, a tank top and shorts are colours on it.
- **Ear defenders:** tall cups with a soft cushion against the head, and a wide padded band in one smooth arc over the top.
- **Glasses:** sunglass lenses over the eyes, a bridge, and arms that run back along the head to the ears.
- **T-shirt sleeves** now cover the shoulder. **Belts** hug the waist. **Eyes** sit in the face instead of bulging out.

## 0.4.20-alpha

### New: your character
- **The character maker:** your character (main menu, *Your character*) is now built from choices instead of bone by bone: male or female (a female body has narrower shoulders, wider hips and a chest), height, build, skin colour, eye colour.
- **Faces:** eyes, a nose and a mouth. **Hair:** none, buzz cut, short, long, ponytail or a bun, in any colour.
- **Clothes:** long sleeves, a T-shirt or a tank top; long pants or shorts; shoes. **Extras:** a belt, a cap, ear defenders, glasses, each in its own colour.
- **Fingers:** five on each hand, three pieces each, coming from the palm. In Pose they're the poser's own fingers, so your animations move them.
- **Smoother:** characters and NPCs are rounder (more sides on every piece).
- **Your own gear** (a helmet, a vest, pouches) still goes on any part, and stays when you change the choices. No more weak spots or armour per piece on your character: armour is the armour bar.
- An older character keeps its shape until you press *Use the character maker* (your gear comes along; Undo brings the old one back).

### New (attachments, part 5)
- **Lights** shine a beam and light up what they point at; **lasers** put a dot (red, green, any colour) where they meet something. Set the beam width, brightness and colour in the attachment designer. **T** switches them on and off.
- **Hold Alt on the range** to free the mouse: a list of the gun's attachments comes up with on/off boxes (lights, lasers, a bipod's legs, an optic's lit reticle). The same boxes are on the fitting bench, and loadouts remember them.
- **Bipods:** legs down and aiming with its feet on something (a bench, a wall top, the floor when you're prone), the gun is rested: hardly any sway, and less kick.
- **Bayonets:** **V** stabs (about 1.1 m reach with a long blade; the damage grows with how far it sticks out past the muzzle, or set it yourself). Without a bayonet, V hits with the muzzle.

### New (attachments, part 4: on the range)
- **Attachment crates:** place them in the Level editor (the practice range has one by the start). Walk up, press F, and the gun in your hands goes on the fitting bench; *Back to the range* when you're done. Attachments are fresh on each map: load a saved loadout from the crate.
- **Attachments weigh what they weigh**, in the gun's physics: on a fixed rail they make the gun heavier (it kicks and sways less); on a moving part they slow it down (150 g on a pistol's slide cut its speed from 6.2 to 4.4 m/s).
- **Aiming through an optic:** your eye goes on the optic's sight line, whatever the gun's pose says. A reflex sight shows its dot where it points; its body fades so you look through it.
- **Scopes magnify for real:** the view through the eyepiece is the range seen at the scope's magnification (the rest stays normal), with your reticle in it. Zoom scopes zoom with the mouse wheel while aiming. Reticles that grow with zoom stay true at every magnification.
- **Muzzle devices** (pick the kind in the attachment designer): a brake kicks less, a compensator climbs less, a suppressor is much quieter with no flash and NPCs only hear it close by, a flash hider hides most of the flash.
- **Grips** steady your aim; a **stock or brace** puts a one-handed gun in the shoulder.
- In the attachment designer: **Meets it with** chooses which side of an attachment goes against its mount (underside, top, back end, front end).

## 0.4.19-alpha

### New (attachments, part 3: the fitting bench)
- **Attachments button on the test bench:** pick one from your Attachments folder, then click a rail's slot or a matching attachment point on the gun. A see-through preview shows where it goes: green if it fits, red with the reason if not.
- **The game checks every fit:** the right kind of mount; a clamp that stays on the rail; no running into another attachment or a solid part of the gun; and nothing in the way of a moving part's travel (a slide, a bolt). Clamps click from slot to slot.
- **Rail adapters work:** fit one (a side-rail conversion, say) and its own rails and points become places to mount more.
- **Slide a fitted attachment a slot at a time**, take it off, and see what they all weigh together.
- **Loadouts:** save which attachments go where on a gun, and load them again; the gun's blueprint is never changed. A loaded loadout is checked again, so a gun you've since changed only gets what still fits.
- **In the attachment designer:** choose which side of an attachment meets its mount: underneath (sits on a rail), on top (hangs under one, like a grip), or an end (onto a muzzle).
- Coming next: crates on maps, and attachments doing their job on the range (weight, optics when you aim).

## 0.4.18-alpha

### New (attachments, part 2: the attachment designer)
- **New > A new attachment** opens the designer for an attachment instead of a gun: draw it with all the same tools. Attachments are saved in their own Attachments folder, apart from your guns, and listed separately in Open.
- **The Attachment tab** (in place of Firing): what it is (optic, grip, bipod, bayonet, light, laser, muzzle device, rail adapter, stock, other) and how it mounts: a Picatinny clamp of a set length (how much rail it takes), or an attachment point of a kind you name. The view shows where it meets the mount.
- **Scope designer:** reflex sight or scope; magnification, variable zoom, eye relief, front lens size, reticle growing with zoom or not. The view shows its sight line and where your eye goes.
- **Reticle editor:** draw your own reticle with lines, dots and rings, in milliradians, or start from a dot, dot and ring, crosshair, duplex, chevron or mil-dot; pick its colour and whether it glows.
- **The license agreement can be read again from About.** It's built into the game, not a file next to it.
- Coming next: fitting attachments to guns on a bench, from crates on the range.

## 0.4.17-alpha

### New (attachments, part 1: mounts on your guns)
- **Rail tool:** drag along the top of a part to lay a Picatinny rail on it, any length, slotted to the standard (10.01 mm apart, 21.2 mm wide). It's a real part: it has weight, it's welded to what it sits on, and it works as a ruler. Put it underneath or on either side from its panel; change its length there and the slots are cut again.
- **Mount tool:** click any surface to put an attachment point there: a bayonet lug, a Warsaw Pact side rail, a muzzle thread, or a kind you name yourself (a maker's own mount). Attachments will fit points of the same kind.
- Coming next: the attachment and scope designer, then fitting attachments to guns from crates on the range.

## 0.4.16-alpha

### New
- **Armour bar and armour plates.** Walk over a plate to fill your armour bar: 50 a plate, 150 at most (three plates). While you have armour it soaks 70% of each hit; the rest reaches your health. A full bar leaves plates lying for later.
- **Plates in the Level editor:** a new tool places plate stacks; choose how many plates lie there and whether they come back after a while (for arenas). The practice range has a stack next to where you start.
- **Armoured NPCs:** give an NPC an armour bar in the NPC editor, so heavies take more shots to drop.

## 0.4.15-alpha

### New
- **Pick cuts in the view.** In a part's Carves list, turn on *Pick cuts in the view*: all its cuts show, the one under the mouse lights up with its name, and a click anywhere on it picks it (drag to move it). Works with any tool.
- **Name your cuts** ("Front serrations", "Ejection port"): shown in the list and in the view.
- **Duplicate does what you set:** how many copies, and how far each one steps on from the last in X, Y and Z (0 puts the copy right on top, ready to drag). Rows of slits or holes in one click.
- **Mirror X / Y / Z** makes a mirrored copy of a cut across the middle of the part: slits on the right side become matching slits on the left.

## 0.4.14-alpha

### Changes
- **Punchier gunshots.** Each shot is now your recording plus a made-up deep thump and range echo, both scaled to the round: a .22 pops, a 7.62x54R or a slug booms. The recordings themselves are compressed and pushed harder.
- **No more brass-catcher clang or background voices** in the shots: only the bang itself is kept from each recording, and the echo after it is made up.

## 0.4.13-alpha

### Fixes
- **A cut's Duplicate and Remove buttons work again.** With a cut selected, its Duplicate button could act on the whole part instead (the two buttons shared a name), and a red "programmer error" box popped up. The same mix-up is fixed for the Scale tool's size boxes and the poser's hand and gun position boxes, and that error box never shows for players any more.

## 0.4.12-alpha

### New
- **Real gun sounds**, recorded by the developer on their own Thunder .380 and AR-15, replacing the old made-up bang and clack.
- **Every gun sounds like itself.** The shot is worked out from the cartridge and barrel: bigger rounds are louder and deeper with a longer ring, small ones higher and snappier; pistol rounds use the pistol recordings, rifle rounds the rifle ones, and in-between rounds a mix; a bullet faster than sound adds a crack; a short barrel on a big round adds blast. No two shots in a row sound exactly alike.
- **The action sounds by weight:** a heavy bolt carrier clacks deeper than a light slide.

## 0.4.11-alpha

### New
- **Type your snap step** in the designer's top bar, in any unit: 0.5 mm, 1 cm, 1/32 in, 1 1/2", even 1/4 in + 2 mm. The magnet button turns snapping on and off, and the arrow beside it lists common steps in both systems (down to 1/32 in).
- **mm | in switch on the toolbar** (designer, test bench and level editor). Flip it at any time: it only changes what's shown. It has moved out of Settings.
- **Every measurement box takes any unit.** Click a value and type it in millimetres, centimetres, inches or inch fractions (3/8 in), grams, kilograms, grains, ounces or pounds, whatever is shown. Handy for guns that mix metric and imperial.
- **Measure tool:** a *Keep it shown* tick keeps the measuring line on screen while you move parts with other tools. Lengths are shown in mm, decimal inches and the nearest 1/32 in.

## 0.4.10-alpha

### New
- **Your files now live in Documents.** Blueprints, levels, rounds, your character, NPCs, textures, saved parts and groups go in *Documents/OAB Foundry/Gunsmith/User*, each in its own folder. Settings and the autosave sit one folder up. Files from older versions are moved over the first time you start the game.
- **Choose where your files go** in Settings > Files: open the folder, pick another one (your files are copied there), or go back to the default.
- **Each saved round is its own file** in the Rounds folder, ready to share.

### Fixes
- **F11 switches between windowed and fullscreen** (back to whichever full-screen mode you last used).
- **Borderless windowed no longer stays on top**, so Alt+Tab works again.

## 0.4.9-alpha

### Fixes
- **Open bolts seat against the breech face before they fire.** They used to fire as soon as the bolt came within a millimetre of the barrel, while still running forward. Now the shot waits until the bolt is home (closed up, or stopped on the round it pushed in). Open-bolt guns may fire a little slower: that's the bolt really closing each time.

## 0.4.8-alpha

### Fixes
- **The designer's tools on the left no longer run off the bottom** (the Spring tool was hidden). The list now always stops above the hint line: when the names don't fit it shows icons only, and when even that is too tall it scrolls with the mouse wheel.
- **Automatic interface size follows the game window**, not the monitor: it's worked out from the window's width and height (100% for a 1920 x 1080 window, about 85% for 1440 x 900, about 133% for 2560 x 1440) and updates when you resize the window. A size you choose yourself in Settings stays as you set it.

## 0.4.7-alpha

### Share your cartridges
- **Copy share code** (cartridge designer, at the bottom): the whole cartridge as one line of text to paste anywhere, in Discord or a message. **Paste a share code** brings one in; save it to your cartridges to keep it.
- **Export file:** saves the cartridge to user/cartridges as a .json file (**Open folder** shows it). **Drop a cartridge file on the game window** and it's added to your cartridges.

## 0.4.6-alpha

### Your character
- **Your character** on the main menu: build your own player character with the NPC editor's tools, kept to a human. Shape every bone, colour it, put pictures on it, and **add gear** (a helmet, a vest, pouches, a watch). It's kept as you go.
- **It holds your guns in Pose** (Test bench > Pose) instead of the mannequin, with its own shoulders and arm lengths, gear riding on its arms. With no character, the mannequin stands in as before. **My character** in the Pose panel switches between them.

### A freer poser
- **Elbows swing:** drag the blue dot at an elbow to swing it round, or set **Elbow** in the panel.
- **Wrists roll and lift:** **Wrist roll** turns the hand over or under the grip; **Off the gun's side** loosens the hold.
- **Hands anywhere:** a hand off the gun can be **placed**, not just hung at the side. Drag its blue dot to a pouch, a vest, or up holding a magazine. In an animation, a hand now **travels smoothly** onto and off the gun instead of jumping.
- **Shoulders reach:** an arm that's a little short pushes its shoulder forward toward the hand (up to 7 cm), as people do.
- **Move the gun in animations:** drag the pink **Gun** dot to move it and the **Aim** dot to point it (Shift: roll), for reloads where the gun is brought in and turned for a better grip. The hands on it go with it.
- **Arms at this key:** the elbows, wrists and placed hands of every animation key, in the panel.
- Fingers bend a little further than before.

### Performance overlay
- **Press F3** (or Settings > Interface > Performance overlay) to see the frame rate and a graph of how long each frame takes. F3 again shows full details, a third time hides it.
- **Full details:** a frame rate graph, where each frame's time goes (the gun's physics, NPCs, drawing the 3D view, the panels, the graphics card and screen) with a hint at what's holding it back, and what's on screen: the design's parts and its **heaviest parts for the physics**, or on a map its blocks, NPCs, bullets in flight and path grids. It never gets in the way of clicks.

### About
- **About** on the main menu: the game's version, studio and developer, and what it runs on: the raylib version, the OpenGL version the game uses, and what your PC's graphics driver and card report. **Copy these details** puts it all on the clipboard for bug reports.

### NPCs
- **Up to 64 NPCs on a map at once.** The Level editor shows how many a map has. A map that asks for more brings only the first 64, and the range says so.
- **Big crowds run smoothly:** NPCs take turns planning their routes, so many at once no longer cause stutters.
- **Faster movement:** walking and collision, for you and the NPCs, is about 4 times quicker again.

## 0.4.5-alpha

### Better-looking NPCs
- **Smooth bones:** every bone is now a smooth, finely shaded shape instead of a few stacked rings.
- **More shapes:** Rounded, Cylinder, Box (a rounded square), Ball / egg and Wedge (a box thinning to an edge: feet, blades, beaks).
- **Width, Depth and Bulge** for every bone: flatten a chest or a hand, widen the hips, swell a calf or a bicep, pinch a waist.
- **Pictures on bones:** the gun finishes and your own pictures from user/textures, with a picture size. The colour tints it.
- **Smooth joints:** bones with flat or square ends get a rounded knuckle where they meet the bone they hang off, so elbows and knees bend without a gap.
- **Use this look on its mirror twin** copies a bone's shape, size, colour and picture to its (left) / (right) partner.
- **A new Human starter:** a flattened chest wider at the shoulders, an egg-shaped head, muscles that swell, flat hands and boots. The example maps use it.
- Fallen NPCs keep their looks as they lie.
- Fix: NPCs could fail to find their way up some stairs.

## 0.4.4-alpha

### What's new, on the main menu
- The main menu shows this version's changes in the top right corner. **Earlier updates** opens the ones before.

### Built-in NPCs from your designs
- NPCs made in the NPC editor can now ship with the game as built-in starting points. They're listed first under **New** in the NPC editor, by their own names. Send the NPC files from user/npcs to be added.

## 0.4.3-alpha

### Carves snap
- **Placing a cut snaps it:** to the part's middle (along, up and down, or across its thickness), into line with the part's other cuts, and into line with the part's corners when the cursor is close to one. Otherwise it snaps to the grid (the Snap step in the top bar). A pink guide line shows what it lined up with. Hold **Alt** to place it freely.
- **Move a cut by dragging its dot** (Carve tool, with the part selected). It slides across the face it goes into, with the same snapping. A plain click on the dot picks the cut, to change it in the panel.
- Dragging out a cut's size snaps to the grid step too.

## 0.4.2-alpha

### NPCs find their way
- **Path-finding:** NPCs now plan a route to you across the whole map: round long walls, out of dead ends, through doorways and mazes, **up stairs and ramps to upper floors**, and **off ledges** to drop down to you. They re-plan as you move.
- **Out of reach** (you're on something they can't climb): they come as close as they can and wait there.
- **Routes fit the NPC:** each NPC size gets its own map of where it fits, so a big NPC goes the long way round where a small one takes a narrow gap. Every map works out these routes in a moment when you start playing it.
- **They hunt longer:** after hearing or seeing you they keep looking for 15 seconds (was 7).
- **Small NPCs climb stairs:** every NPC now steps up at least 25 cm. A sprawling NPC's body counts as about half as wide as it is tall, not as wide as its legs reach, so a crawler fits through doors.
- **Fix:** a shooter NPC whose gun can't be found now fights with its hands at arm's length (it used to hit you from its gun's range).
- **Faster:** walking and collision for you and the NPCs is many times quicker on maps with lots of blocks.
- **NPC maze test**, a new example map in user/maps: a maze with a balcony up a flight of stairs. You start on the balcony and two grunts and a crawler have to find their way to you.

## 0.4.1-alpha

### NPCs come alive
- **They walk the map** at the speed you set in the NPC editor, sized to their body, stepping up stairs like you do, and they **go round what's in their way** (a wall, a bench) by trying the nearest clear way to one side.
- **They notice you:** within their sight distance, in front of them (or right behind them, if you're close), with nothing in between. **Gunshots carry:** everything within 50 m hears your shot and comes to look, and an NPC that spots you alerts the others near it.
- **They act on their behaviour:** *stand* holds its spot, *wander* strolls about until it sees you, *chase* comes for you, *guard* won't stray more than 8 m from its post.
- **They attack:** *up close* hits you when you're in reach (about once a second); *with a gun* fires its NPC gun at its rate of fire, shots per pull and spread (wider while it moves), from about 0.4 to 0.8 s after it first sees you; *explode* runs at you, glows and goes off, hurting you and any NPC nearby.

### Damage and death
- **Your bullets hurt them by their energy:** a 9 mm in the chest does about 24 of an NPC's health, three times that on a weak spot; armour stops its share. The hit and the kill show top right ("Killed the Grunt"), and the top of the screen counts the NPCs left.
- **At no health they fall over** toward where the shot came from, and lie there.

### Your health
- **You have 100 health,** shown bottom left. Getting hit flashes the screen red. An NPC's bullets hurt you by their energy too, scaled down for play (about 8 a hit for a 9 mm, 55 for a full-power rifle), or by the gun's new **Damage to you** setting (Firing > Made for NPCs).
- **At zero you die:** click (or Space) to try again, which puts you back at the start with full health and every NPC back in its place.

## 0.4.0-alpha

### Maps bring their NPCs
- **Place NPCs in the Level editor:** the NPC tool (ghost icon) places the NPC chosen in the panel, standing where you click, facing you. Set how many in its panel.
- **A map file carries a copy of every NPC it uses.** Share a map, and its enemies go with it: opening it (or playing it) puts any NPCs you don't have yet into user/npcs, ready in the NPC editor.
- **On the range, NPCs stand where they were placed.** Several in a spawn stand side by side in rows.
- **Bullets hit their bones:** a shot that hits says which NPC and which bone ("Hit the Crawler: Head (weak spot!)"). They don't take damage, move or fight yet: that's next on the to-do list.

### Guns made for NPCs
- **Gun designer > Firing > Made for NPCs:** a gun for NPCs to carry, simple and a bit bad on purpose. It never needs reloading and never runs out. It isn't worked part by part or animated: it fires its cartridge's bullet at a set rate of fire, shots per pull and spread. The parts you draw are just its look.
- **NPC editor > In a fight > With a gun** lists only these guns.
- **Players can't take them:** they're left out of the range's gun list and the gun spawner (shown as *made for NPCs*).

### Your inventory, and gun spawners
- **Carry up to 4 guns on the range.** The mouse wheel changes guns, **G** drops the one in your hands, and **F** uses what's in front of you. Your guns are listed bottom left.
- A dropped gun lies on the ground in a case, just as you left it (loaded, cocked or jammed). **F** picks it up again.
- **Gun spawner** (crate icon in the Level editor): a stand you place on any map. Walk up to it and press **F** to take any of your blueprints or the examples. With 4 guns already, the one in your hands is put down for it.
- New keys (change them in Settings > Controls): **Use (F)** and **Drop the gun (G)**.

### Groups: save objects as one and place them again
- **Level editor > Edit > Groups:** select brushes (Shift-click adds more) and an object (an NPC or a gun spawner), name it, and **Save the selection as a group**. It goes in user/groups.
- **Place** puts a copy where you're looking, already selected so you can drag it into place. It works in any map, and the NPCs it uses come with it.

## 0.3.9-alpha

### Any face, Sprocket-style
- **Every face of the selected part works like its outline does.** Point at any face (top, bottom, an end, a side, the front or the back) and it's washed in yellow. Click to pick it, then press it again and drag to push or pull it.
  - **Shift-drag a face to extrude it** into a new step.
  - A drag anywhere else on the part still moves the part.
  - **Alt-click** picks the part behind (this used to be a plain click).
- **The corners on the far face** (circles) can be picked and dragged too, to shape the part in depth.
- The arrow dots from 0.3.8 are gone: the faces themselves are the handles now.

### Extruding works the way you'd expect
- It always added the step, but the new corners sat in line with the old face, no seam was drawn, and nothing was left selected, so it looked like a plain push.
- Now the seam shows as a line at every corner, and the new face stays picked, so you can push it further straight away. Its two new corners are selected too: drag them, or Scale them, to taper the new step.

### Map editing tools: the Level editor and a new NPC editor
- **Map editing tools** on the main menu opens the **Level editor** (the map editor) and the new **NPC editor**.
- **The NPC editor builds enemies and characters from bones.** Use as many as you like, each hanging off another anywhere along it:
  - Set its length, how thick it is at each end, its shape (rounded, box or ball) and its colour.
  - **Pose a bone** with Bend, Turn and Twist, or click the dot at its end and drag it (Shift stretches it).
  - **Mirror it** copies a limb and everything on it to the other side. Weak spots (triple damage) and armour are set per bone.
- **Start from** a human, a four-legged hound, a six-legged crawler, or a single bone.
- **How it fights** is saved with it: health, speed, attack (up close, with one of your guns, or exploding), damage, reach, how far it sees, behaviour and team.
- Saved in **user/npcs**, with Undo and Redo.
- **Not alive yet:** NPCs can't be placed on maps, move or fight. The plan for that (spawning, walking, attacking, getting hit, waves) is on the to-do list in BACKLOG.md.

## 0.3.8-alpha

### Push and pull any face, right from Select
- **The selected part's faces get arrow dots.** Turn the view so you see the part at an angle, and every face you can see gets an arrow dot in its middle: the top, the bottom, the ends, a slanted side, and the front or back. Click a dot, then drag it.
  - The top, bottom, ends and sides push out or in.
  - The front and back faces make the part thicker or thinner.
  - Hold Shift as you drag a side to extrude it into a new step.
- Before, only the side outline had handles in the Select tool, and the other faces needed the separate Faces tool and three clicks.
- **The Faces tool is quicker too:** the first click on a face picks the part and that face together, then you drag it.
- The dots hide when you look straight at a face (as in the flat side view), so dragging the middle of a part still moves the part.
- Round and tilted parts still can't have their faces pushed: change their outline in the side view, or their thickness and tilt in the panel.

## 0.3.7-alpha

### Scale tool
- **Scale** (in the Shape tools): click a part, then click a handle of the box round it and drag.
  - A **corner** makes it bigger or smaller and keeps its proportions; Shift stretches it freely.
  - An **edge** stretches it one way.
  - **Ctrl** scales it about its middle instead of the opposite side.
- Or **type the size** in the panel: width, height, thickness, or *Scale by* a percentage. *Keep proportions* and *Thickness too* decide whether the other sizes follow.
- **Everything welded to the part scales with it**, and so does everything attached at points on it: pins, track slots, spring ends, the breech face, muzzle, firing pin tip, hands, cuts, engravings and the control's push point.
- A weight you set grows with the part. Springs keep their length and strength.
- With **corners picked** (Shift-click or a box), only those corners are scaled.

### Magazines: easier to resize and line up
- **Every magazine shows its dots when selected**, and each one drags on its own (click a dot, then drag it):
  - **Feeds from here (top round):** where the top round sits for the bolt to strip it.
  - **Rounds lie this way:** the line the rest of the rounds sit along.
  - **Seated here:** where the magazine sits in the gun. Dragging it moves the magazine, its well with it.
  - **Magazine well exit**, as before.
- Until you move a dot, the rounds are laid out automatically, as before.
- **Fitted magazines have a Length and a Width** you can set (*Back to the fitted size* undoes it). They're no longer just as long as their capacity needs.
- **Reshape a fitted magazine by hand** (drag its corners or faces, or scale it) and it keeps that shape: it's no longer refitted over your changes. Its rounds keep their exact place: the top round is presented within 0.005 mm of where it was. *Fit it to the cartridge again* puts it back.
- Moving or turning a fitted magazine no longer makes it jump back on the next change.
- Fixed: dragging a round-path dot deselected the magazine.

## 0.3.6-alpha

### Gas operation
- **Firing > Gas > Add a gas port:** drill a port into any bore and pick the part the gas pushes. Long stroke (a piston welded to the carrier), short stroke (a tappet that hits it) and direct impingement (the carrier itself) all come from what you draw and connect: nothing is special-cased.
- **The settings all matter**, measured on a free piston beside a 20-inch 5.56 bore:
  - **Port at:** 180 mm gives 2.6 N s, 330 mm gives 1.7, 480 mm gives 1.3 (past the muzzle: nothing).
  - **Port size:** 1.5 mm gives 1.2 N s, 3.5 mm gives 2.1.
  - **Piston size** and **Gas stroke** (how far it moves before the gas escapes) push harder as they grow.
  - **Push angle** turns the push off straight back.
- **Tuned against real guns:** an AR-15-like setup gives its 300 g carrier 1.7 N s (5.8 m/s), and an AK-like one gives its 430 g piston and carrier 5.7 m/s. Real ones run at about 5 to 6 m/s.
- The gas only arrives once the bullet passes the port, weakens as the bullet goes down the bore, dies away after it leaves, and thins out as the piston moves.
- **Give the piston a spring** to bring it back: the gun then counts as self-loading on the bench and in the reliability test. The breech still has to be locked and unlocked by what you draw.
- The **gas port** shows on the bore in the designer, with a line to the part it pushes. On the bench, the panel shows what the gas gave the piston on the last shot.
- No example gun uses gas yet.

### Open bolt
- **Firing > Fire control > Open bolt** (built-in fire control): the sear holds the bolt or slide back, open. The trigger lets it go; it strips a round, chambers it and fires it as it closes.
- In **semi** it's caught again on the way back. In **full-auto** it keeps running while you hold the trigger, and is caught when you let go. Burst works too.
- **Sear catches at:** how far open it's held. Set it to 0 for just far enough back to pick up the next round. A bolt that doesn't come back that far after a shot stays closed; the reliability test calls that a failure to cock. Rack it to cock it again.
- The gun starts held open with the chamber empty. The bench shows *bolt held open on the sear*, *bolt running* or *bolt closed*.
- **Drawn parts:** a firing pin welded into the bolt face now fires the round when the bolt slams home, so you can also build an open bolt with your own sear.
- Tested on the long-recoil example made open bolt: in semi, one shot per pull and the bolt held open; in full-auto, it fires while the trigger is held. 20 of 20 rounds in the reliability test, both ways.

### Fixes
- **Barrels sat a little off their bore,** across the gun. To stop overlapping faces flickering, each part was nudged sideways by 0.04 mm per place in the parts list, so a barrel added late to a big gun sat most of a millimetre off. Round parts are no longer nudged, and the nudge for the rest is now capped at 0.12 mm.

## 0.3.5-alpha

### A better mannequin
- **The Pose mannequin is rebuilt:** a shaped torso in a shirt, a head with a nose and ear defenders, a neck, and arms that taper like real arms (short sleeves, bare forearms) instead of grey tubes and balls.

### Lining up the sights
- **A long red line of sight** runs from the aiming eye straight along the gun, far out past the muzzle. Move the body (or the hands) until it passes over your sights.
- **On the firing range, aiming now puts your eye exactly where you posed it** in the Aim hold, so sights you lined up in Pose line up on the range too. (Unposed guns still look just over the top of the gun.)

### Moving the shoulder
- **The shoulder pocket moves:** with *Stock in the shoulder* on, drag the orange **Shoulder** dot, or set *Shoulder forward / down / across* in the Body section. Each hold (aim, hip, lowered) has its own.
- **Put the shoulder on the butt** moves the pocket onto the butt wherever it is, keeping the eye where it is: line the eye up with the sights first, then press it.

### Animations
- **Longer than 2 seconds:** set **Timeline** under the time slider (up to 60 s).
- **Move the gun itself in an animation:** each key has *The gun at this key*: forward, up, right, muzzle up, turn and roll, about the firing hand. The hands go with it, and the gun eases back to the hold at the end. Use it to lift a gun to look at it, or tip it to see into the port during a reload.
- **Add a key here** makes a key at the slider's moment without dragging a hand.
- **Inspect (I):** on the firing range, I plays your Inspect animation, or, with none, a plain look over the gun (brought up, turned, rolled to show the other side). On the bench, I plays your Inspect animation. Rebindable in Settings.

### Barrels
- **Dragging barrel corners is smooth again:** while you edit, a barrel shows without its bore and cuts and rebuilds them 0.6 s after you stop (a rebuild took about 50 ms every frame; it now takes 0.1 ms while dragging).
- **The bore sits in the middle of the barrel** (it was slightly off centre).
- **Rifling turns:** set how many *Turns* the rifling makes along the barrel. The panel says whether that spins the bullet fast enough: good, marginal, or too slow (it tumbles). On the range, a bullet spun too slowly goes wide and slows down; a marginal one groups wider; shot from a rifled barrel spreads more.
- Rifling is drawn as spiral grooves down the bore, and a chambered round points down the bore.
- Carving along a round part's axis snaps onto the axis.

### Fixes
- **Hand-loading a held-open single shot** (the 9 mm carbine): loading a round with the bolt held open no longer flicks it straight out again. R loads it, then your bolt release (1) closes the bolt and it fires.

## 0.3.4-alpha

### Buttons and levers you bind to keys
- **Why a control could do nothing:** every control is pushed one way, its *Push direction*, and it started at 180 degrees (backward), like pulling a trigger. A button that slides down (a bolt or slide release, a magazine catch) can't move backward, so holding its key did nothing.
- **A button now points the way its track goes:** make a part a Button and, if it already has a track, its push direction is set along it. Under Push direction, *Push along its track* does the same at any time.
- **Push direction says which way, in words** (90 degrees *down*, 180 *back*, and so on), and its tip explains it. The arrow on the part in the designer shows it too.
- **The bench tells you when a pressed control won't move:** hold its key and if it hasn't moved after a moment, a message names the part and its push direction, and suggests what may hold it (a stop, a catch or a spring stronger than the finger force).
- A control on a **Fixed** part now gets a warning: fixed parts can't move when pressed.
- Tested: a button on a forward track, pushed backward, moves 0.2 mm; pushed along its track it slides the full 4 mm.

## 0.3.3-alpha

- **Fixed: the pause menu on the firing range.** Its buttons couldn't be clicked: while paused, the mouse was put back in the middle of the screen every frame, so every click landed there. Now Esc opens the menu and every button works: Resume, Tutorials, Settings, **Leave the range** (it says so now, instead of "Main menu") and Quit.
- Esc closes the pause menu again (anywhere in the game, the same press can no longer open and close it at once).
- Clicking Resume no longer fires the gun, and the view doesn't jump when the mouse is taken back for aiming.

## 0.3.2-alpha

### Thickness corner by corner
- **Give any corner its own thickness:** select a part, pick a corner (or several, with Shift-click or a box), and set **Thickness here** in the Shape section. The part tapers evenly from corner to corner, so different thicknesses make wedges, tapers and stranger shapes.
- **Across** moves the middle of the picked corners sideways across the gun, to lean or bend a part in depth.
- It's real in the physics: parts collide by the tapered shape. Tested: a corner thinned to 4 mm on a 20 mm block narrows the part toward it, front and back.
- It works with the corner dragging in the Faces tool (it's the same shaping in depth), and *Straight through again* puts the part back to one thickness. Not for round or tilted parts; edges between corners stay straight.

## 0.3.1-alpha

- **The OAB Foundry logo** is now the launch splash: the studio's own logo on black, fading in and out over about three seconds and drawing slightly closer as it does. A key or a click still skips it.

## 0.3.0-alpha

### The firing range
- **Firing range** on the main menu is open. Choose where to shoot (the practice range, the map in your map editor, or a saved map), then which gun: your sandbox design, an example, or a saved blueprint.
- **Your gun in your hands, working for real.** It's the same simulation as the test bench: the parts move, rounds feed and extract, cases fly out, and a gun that jams on the bench jams here.
- **Controls:** left mouse fires, right mouse aims, R reloads (and racks a round in if the gun was empty), B works the action (your *Work the action* animation, or one made from your parts), M and your control keys as on the bench. WASD, Shift to sprint, C crouch, Z prone, Q/E lean, Esc for the menu.
- **Aiming** uses your pose: the eye where you posed it, looking over the top of the gun. Guns are sighted in at 25 m (held in one hand) or 100 m (against the shoulder).
- **Real shots:** each bullet, or each pellet from a shotshell, flies from the muzzle along the bore at the cartridge's speed, dropping with gravity and slowed by the air, and leaves a mark where it lands. The practice range has paper targets that score rings (*Hit: 9 at 15 m*) and steel plates that ring.
- **Recoil and weight:** the kick comes from the cartridge's push against the gun's weight, and is stronger in one hand than in the shoulder. A heavy gun comes up to aim more slowly and trails behind when you turn.
- Limits for now: no hands or arms are drawn in first person, the gun can poke through walls, and spent cases vanish soon after they fly out.

### Discord
- A **Discord** button on the main menu opens the invite to the community server.

### Opening blueprints
- **Open** now opens a window: your saved blueprints (newest first, with a search box) and the examples. Pick one to see what it is (parts, cartridge, how it's held, when it was saved), then **Open**, **Rename** or **Delete** it (Delete asks first). Double-click opens straight away.

### Tutorials
- **The building tools**: one big lesson replacing the five small ones (drawing, carving, depth, joints, springs). It goes through every tool in turn: Select, Rectangle, Polygon, Circle, Barrel, corners and edges, rounding, the part's settings, round parts, finishes, Faces, shaping in depth, Knife, Mirror, Measure, Carve, Engrave, Pin, Weld, Track, Spring, copying and the parts library.
- **Posing and animations**: a new lesson on Pose mode, the three holds, the fingers, and recording animations: keys, gripping parts, magazine moments, playing them on the gun, and using them with R and B.
- The test bench lesson ends with a pointer to the firing range.

## 0.2.20-alpha

### Gun finishes
- **Three real gun finishes are built into the game:** *Stained wood*, *Black polymer (stippled)* and *Blued steel*. They're always in a part's **Surface** list under *Gun finishes*, above your own pictures. They were made from samples of real firearm finishes, and their edges are blended so they repeat without a seam.
- Picking one sets the part's colour to white, so the finish shows in its true colours, and sets a natural size for the pattern. Pick a colour afterwards to tint it.

### Engraving pen (new Engrave tool, under Shape)
- **Draw on any part:** pick the Engrave tool, click a part to pick it, then draw on it with the mouse, like scrollwork or a signature. It works on any face (sides, top, ends, curved parts): turn the view to reach it.
- **Write text:** switch to *Text*, type it in the panel, and click where it goes; a faint preview follows the mouse first. It's written in single-line engraving letters: capitals, figures and the usual signs (small letters become capitals). Choose the letter height and turn it to any angle.
- **Erase:** click a line or a word to remove it. *Clear this part's engravings* removes them all.
- Line width, and what shows in the cut: bare metal, dark, gold inlay, white or red fill, or your own colour.
- Engravings stay on their part: they go with it when you move, turn, flip or mirror it, and they ride along on the test bench (a slide's markings move with the slide). Reshaping the part leaves them where they are. A copy made for the other side of the gun starts without them.
- They're for looks only: they never change how the gun works.

## 0.2.19-alpha

- **The studio is OAB Foundry:** the launch splash now reads *OAB Foundry* (it said *One Armed Bandit Games*). The developer stays *The One Armed Bandit*, as in the license agreement.
- The game's file on Windows (right-click *gunsmith3d.exe* > Properties > Details) shows *OAB Foundry* as the company, and the copyright as *The One Armed Bandit*.

## 0.2.18-alpha

### Spare magazines don't pile up
- **At most 6 magazines lie out on the bench at once.** A new one past that clears away the oldest one lying out, never the one in the gun or in your hand.
- **Magazines left alone are cleared away:** a magazine out of the gun that nobody touches for 20 seconds goes, full or empty. Before, only empty ones went (after 30 seconds), so full spares piled up for good. Picking one up starts its time again.
- Both are in **Settings > Test bench > Spare magazines** (1 to 20 lying out; 10 seconds to 2 minutes).
- Measured: every magazine lying out adds physics work each frame. On the blowback pistol it takes 4.8 ms a frame with 6 spares, 6.1 ms with 30 and 8.3 ms with 60, before drawing them.

## 0.2.17-alpha

- **The license agreement is now the real one** (*Gunsmith3D – Build and Shoot*, The One Armed Bandit, effective November 3, 2026), word for word. On screen its section headings are bold, its lists have bullets and its dividers are lines. It's also in *EULA.txt* next to the game.
- Players who already agreed to the earlier placeholder aren't asked again.

## 0.2.16-alpha

- **The license agreement is asked only once:** after a player agrees, they're never asked again, even when the agreement's text changes in a later version.

## 0.2.15-alpha

### At launch
- **Studio splash:** the game opens on *One Armed Bandit Games*, fading in and out over about three seconds. A key or a click skips it.
- **License agreement:** then, before the main menu, the End User License Agreement. Tick *I have read and agree*, then *I agree* to go on; *Decline* closes the game. It's asked once: the game remembers which agreement you agreed to, and asks again only when its text changes.
- The agreement is a temporary placeholder for now (a work in progress, no warranty, no liability, and not real engineering). The full one will replace it. The text is also in *EULA.txt* next to the game.

## 0.2.14-alpha

### Pick first, then move: everywhere
- **Every point needs a click before it moves:** a part's corners and edges, a joint's points (spring ends, track and slot points, pins, magazine well points), a magazine's round path points, the breech face and muzzle. The first click only picks it (it shows highlighted, and its numbers show in the panel); press on it again and drag to move it. Shift-click still adds corners to the selection.
- **Faces tool:** click a part, then click a face or corner to pick it, then drag it.
- **Pose mode:** the hand, butt and body dots and the fingertips are picked with one click and dragged with the next.
- **Map editor:** click a brush or a thing to select it, then drag it; a face's square is picked before it resizes.
- Shift-dragging an edge to pull out a step now only adds its new corners once the mouse really moves.

## 0.2.13-alpha

### No more moving things by accident (designer)
- **Click to select, then drag to move,** for everything: parts (as before), and now spring ends, tracks and their slot points, pins, magazine wells, and the breech face and muzzle markers. The first click only picks it (a breech face or muzzle gets a yellow ring); press on it again and drag to move it.
- **Faces tool:** the first click on a part selects it; then drag its faces or corners.
- **A small dead zone:** a press only becomes a drag once the mouse has moved a few pixels, so a click with a slight wobble never nudges a part, corner, face or handle.

## 0.2.12-alpha

### A more mobile hand (Test bench > Pose)
- **Drag a fingertip anywhere** and the digit follows the mouse: all its joints move together to get the tip there, within what a real hand can do. Dragging over the palm brings the thumb down onto the palm; drag it onto a fingertip to make an "OK" sign. **Shift-drag** still just curls it, as before.
- **The thumb swings across the palm** (new *Across the palm* setting under Fingers): it comes round in front of the palm and turns as it goes, so its pad meets the fingers' pads. Tested: the thumb can touch the tip of every finger, the little finger's too.
- **Real joint ranges:** each joint stops where a real one does. A finger's base joint bends from -25 to 95 degrees, its middle joint from 0 to 110. The thumb's root goes from -20 to 55 and its knuckle from -15 to 70. Its spread goes from -20 to 70, and it swings up to 100 across the palm. The fields in the panel keep to these ranges too.
- Animations blend the thumb's swing from key to key. Hands posed before keep their pose: they just have no swing across the palm.

## 0.2.11-alpha

### A real thumb
- **The thumb is built like a real one:** its first bone starts down by the wrist, beside the index finger's, and lies in the ball of the thumb; only its two short bones stand free. Before, it came out of the palm as three equal pieces, like a long fifth finger.
- **It turns the way a thumb does:** its nail faces sideways and it curls across the palm toward the little finger, so it closes against the fingers instead of folding down like them. *Spread* opens it out into an L.
- The ball of the thumb is fat at the wrist and narrows to its knuckle, with a web of skin to the index finger.
- **Holding a pistol grip,** the thumb now wraps round to the far side of the frame, above the fingers, as on a real grip, instead of lying along the near side like a long finger.
- In the finger panel, the thumb's joints are named *Root (by the wrist)*, *Knuckle* and *Tip joint*.
- Hands you posed before keep their bends; the thumb just looks and curls like a thumb now.

## 0.2.10-alpha

### Shaping parts from any view
- **Corners drag in the plane you're looking at**, not only from the side: look from the **top** and a corner moves forward, back and in depth; from the **front or back end** it moves up, down and in depth; from the side, as before. So the top of a part can be a different shape from its bottom: from above, pull the top corners in and leave the bottom ones where they are.
- Where corners sit on top of each other on screen (looking straight down, a top corner hides the bottom one), the one nearest you is picked.
- Z while dragging still moves a corner in depth from any view.

## 0.2.9-alpha

### Parts shaped in depth (Faces tool)
- **A different shape on the front and the back of a part:** with the Faces tool, the selected part shows its corners on both faces: **squares** on the front face, **circles** on the back. Drag one on its own and only that face changes shape; the sides between the faces follow as flat slopes. So a block can be tall at the front and low at the back, a grip can taper, a slide can be bevelled along its top.
- **Hold Z** while dragging a corner to move it in depth (deeper or shallower) instead of up, down, forward and back.
- The **Shape** section of the panel shows the dragged corner's X, Y and Z to type exact numbers, and **Straight through again** undoes all of it.
- **It's real in the physics:** the part collides by its true shape at every depth. Tested: a part pushed at a block that's tall at the front and low at the back stops against it at the front, and passes over it at the back.
- Adding or removing corners keeps the shape; turning the part turns it; mirrors across the gun swap its front and back.
- Limits: on a shaped part corners are sharp and edges straight (rounded corners come back when you make it straight again; *Chamfer* still works). Tilted and round (turned) parts can't be shaped this way yet. An older version of the game opens such a part straight through.
- The example guns behave exactly as before (same results to the last digit; each fires 20 of 20 with no jams).

## 0.2.8-alpha

### Working the action
- **Work the action** (new key **B** on the bench, and a button in the bench panel): a hand works the bolt, slide, lever or break-open, through the physics. With no animation recorded, it's worked out from your parts the way the reliability test works them: the hand takes the part marked *worked by hand* (or the part that carries the breech face), turns it if it turns about the bore, draws it all the way back, and brings it home (a part with a spring that shuts it is let go at the back); a part hinged to the frame is swung open and shut. Nothing is special-cased for any kind of gun: a bolt nobody has drawn before gets worked the same way.
- The firing hand works a part that turns (its handle is on that side); the support hand works the rest.
- Tested on every example: fired, then worked by hand, each has a fresh round in (the bolt turned up 90 degrees and back down), at a brisk hand's pace (a bolt in about 1.8 seconds).
- **Your own:** *Work the action* is a new animation slot. *Start from the automatic one* fills it with those keys to change as you like.

### Animations
- **Turning a bolt in your keys:** when a hand grips a part that turns about the bore, its key gets *Turns it* and *Turned* (degrees, 0 closed). The turn eases from key to key.
- **They follow the gun:** a gripping hand waits for its part to catch up (a slide still running back, a bolt still turning) before the animation moves on, up to a second; a part that's stopped (at its stop, or stuck) doesn't hold it up. The hand stays on the part as it moves.

## 0.2.7-alpha

### Hand animations (Test bench > Pose > Animations)
- **Record animations with keyframes:** *Reload*, *Reload (empty)*, *Inspect*, *Clear a jam*, and one for each control (a magazine catch, a safety, any lever or button). Tick *Edit an animation*, pick one, move the time slider and drag a hand: a key is made there. The hands start and end in the aiming hold and move smoothly through your keys (a curve through the points, not straight jumps); their fingers blend from key to key.
- **Hands work the real gun:** tick *grips its part* on a key and from there that hand holds the part it's on (a slide, a bolt handle, a catch) and moves it through the physics, until a later key lets go. So an animation can only do what the gun really allows: a slide pulled back too short won't chamber a round.
- **Magazine moments:** a key can *drop* the magazine or put a *fresh one in*, so a reload works without animating the magazine itself.
- **Preview** plays the hands alone; **Play on the gun** runs it for real. On the bench, **R** plays your *Reload* (or *Reload (empty)* when the gun is empty) and a control's key plays its animation. Anything not animated just happens, as before: nobody has to animate anything.
- Tested: a reload on the blowback pistol (drop the empty magazine, fresh one in, the support hand racks the slide) leaves it loaded and firing, whether the gun was empty or still loaded.
- Fixed on the way: a live round racked out slowly by hand used to drop onto the magazine's top round and shove it down into the magazine, so the slide closed on nothing (a failure to feed). It now lands on it, as empty cases already did.

## 0.2.6-alpha

### Fixes
- **Bullets and cases were see-through.** Rounds were drawn inside out: only their inside surfaces showed, so from most angles you looked straight into a hollow bullet. They're solid now (cartridges, cases and shotgun shells).

## 0.2.5-alpha

### Magazines anywhere
- **Magazine position** (a fitted magazine's panel): *Below*, *On top*, *Left side* or *Right side*.
- **On top:** the magazine feeds downward. The spring pushes rounds out of the magazine whichever way it's turned, the round still points at the muzzle, and a feed ramp tips its nose down into the chamber instead of up. Tested by turning the whole blowback pistol upside down: it feeds and fires 50 rounds (3 failures to eject: its ejection port is now underneath, and an odd case falls back in).
- **Left or right side** (like a Sten): the magazine sticks out across the gun with its rounds stacked sideways. This is a simplified treatment, because parts only move in the side view: the side view sees just its mouth, where the top round lies in the bolt's path. The breech face strips it forward as usual; anything riding over it pushes it back into the magazine sideways, and it pops out again behind. Released, the magazine slides out sideways and drops once clear; a new one slides in. Tested on the blowback pistol with its magazine moved to either side: 50 of 50, no jams, 6 reloads. Cut an opening in the receiver wall for it (Carve), or it goes through the wall.
- **Extractor** (Firing tab, with physical rounds): which edge of the rim the claw grips, *Top*, *Bottom* or *Automatic* (the edge away from the magazine: the top, unless the magazine is on top). It used to always be the top, so a gun with its magazine on top could never throw its cases out.
- Every example behaves exactly as before.

## 0.2.4-alpha

### Springs
- **Coil springs no longer fold in half.** A spring with nothing inside it (no guide rod) used to count as buckled once it was squeezed a quarter of the way and was longer than four times its width: it was drawn as two straight halves meeting in a sharp kink, and its push suddenly dropped to a third.
- Now it follows the spring makers' standard rule (EN 13906-1, ends seated flat): a spring up to about five times as long as it is wide never buckles; a longer one buckles after a squeeze that depends on how slim it is (about 40% for six widths long, about 12% for ten).
- A buckled spring still pushes: from the point it buckles it just gets much softer. It's drawn bowed out in a smooth arc (orange), still a proper coil, by up to two coil widths.
- The spring's panel says how far it can be squeezed before it buckles, and turns red when it's drawn past that.
- The examples' springs are unchanged (the long ones have guide rods). The blowback pistol with its guide rod taken out still runs: 50 fired, 1 failure to eject.

## 0.2.3-alpha

### Designer
- **Faces tool** (on the left, top of Shape): point at any face of any part, from any side (front, back, top, bottom, the ends) and it lights up. Drag to push or pull it: a side wall moves out or in, the front or back face makes the part thicker or thinner. An arrow shows which way is out; a face that looks straight at you comes out as you move the mouse up.
- **Extrude, like Sprocket:** point at a face and press **E**, move the mouse to draw it out, click to finish (right-click or Esc cancels). A side wall (top, bottom, an end) gets two new corners and grows a step. The front or back face grows a new piece out of it, welded on, as deep as you pull it: reshape its outline afterwards for bosses, ribs and steps. E also works in the Select tool on the selected part, and Shift-drag extrudes in the Faces tool.
- **Handles from either side:** corners and edge handles now sit on whichever face is toward you, so a part can be shaped from behind as well as from the front.
- **Live mirror:** *Copy to the other side* and the Mirror tool now make a linked pair. Change either one and the other follows as you drag: shape, cuts, depth, thickness, tilt and look (how each moves and what it's joined to stay its own). The part's panel shows its partner, *Select the other*, and *Unlink*.
- **Up to 1024 corners a part** (was 32). The physics now only looks at the edges near each touching point, so detailed parts cost little: a frame or slide drawn with 1024 corners runs as fast as before, and even every slide and frame part of a pistol at 1024 corners runs about 2x slower rather than 57x. The examples behave exactly as before.

### Fixes
- The hint line at the bottom of the designer read past the end of its list with the Barrel and Measure tools: it could show garbage or crash. Every tool has its hint now.

## 0.2.2-alpha

Playtester bugs fixed, and the first batch of editor ideas from playtesting.

### Designer
- **Merge, Keep overlap, Cut away** (a part's panel, *Combine with another part*): pick another part, then merge the two into one outline, keep only where they overlap, or cut the other's outline out of this one. The other part is used up unless you tick *Keep the other part*. Corners land exactly where they should (the two outlines' own corners and the points where their edges cross) and rounded corners stay rounded, so a mechanism keeps working: the examples' sears, triggers, slide walls and frames all go through it and still fire 50 rounds without a jam. A merge takes the depth of both parts together, and the game tells you when they were at different depths. A cut that would only leave a hole in the middle says so (an outline can't have holes: use Carve). Ctrl+Z undoes it.
- **Chamfer** (Shape section, under Round corners): cuts corners off flat by the amount you set, back along each edge: all corners, or only the ones you've selected.
- **Copy and paste between guns:** Ctrl+C copies the selected part with its welded piece and the joints between them; Ctrl+V pastes it, in this gun or another one (it goes through the system clipboard, so even between two copies of the game). Also *Copy* in the part's panel.
- **My parts:** *Save to my parts* in a part's panel keeps it (with its welded piece) in your own library, in *user/parts* in the game folder. **Parts** in the top bar drops any of them into the gun you're working on. Share them by sending the files.
- **Measure tool** (on the left, under Mirror): drag between two points for the length, how far across and up, and the angle. It snaps to corners and joints, and the line stays until you measure again.
- **Position X and Y** for a whole part (in its panel), alongside Z: type where its middle is, and its welded piece moves with it.
- **A better dressed workbench:** ammo boxes, a few loose casings, a gun mount under the gun, gun oil cans and a magazine rack.

### Fixes (from playtesting)
- **Magazines no longer fall out after a while.** After about 200 reloads the bench filled up with dropped magazines and no new one could go in. Now the oldest clutter on the bench (empty cases, then dropped magazines, then loose rounds) is cleared away to make room.
- **Changing a magazine's capacity no longer turns it over.** A magazine whose well pointed upward (a negative drop-out travel in older versions, or the well's end dragged above its start) flipped over to feed from the top. Now it only turns when you set its *Well angle* (180 for a magazine on top, on purpose).
- **Dragging a corner far out:** a drag can no longer throw a corner kilometres away (or snap it back to the middle) when the view looks along the drawing plane, and parts stay within 5 m.
- **Crash reports (Windows):** if the game ever crashes it says so and leaves a report in the game folder under *user/crashes* (a short text file and a .dmp). Send both and the exact spot can be found.

## 0.2.1-alpha

The editor and the test bench are worked out (0.1.0-dev, builds dev1 to dev25). Alpha 0.2 adds barrels, rotation in any axis, and first-person shooting.

### Designer
- **New** in the top bar, next to Open: start a new design (Undo brings back what you had).
- **Select first, move second:** the first click on a part only selects it. Drag a part that's already selected to move it.
- **Parts inside other parts:** click a selected part again (without dragging) to select the next part behind it under the cursor, and again for the one behind that. The first click tells you how many are there. (The Outline tab lists every part too.)
- **A workbench for scale:** the gun now sits on a wooden bench in the designer, with a **steel ruler** in front of it (marked in mm with cm numbers, or in 1/16" with inch numbers) and a hammer, a screwdriver and a mug for a sense of real size. Switch it off in the background (palette) menu or Settings > Designer.

### Barrels
- **The Barrel tool** (on the left, under Rectangle): drag from the breech end to the muzzle. You get a turned barrel, thicker over the chamber, with a **chamber cut for its cartridge** at the breech end and a **bore** right through to the muzzle (real holes you can look into).
- In the barrel's panel: **Chambered for** (any cartridge, yours too), **Rifled** or **Smoothbore**, the rifling's **twist** (1 turn in so many inches) and **grooves** (cut into the bore, so you can see them at the muzzle), and *Swap breech and muzzle*. Shotshells start smoothbore. What rifling does to accuracy comes with the firing range.
- **Barrels set the firing system:** each barrel's chamber mouth and muzzle come from the barrel itself, so there's nothing to place. Firing lists the barrels; pick what closes each one's breech. Several barrels make several chambers, fired in turn or all at once.
- **Each barrel can take its own cartridge**: its chamber, its rounds and its recoil follow that cartridge. A magazine feeds the first barrel.
- Guns without barrel parts (all the examples, and anything saved before) keep their placed breech face and muzzle, and work as before.

### Turn and tilt parts
- In a part's panel: **Turn (Z)** turns it in the side view (by 90 or 15 degrees, or any angle you type), with its cuts and whatever is pinned or attached to it; a welded piece turns together.
- **Tilt X** and **Tilt Y** lean it out of the side view (X about the gun's length, Y about the upright), up to 85 degrees. The physics slices the tilted shape through its depth, so it collides as it's drawn. For now a tilted part's own cuts show but don't collide, and its corners are edited as drawn, before the tilt.

## 0.1.0-dev (dev1 to dev25)

### Editor (Build mode)
- **Tidier tracks:** a track's path is no longer drawn on the bench, and in the designer it's faint unless it belongs to what you've selected (slots in moving parts used to draw as long rods sticking out of the gun).
- **New lesson: Tube magazines and lifters**, on the pump-action example.
- **Physical tube feeding:** with physical rounds, a tube magazine's spring pushes each round out of its mouth, head first, as a real round. Whatever you draw takes it from there: a lifter raising it to the bore, a cartridge stop holding the next one back. A part in the way stops it, and a tube spring too weak for how fast the gun is worked fails to feed. Older blueprints' tubes keep the simple rule (the setting is *Rounds leave* in the Magazine section).
- **New example: pump-action carbine** (.45, tube magazine): a fore-end and action bar with free travel, an action lock, a fork lifter driven by a slot in the bar, guides and an ejector, all drawn parts. 50 rounds in the reliability test, no jams.
- **"Worked by hand" control:** mark the part a shooter grabs to work the action (a pump's fore-end, a charging handle). The reliability test works the gun by it.
- **Action lock:** a catch joint can *hold it closed*: the held part can't be blown back past its catch point until the release part has been drawn back far enough against it. It catches again when it comes home.
- Reliability test: a hand-worked gun that closes on an empty chamber with rounds still in the magazine now counts as a failure to feed (it used to keep pulling the trigger on nothing).
- **Your own textures:** put pictures (.png, .jpg, .bmp, .tga) in *user/textures*, use *Add a picture...*, or drag them onto the game window. Gun parts get a *Surface* section with the picture and its size (the part colour tints it; white shows it as it is). In the map editor, your pictures come after the built-in materials on the Textures tab; maps save them by file name.
- **Your files in one place:** blueprints save to *user/guns* and maps to *user/maps* in the game folder. Files in the old *blueprints* and *maps* folders are moved over the first time the game starts.
- **Ctrl+S** saves the gun from anywhere (designer or bench), named after the design unless you typed a name or opened a saved one.
- **Pins** have a *Diameter*.
- **Welding reworked:** a weld is no longer a joint at all. Pick *Weld*, click one part, then another: they become one solid piece and nothing is added to the gun (no dot, no entry in the joints list). Dragging any part of a welded piece moves all of it, the part panel says what it's one piece with and has *Unweld this part*, and the Outline marks welded parts. Older blueprints' weld joints load as welded pieces (a part welded to the ground becomes fixed), and behave the same.
- **Round parts:** tick *Round* on any part and its outline is spun around its middle line, like bar stock turned on a lathe: a rectangle becomes a round bar or barrel, steps become shoulders. *Sides* turns it down to flats instead (4 is the bar as drawn, 6 a hex, 8 an octagon), *Turned to* rotates the shape about its axis (a square at 45 is a diamond), and *Sweep* makes a wedge, like a locking lug, pointing any way round. *Axis* picks level, upright or along the part. It's real for the physics too: parts collide with the round shape, not a box, and the weight follows.
- **Naming parts:** the name of the part under the cursor shows in the view (and on the bench, with what dragging it does). In the Outline, click a part to pick it out without leaving the list, and double-click to rename it. The name box says "Name this part".
- **Slow motion moved to the bench:** speed and slow motion after each shot are in a *Speed* section on the test bench panel instead of Settings.
- Fixed: the Carve tool's Depth and the part's Depth clashed and showed a "conflicting ID" error box.
- **Tutorials brought up to date:** a new *Carving in 3D* lesson (draw a block, cut it from the side and the top, change a cut, cut right through; every step has *Do it for me*). *Drawing and shaping* now covers extruding edges, the 32-corner limit and typing exact numbers, and points to Carve instead of using the knife for notches. *Feeding and magazines* explains removable and built-in magazines and round paths.
- **Corner limit:** a part can have at most 32 corners, and edge splits have a short cooldown, so hammering *Split all edges* or the edge diamonds can no longer pile up thousands of corners and stall the game. *Split all edges* near the limit splits the longest edges first. The Shape section shows the count, and a part saved with more gets a *Simplify to 32 corners* button.
- **Carving in 3D:** a new Carve tool cuts circles, half circles, rectangles and triangles into any face of a part, to any depth or right through, at any angle. Cuts change how parts collide (an ejector can run in a groove cut in the bolt) and how much they weigh. Each part lists its cuts, and each can be resized, re-aimed, duplicated or removed.
- **Tracks in two clicks:** click the part that should slide, then where it slides to. Hold Shift to add bends. While drawing, the view names the part that slides and the part holding the slot, and a selected part is picked first when parts overlap.
- **Type exact numbers everywhere:** click a number field without dragging to type a value, or double-click (or Ctrl+click) a slider.
- Parts are drawn as polygons, rectangles or circles in side view and extruded to their thickness. Corners can be rounded and edges bowed, and the physics uses the curved outline.
- Sprocket-style shaping:
  - Drag vertices, Shift-click or box-select several and move them together, or type exact coordinates.
  - Drag an edge's diamond to move it, Shift-drag to extrude it.
  - The knife cuts parts into separate pieces. Mirror makes a reflected copy. Flip, duplicate (Ctrl+D) and split all edges are on the part.
  - Split one edge in half: right-click or double-click its diamond, or use *Split edge*. A bowed edge splits on its curve and keeps its shape.
  - *Smoothness* (0-100%) rounds a part's front and back edges for grips, stocks and dehorned slides. It's for looks only.
  - The tools moved to a labelled rail down the left of the view, grouped as Draw, Shape and Join, with icons only in short windows. Undo and redo sit in the top bar, and redo is new (Ctrl+Y or Ctrl+Shift+Z).
  - Arrow keys nudge (Shift for ten times the step). The snap step can be set from off to 5 mm.
- Joints: pin, weld, track (cam slots, rails, bushings), helical cam, locking lugs, catch, and magazine well.
- Springs draw much faster: each one is a single mesh that is reshaped in place, one draw call instead of about 110. On the example pistols that cuts the scene from about 625 draw calls a frame to about 70. Coils now show their real number of turns with a closed coil at each end, the wire stays round and smooth as it compresses, and springs sit at the depth of the part they push instead of on the centre line.
- Springs: coil springs need a guide rod past four diameters or they buckle, and go solid at their solid height. Leaf springs suit tight spaces.
- Controls: buttons, levers and triggers bound to keys. A trigger must actually travel before the gun fires, and a magazine catch can be released by a drawn button.
- Collision layers (A, B, C, and combinations) decide which parts touch.

### Test bench (Test mode)
- Real-time simulation at 8 kHz. Grab and drag any moving part to rack slides, work bolts and pull magazines.
- Each shot drops into slow motion briefly. There's a motion trace, ejected cases, muzzle smoke and synthesised sound.
- Loose rounds are physical objects. Drag them into an open action and close it to chamber them. Opening a loaded action ejects the live round onto the bench, where you can pick it up again. Hand-loaded designs start with rounds on the bench, and L adds more.
- Bolt handles are dragged directly: one drag lifts and draws the bolt, limited by hand strength. The end-view dial is gone.
- Magazines drop free, latch when pushed home, and spare magazines can be put on the bench. Single shots load by hand.
- Fire control is either built in or drawn. Feeding, the bolt and extraction are always real parts.
  - **Built in:** no hammer or striker parts, but the action must open a set distance to cock it again. It has semi, full-auto and burst modes, optional double action and a lock time. The bench shows whether it's cocked.
  - **Drawn parts:** the round fires when your striker or firing pin hits the primer fast enough.
  - The reliability test reports a *failure to cock*, and now also works for built-in designs that have a drawn trigger.
- Magazines and cleanup on the bench:
  - Load a magazine one round at a time by dragging a loose round onto it.
  - T (or *Top up magazines*) fills them all.
  - Spent cases are cleared after 10 seconds on the bench, and empty dropped magazines after 30 seconds untouched.
- Feed lips and magazine spring settings on magazines:
  - Lip height: too low and the breech rides over the rim.
  - Spring strength: new top rounds rise from the stack under the spring, so a weak spring causes failures to feed in fast actions. With a 30% spring, the blowback example jams 23 times in 40 rounds and the bolt action never does.
  - Single- or double-position feed for double-stack magazines:
    - Single position feeds every round from the centre, but the taper costs about 20% of the spring.
    - Double position alternates sides. Each round enters the chamber at a sideways angle, which only becomes a problem for short, fat rounds.
  - The defaults are unchanged and feed cleanly.
- Magazines of any shape:
  - Any part can be a **removable** or a **built-in** magazine. Built-in ones (internal boxes, tubes) are loaded in place, by hand or topped up, and the reliability test refills them in place.
  - **Round path:** draw the path rounds follow inside the magazine. They sit side by side (a box) or nose to tail (a tube), and the top round is fed from its first point.
  - **Insertion path:** a removable magazine's well can have bends and a tilt at each point, for magazines that rock in, and the magazine follows it in and out.
  - A selected magazine stays see-through, so you can see its rounds.
- Long sessions no longer run out of room. Every fired round used to take a new slot until the bench stopped feeding: after about 95 shots, a false failure to feed. Removed rounds, cases and magazines now free their slot.

### Tutorials
- **Build your first gun**, a lesson that walks from a blank frame to a working single-shot: barrel, heavy bolt, track, firing system, hand loading and ejector. Firing blows the bolt open and throws the case, and you load the next round by hand and push the bolt shut. Each step recognises your own drawing, and *Do it for me* makes the piece if you're stuck.
- The reliability test now pushes a breech home by hand when no spring closes it (a straight-pull bolt, a sliding breech). It used to just let go, so such guns never reloaded.
- Guided lessons, from the main menu or the graduation-cap button. They cover the camera, drawing and shaping parts, depth and collisions, joints, springs, breech and cartridge, feeding, extraction and ejection, fire control, locking and operating systems, the bench, reliability testing, and the map editor.
- Each lesson opens an example and walks through it in short steps:
  - A glowing outline points at the button or setting each step is about.
  - Steps about a part select it in the view.
  - A step moves on by itself once you've done what it asks.
  - Progress dots show where you are. You can go back or skip, and finished lessons are remembered.

### Ammo designer
- Bullet shapes:
  - spitzer, round nose, flat nose, hollow point, wadcutter, semi-wadcutter, round ball
  - **custom**: drag the outline's corners in the preview
- Shape options: a flat tip, a boat tail, and how deep the bullet is seated.
- The shape is the round's physical outline, so it can change how a gun feeds.
- *Weight from shape* (as jacketed lead), and an estimated ballistic coefficient.
- Built-in cartridges now have real shapes: round noses for 9 mm, .380 and .45, spitzers for 5.56, boat-tail spitzers for the 7.62s. Older blueprints keep the classic shape.
- **Kinds of round:** centrefire, rimfire, shotshell and caseless.
  - **Shotshells:** a coloured hull on a brass head (set how high the brass goes), crimped shut. Load shot (pellet size and count; the weight comes from the lead) or a slug. A fired hull opens at the crimp.
  - **Rimfire:** the priming is in the rim, so a drawn firing pin has to hit the rim's edge. A centre-striking gun just clicks.
  - **Caseless:** the round is a block of propellant that burns away. Nothing is left to extract.
  - **Several bullets per round** for any cartridge. Recoil and energy count the whole payload.
  - New built-in loads: 12 gauge 00 buck, slug and birdshot, .22 LR, and a 6 mm caseless round.
- **Pump-action shotgun example:** the carbine's action redrawn for 12 gauge buckshot, six in the tube. 50 shells, no jams.
- **Several chambers per gun:** Firing > Chambers > *Add a chamber*. Each one has its own breech face and muzzle, on any part, and can be closed by any part. They all take the same cartridge; a magazine feeds the first.
  - *Fires:* one per pull, in turn (a double), or all at once (a volley gun; the recoil adds up).
  - The bench reliability test loads every chamber, fires them all, then reloads.
- **Over-under derringer example:** two barrels in a block that tips up on a hinge at the top of the standing breech, in .41 rimfire. Tip it up and the empties drop out. 50 rounds, no jams.
- Hinged actions on the bench: the reliability test swings a hinged part marked *worked by hand* open about its pin (tip-ups, break actions), instead of pulling it straight back.
- Extraction: a chamber that swings more than 25 degrees away from its breech face slips the case off the extractor hook, so the chamber carries it (or drops it). A case that never really left the chamber (the action only stirred) no longer counts as a failure to eject.
- New cartridge: .41 Short (rimfire).
- **Belts:** a magazine can be *moved by a pawl* instead of its spring (Inspect > Magazine > Moved by). Choose the part that works it and its stroke. Each time that part travels the stroke and comes back, it pushes the belt on one round into the tray. A round still in the tray stops the belt, and a pawl that can't travel the full stroke never moves it (the gun fires once, then fails to feed). The belt hangs out of the side of the gun.
- **Belt-fed blowback example:** the blowback pistol's action fed from a 50-round belt, its slide working as the pawl. 50 rounds, no jams; with a 36 mm stroke (more than the slide travels) it fails to feed after one shot.
- **Clips** (Magazine > Loaded with): stripper clips (reloading adds one clip at a time) or an en-bloc clip (only a full clip goes in, so no topping up; the empty clip pings out after the last round).
- Removed an out-of-date note in the magazine panel that said tubes only feed the simple way.
- Fix: an action lock now catches before anything else moves, so a heavy shot can't shove the parts linked to the bolt. (The pump carbine's fore-end no longer twitches back when it fires.)

### Hands with fingers
- In Pose mode each hand is now a real **hand skeleton**: a palm, a thumb and four fingers with three joints each. Every joint bends and each digit can spread.
  - Open a hand's **Fingers** section to pick a preset (wrapped round, finger on the trigger, finger off the trigger, open, fist) and set each joint exactly. **Zoom to this hand** brings the camera in close.
  - In the view, click a hand to show its fingertips, click a fingertip to pick that digit, and drag up or down to curl it.
  - The bones have names (thumb_01 ... pinky_03, palm_index ...), each with a start, an end and an up direction: the framework a modelled hand will attach to. Finger poses save with the gun.
  - The firing hand now starts with its finger curled onto the trigger.

### Views and coordinates
- **Orthographic from any angle:** the cube button in the top bar opens a View menu. Switch *Orthographic* on and turn the view any way you like (no perspective, for lining things up). Or look straight at the right side, left side, top, bottom, front or back.
  - Keys: **V** side view (again: back to 3D); number pad **5** orthographic on/off, **1** front, **3** side, **7** top, with **Ctrl** for the opposite side.
  - Orbiting no longer drops you out of the flat view.
- **X, Y and Z everywhere:** a part's offset across the gun is now **Z (offset)**. A cut's position is **X, Y, Z** (its section is open by default). The pose's eye is Eye X, Eye Y, Eye Z. **Y is shown with + up** (it used to show + down for corners); only the numbers shown change, not your saved guns.

### Pose (how it's held)
- **Pose mode on the Test bench** (the Pose button in the top bar). A plain upper-body mannequin stands with the gun:
  - drag the **firing hand**, the **support hand** and the **stock's butt** onto any part, and drag the dot at the end of each green line to turn it. Hand styles: pistol grip, rifle wrist, fore-end, vertical grip.
  - pose three holds, **Aim**, **Hip** and **Lowered**: drag the dot over the head to move the body, or set the eye's position, how far the body is turned, and how far the muzzle is lowered. Unposed holds are worked out from the gun.
  - the arms bend to reach the hands and **turn red if they can't**, saying how far short they are. A shoulder pocket shows whether the butt is in the shoulder.
  - A lowered gun pivots on its butt (or on the firing hand).
- This replaces the grip markers in the designer. Guns saved with grips (dev22, dev23) keep them as their pose's hands and butt. The designer now just says how the gun is held.
- These poses are what first-person mode will use.

### Designer
- Fix: with the Carve tool on and a part's cut selected, the two sets of shape buttons clashed (the "conflicting ID" error box).
- **Axis lock while dragging:** press **X** (side to side), **Y** (up and down) or **Z** (depth: move the mouse up and down) while dragging a part to keep it to that axis. Press the same key again to free it. X and Y also work when dragging corners. A coloured guide shows the lock.

### Interface
- **Save, Save as and Open are in the top bar.** Open lists your blueprints and the examples. The right panel no longer has a File tab: it's only for changing the gun (Inspect, Outline, Firing).
- **Interface scale** is now in Settings > Interface, as Auto or 75-200%. Auto sizes it to your screen: 100% at 1080p, 125% at 1440p, 175% at 4K. **Ctrl +** and **Ctrl -** change it anywhere. A scale you had already set is kept.
- Sizes can't go below zero any more (thickness stops at 0.5 mm; diameters, lengths, weights, springs, damping and so on at 0). Positions, depth and lip height can still go either way.

### Where it's held
- Mark where the gun is held: **firing hand** (pistol grip or rifle wrist), **support hand** (fore-end or vertical grip) and **shoulder** (the stock's butt). Place them from Inspect (with nothing selected) or a part's *Held here* section. Each is a green line where the fingers wrap, with a hand-sized zone in 3D; drag its middle to move it and its end to turn it.
- The designer says whether the gun is held with one hand or two. These markers are where the first-person hands and shoulder will go.
- All the examples have them.

### Example polish
- **Bolt-action rifle:** a longer, gentler feed ramp (13 mm instead of 10). The bolt used to kick rounds into the chamber about 25 degrees nose-up, and working it by hand jammed with most bullet shapes. Now every shape and nose length feeds: 40 of 40 combinations, up from 16.
- **Tilting-barrel pistol:** the ejector sits 1.25 mm further forward. Racking a loaded pistol now throws the live round out in 26 of 30 shape and nose-length combinations, up from 17. Before, it often tipped too little and rode back into the chamber.
- All four examples fire 50 rounds of the reliability test without a jam, using the new bullet shapes.

### Map editor and first person
- **Map editor** on the main menu: build ranges out of brushes, early-2000s Radiant style.
  - Tools: box, ramp, cylinder and stairs, plus move, resize by dragging faces, clip, make hollow, turn, mirror, duplicate, and undo/redo.
  - Each face gets one of 18 materials, with its own scale and offset. The textures are generated by the game, so there are no image files.
  - Map settings for sun, sky and fog.
  - A 3D fly camera and a top-down view.
  - Maps save as plain JSON in `maps/`, free to share and edit, with an autosave.
- **Walk the map in first person (F5):** a floating camera with a body that collides with the map. It walks, sprints, jumps, steps up kerbs and stairs, crouches, goes prone and leans, and stays crouched under low ceilings.
  - New rebindable controls and mouse settings (sensitivity, invert, field of view).
- **Practice range,** a built-in starter map: covered firing line, seven lanes, paper targets at 7, 15 and 25 m, steel plates at 50 and 75 m, and a berm at 100 m.

### Menus and settings
- **Main menu:**
  - Sandbox (the designer) and Test bench, which takes your sandbox design, an example or a saved blueprint.
  - Settings and Quit.
  - Career and Firing range are shown greyed out for later.
  - Your last design turns slowly behind it.
- **Pause menu on Esc:** resume, settings, main menu, quit.
- **Settings, saved between sessions:**
  - display: window mode, resolution, monitor, vsync, frame cap, anti-aliasing, interface scale
  - audio volumes
  - Metric or Imperial units
  - how much statistics detail to show
  - tooltips, hints, colour-blind colours
  - designer camera and autosave
  - bench speed and slow motion
  - fully rebindable keys
- **Designer panel rebuilt:**
  - four tabs: Inspect, Outline, Firing, File
  - grouped settings that fold away, with labels on the left
  - numbers you drag to scrub or double-click to type
  - a part filter in the outline
- **Removed:** copy-as-text and paste-from-clipboard (designs stay in the game), and the old written build guide.
- **Workspace backgrounds:** Blueprint (the default), Drafting paper, Dark workshop, Daylight studio (the old sky and studded baseplate) or any solid colour. Pick one from the palette button in the top bar or in Settings > Display.
  - The designer draws a crisp drafting grid behind the parts: 1, 10 and 50 mm lines, or 0.1, 0.5 and 1 inch in Imperial. Finer lines fade in as you zoom closer, and it can be turned off.
  - The test bench gets a matching floor that fades into the background, with a steel stand.
- **Better shading:** highlights on parts and a soft fill light. Rounded edges now look round instead of faceted. Brass and copper shine, springs are steel coloured, and see-through parts are outlined in a colour that reads on the chosen background.
- **3D view:** labels use the interface font, the how-to line is one quiet strip at the bottom, and joints that aren't part of your selection are faint.
- **Quieter interface:**
  - a new dark theme with one accent colour, and the Inter typeface
  - an icon toolbar with tooltips
  - the bench shows the gun's state in one line (Ready, Chamber empty, Jammed...), with more detail only if you ask for it in Settings

### Physical parts everywhere
- Parts have depth (a position across the gun and a thickness) and only touch where they overlap. A cutaway view (C) shows inside.
- Welded pieces become one rigid assembly. Gravity acts on every part, and the frame reports felt recoil (impulse and peak force).
- Rotating bolts lock with real lugs against real shoulders. A lug welded to the bolt swings round with it, with no unlock-angle rule.
- Physical feeding:
  - The magazine holds its top round under the lips, and the breech face strips it over the feed ramp.
  - It enters the chamber only if it arrives straight.
  - The extractor pulls the case out by the rim. The rim can slide a little up and down the breech face, so a tilting barrel can drop away under it.
  - The case swings out when it hits the ejector you drew, and flies sideways through the port you cut.
- Malfunctions emerge from the geometry:
  - failure to feed, failure to eject, stovepipe, double feed, failure to return to battery and light strike
  - each with advice on the usual cause, a toast and a sound
  - clear them by hand: rack the slide, or pull the stuck case out
- **Reliability test:** fires your design 25 to 200 times with varying ammunition power, action friction and grip, clears every jam the way a shooter would, and reports the jam rate and the kinds of jam. It runs in the background.
- The simulation is about twice as fast. It now keeps up with real time on the example guns.

### Cartridges and magazines
- Built-in cartridges: 9x19mm, .380 ACP, .45 ACP, 5.56x45mm, 7.62x39mm and 7.62x54mmR. The cartridge designer saves your own, and recoil comes from the bullet and powder gas.
- Procedural magazine maker: capacity, single or double stack, curve and wall thickness, with the magazine well following the shape.
- Magazines are optional: single shots and internal supplies work too.

### Fixes
- The single-shot rifle could only be loaded with a hidden shortcut, so pressing fire just clicked on an empty chamber. Loading is now done by hand with real rounds.
- A round the breech closes on again after a short stroke is chambered again, instead of being left on the extractor.
- A trigger return spring that went over centre at full pull no longer holds the trigger back.

### Examples
- Rebuilt from real parts, with no rules standing in for mechanisms:
  - **Blowback pistol** (.380). Striker fire control with a sear, trigger link and connector ramp, so holding the trigger fires once and letting it out resets it.
  - **Tilting-barrel pistol** (9 mm). A Browning cam lock: the barrel locks into the ejection port, recoils 2 mm locked, then a cross pin in its cam slot pulls it down off the slide.
  - **Bolt-action rifle** (5.56 mm). A two-lug turn bolt, a cock-on-close striker, a fixed ejector in a bolt slot, and a 5-round magazine.
  - **Single-shot rifle:** the same action, loaded by hand.
- Chauchat-style long recoil (still simplified) and a blank frame. The older simplified examples remain in the code for tests.

### Program
- Windows is the only release build. On Linux, run the .exe with Wine-GE or Proton-GE. The physics core and its tests still build natively on Linux, since they need no graphics.
- Blueprints are JSON, with autosave and named saves. Each blueprint records the version that saved it.
- The version appears in the window title, the toolbar, `gunsmith3d --version`, and on Windows in the .exe's Properties.
- Renamed from Action Lab 3D to Gunsmith3D. The old autosave is picked up automatically.
- Source split into layers (core, app, ui) so each part can be worked on separately.
