# Backlog

Bugs and ideas from playtesters, kept here so nothing gets lost. Newest at the top of each list.

## The owner's roadmap (set after 0.10.0)

- **Alpha 10 (0.10.x): finalize the gun editor.** Only refining: make it less clunky, no new systems.
- **Alpha 11: the NPC editor, the character editor and the level editor.**
- **Alpha 12: polishing career mode.**
- **Alpha 13: polishing Neon.**
- **Alpha 14: new modes**, such as wave defense, and custom maps, so people can actually fight things.
- **Alpha 15: multiplayer.**

## The owner's to-do list (0.9.33)

- **Neon City map needs refinement** (the neon alley and shop).
- [x] **Test fire: bullets and magazines can't be moved side to side.** Done in 0.9.35 (Shift-drag or the wheel on the bench).
- [x] **Side-to-side motion of bolt pieces or actions isn't possible** (sliding across done in 0.9.35; turning across still to do), because pins can only point sideways (across the gun). Ties in with the physics' side-view limit: needs a simplified treatment, like side magazines.
- [x] **Pins can't be configured visually** (0.9.34) and show as unsightly bits: give them a look (diameter, length, head, colour, hidden) and handles in the view.
- [x] **Shaping should be easier** in general (0.10.6: corners snap to other parts with their edge lengths and angles shown, Level / Upright / Even for picked corners; more to come).
- [x] **Springs: their own configurable guide rods** (0.9.34), and easier to set up when they're inside a gun (hard to reach and pick there now).
- **Recoilless launchers.**
- **Rocket-propelled weapons.**
- **Cannons.**
- **Muzzle loaders** (see also *Muzzle loaders with lead balls* below): powder, wad and ball loaded from the muzzle, rammed down with a ramrod (a drawn part or a hand animation); ignition by flintlock, percussion cap or matchlock (pan, frizzen, nipple); loose powder charge as a setting with real effect; slow reloading on the range.
- [x] **Tutorials for working weapon systems** (0.10.6: six lessons under *Working actions*, each step with Do it for me): blowback, short recoil, long recoil, bolt action, gas operated, gas operated with a rotating bolt.
- **A more advanced 3D cartridge designer** (not replacing the 2D one) for making new round types. Also in the ammunition list below.
- [x] **Pins that hold any number of parts** (0.9.37).
- **A better way to make moving parts in the editor** (the owner's, after a toggle-lock lever action was unstable; the owner wants all five):
  1. [x] Joints as real handles in the view: drag a pin's pivot, a slot's ends; hover shows what it holds. (hover labels 0.9.38; 0.10.6: points snap to corners and other joints, a picked slot moves or turns as a whole)
  2. [x] (0.10.0: *Wiggle* on the top bar, the bench's physics in the designer's room) Try it while building: a wiggle mode in the designer, drag any moving part and it moves as its joints allow, no bench.
  3. [x] (0.9.38: *Pin it to...*) A *How it moves* picker per part, including "turns on a pin on another moving part" (linkages), that sets up the joints.
  4. [x] (0.10.0: Parts > Ready-made mechanisms) Mechanism helpers: ready-made toggles (two links, three pins), levers, cams to drop in and reshape.
  5. [x] (0.9.38, from the drawing; not yet from the running physics) Tell the player why a mechanism is unstable: parts fighting (a pin and a track disagree), a link pinned twice, nothing stopping a part, parts rubbing that should be clear.

## A futuristic / cyberpunk career (the owner's idea; the Neon career, started 0.9.22: separate careers, the owner's choice)

A second career next to the gunsmith's: a back-alley energy-weapon shop in a neon city, selling the guns made in the energy weapon designer.

- **Customers ask in sci-fi terms**: a plasma rifle "in the 40-watt range", a beam that cuts through a door, a bolt pistol that fits in a coat pocket. Rate each energy weapon in watts (from its damage and rate of fire) so a request can be checked like the gunsmith career's contracts check calibre and energy.
- **A special walk-in (the owner's note)**: a towering, stone-faced man in a black leather jacket and dark glasses who walks in at night and asks, word for word, for "a plasma rifle in the 40-watt range". An original character of our own as a nod to the film scene, not a likeness of any real actor. Ideas: he only comes after dark; if you have nothing in range he says he'll be back, and does; if you sell him one he pays in cash and leaves without a word.
- **The shop**: a neon-lit unit (a property shell made with the Level editor's tools: rain on the street outside, signs, shutters), displays with the guns' own glow, an ammo-counter display wall.
- **Making them**: the manufacturing minigames suit it too (machining a heat sink, winding a coil, charging cells); batteries as stock you buy and sell; internal-power guns cost more to make.
- **Paperwork**: there may be none, or a made-up licence system; the same choices the gunsmith career's counter makes (who you sell to) with sci-fi stakes.
- Done (0.9.22): a separate career picked at the start; energy weapons rated in watts; walk-ins by kind and wattage with no paperwork; power cells and recalibration jobs; the shop at night with neon lights; the tall stranger (he comes back until he gets his plasma rifle). Taxes, staff, reputation, properties and machines carry over unchanged (not answered by the owner yet: kept as the gunsmith career's).
- Still to do: neon contracts (corporations, gangs, private security), a neon property shell and street outside (rain, signs), batteries and cells as their own stock, the stranger's own look beyond the character maker's clothes (a leather jacket), a sci-fi manufacturing twist on the minigames.

## New ammunition and failures (the owner's list, 0.9.24)

- **Muzzle loaders with lead balls**: powder and ball loaded down the barrel (a ramrod as a real part, or a setting), a patched round ball as the projectile.
- **Cap and ball guns**: a percussion cap on a nipple at each chamber (revolvers too: loose powder and a ball per chamber, a cap each), the hammer strikes the cap.
- **Propellant types** (the owner's): black powder (lots of smoke, fouling that builds up shot by shot and makes actions stick, slower and weaker, sparks), smokeless powders of different burn rates (fast pistol powders to slow rifle powders: a different pressure curve along the bore, so a different push on gas ports and actions, muzzle flash and velocity from the same barrel), cordite (stick propellant, hot, wears the bore), and more. Chosen per cartridge in the cartridge designer, with real effects in the physics.
- **Paper cartridges**: powder and ball wrapped in paper, torn or cut open on loading (needle guns, capping breechloaders); leaves no case to extract.
- **A 3D ammunition designer** (NOT a replacement for the existing 2D cartridge designer, which stays): a fuller editor working like the 3D gun editor but for special rounds (case, bullet, sabots, multi-part projectiles, cuts, materials).
- **Case materials**: brass, copper and steel cases with their own friction and spring-back, so extraction behaves differently (steel sticks more, copper swells).
- **Badly designed cartridges are unreliable**: weak or overpressure loads, thin case walls, bad shoulders: misfires, split cases, pierced primers, and an overloaded round can burst.
- **Badly designed guns fail**: a gun should break or blow up when its design can't take the round (a .50 BMG in a straight blowback should not survive): case ruptures, cracked slides and bolts, blown-out chambers, from the pressure and the parts' strength (the bolt's lug strength check, 0.9.8, is the start of this).

## Bugs (from playtesting, 0.2.1-alpha)

- [~] **Crash: dragging a polygon corner too far.** Dragging a corner far enough to make the part very large crashes the game. (Smiffy) Couldn't reproduce (dragged far in side and 3D views, loaded parts kilometres wide, on the designer and the bench). Made safer: a drag can't throw a corner more than 5 m out or to nowhere when the view looks along the drawing plane. Windows crashes now leave a report in user/crashes to send in.
- [x] **Magazines fall out of the gun after a while** on the test bench. (Smiffy) Found: after about 200 reloads the bench was full of dropped magazines and no new one could appear. Now the oldest clutter (cases, dropped magazines, loose rounds) is cleared to make room.
- [x] **Changing a magazine's capacity flips it round** so it feeds from the wrong end (top feeds). (Smiffy) Found: the magazine re-read its direction from its well, and a well whose drop-out end pointed up (a negative drop-out travel in older builds, or its end dragged up) turned it over. Now only the Well angle turns it (180 for a top magazine, on purpose).

## Editor ideas (Maulwurf)

What's there already is noted; the rest is new work.

- [x] **Extrude**: Shift-drag an edge's diamond; the Faces tool and E extrude any face, Sprocket-style (0.2.3).
- [x] **Bevel**: corners can be rounded (Round corners) or cut flat (Chamfer, 0.2.2); front and back edges softened (Smoothness). Still new: a flat bevel on the front and back edges.
- [x] **Boolean**: Merge, Keep overlap and Cut away between two parts (0.2.2). Carve still makes cuts partway in and holes.
- [x] **Mirror and asymmetry**: the Mirror tool and *Copy to the other side* make live mirrors, with Unlink for asymmetry (0.2.3).
- [x] **Coordinates**: X, Y, Z for corners, cuts, and now a whole part's position (0.2.2). Could add them for joints.
- [x] **Merge**: Weld makes parts move as one; Merge makes two parts one outline (0.2.2).
- [x] **Measurements**: the workbench ruler, and the Measure tool (0.2.2).
- [x] **Thickness**: per part, and by dragging the front or back face with the Faces tool (0.2.3).
- [x] **Copy**: Duplicate (Ctrl+D), and Ctrl+C / Ctrl+V between designs (0.2.2).
- [x] **Merge different parts**: see Merge.
- [x] **Save parts across guns** (like Sprocket's structures): *Save to my parts* and **Parts** in the top bar (0.2.2).

## Workbench idea (Smiffy)

- [x] The designer's bench, dressed up: ammo boxes, a few loose shell casings, a gun mount, gun oil cans, a magazine rack (0.2.2).

## Noticed while testing

- **A mirror image of a gun doesn't behave exactly like the original.** The blowback pistol turned upside down, with gravity turned over too, jams about 9 times in 100 against 2 for the original. Found: where a contact point sits exactly as close to two edges of a part, the physics picks the first edge in the part's list, and mirroring a part reverses its list. Worth making that choice independent of the order some day; it doesn't affect any example.
- **The 50-round test is touchy on a knife-edge design.** The tilting pistol's sear, unchanged but with its corners listed from a different starting corner, can give 2 jams in 50 instead of 0. The run is the same every time for the same design, but tiny differences can tip it. A spec sheet should run a few seeds and give a range.

## Shelved

- **The SOG P300 example gun** (the owner's own design: 9 mm, striker fired, tilting barrel, 17-round double stack; a P365 Fuse crossed with a Glock 43): shelved for now, the owner says the design needs some work first.

- **Character models** (0.8.42): the built-in people were rebuilt (sculpted heads, smooth bodies), and modelled characters load from the Models folder (.glb/.gltf with an armature; Models/Shop people for the career's customers and staff). Still to do when the modeller's files arrive: try them (bone names, scale, facing), GPU skinning if crowds get heavy, the models' own animations (walking cycles), hit areas following the model.

- **Signing the Windows build** (so it runs without the blue SmartScreen prompt): not for now. Options when wanted: Microsoft Trusted Signing (about $10 a month, identity checks, US/Canada so far) or a code-signing certificate ($100-400 a year).

## Map editing tools: levels and NPCs (the owner's plan, 0.3.9)

The goal: guns, the places to use them, and things to fight, all made by players. Think a flatscreen H3VR: build any
level and any enemy, from realistic soldiers to things from somewhere else. Under **Map editing tools** on the main
menu: the **Level editor** (the map editor) and the **NPC editor**. The tools are generic; what players build with them
is up to them, and the game's own examples stay original.

- [x] **Menu:** Map editing tools, with Level editor and NPC editor (0.3.9).
- [x] **NPC bodies:** any number of bones, each hanging off another anywhere along it; length, thickness at each end,
  shape (rounded, box, ball), colour; posed by bend, turn and twist or by dragging a bone's end; mirror a limb to the
  other side; weak spots and armour per bone. Starter bodies: human, hound, six-legged crawler, blank. Saved in user/npcs (0.3.9).
- [x] **Fight settings saved with it:** health, speed, attack (up close, with a gun, explodes), damage, reach, sight,
  behaviour (stand, wander, chase, guard), team (0.3.9). Not used yet.
- [x] **NPCs on maps:** the NPC tool in the level editor (which NPC, how many); a map file carries copies of the NPCs it
  uses, installed into user/npcs when it's opened or played; on the range they stand where placed and bullets report
  which bone they hit (0.4.0). Still to do: when they appear (at the start, in waves, by triggers).
- [x] **NPC guns:** Firing > Made for NPCs (rate of fire, shots per pull, spread; no reloading, never runs out, not
  simulated); kept out of the player's gun lists; chosen in the NPC editor (0.4.0); NPCs fire them (0.4.1).
- [x] **Inventory and gun spawners:** carry 4 guns (wheel, G drops, F uses), guns dropped on the ground keep their state;
  the gun spawner stand on any map (0.4.0). Still to do: the dropped gun drawn as itself, not a case; ammo pickups.
- [x] **Groups:** save selected brushes and an object as a group in user/groups; place it again in any map (0.4.0).
  Still to do: spawning groups during play (from a spawner).
- [x] **NPCs alive on the range:** walk (the player's movement, sized to them), go round what's in their way, see the
  player (sight distance, facing, line of sight), hear gunshots (50 m) and alert each other, act on their behaviour,
  attack (melee, explode, or shoot their NPC gun through the same ballistics as the player's) (0.4.1). Path-finding
  over the whole map, upper floors, stairs and drops, a grid per NPC size (0.4.2). Still to do: jumping up onto
  things, doors, NPCs keeping out of each other's way (they can bunch up in one spot), taking cover, attack animations.
- [x] **Getting hit:** bullets hit bones (each bone a capsule), damage by the bullet's energy (weak spots x3, armour),
  death: the NPC falls over stiffly (0.4.1). Still to do: a ragdoll (the bones going limp), bodies cleared after a while.
- [x] **The player can be hurt:** 100 health, a red flash, death and restart; NPC guns' *Damage to you* (0.4.1).
  Still to do: health pickups, healing.
- [ ] **Movement from the pose tools:** walk, run and attack cycles as keyframes on the bones (the animation timeline
  from the hand animations), with automatic leg stepping for any number of legs as a default.
- [ ] **Hands and held guns for NPCs:** a hand on any bone, holding a blueprint the way the player's pose holds it.
- [ ] **Level logic:** waves (rounds of spawns that grow), triggers (walk into an area, open a door), doors, pickups
  (ammo, guns, health), objectives, a score.
- [ ] **Level editor additions:** props and lights, more brush shapes, sounds, sharing maps and NPCs as files.
- [ ] **NPC editor additions:** textures on bones (the same pictures as parts), bones shaped like parts (draw an outline,
  like the gun designer), eyes and glows, sounds.

## Alpha 0.4.20: a better player character (the owner's notes, after attachments stage 4) — done in 0.4.20

- **Fingers**: the character's hands get fingers, three cylinders each, coming from the hand, moved by the poser's finger
  skeleton (the animations already pose them; nothing draws them on the character yet).
- **A simpler character editor**: remove setting a weak spot and an armour level per piece (armour is the armour bar now);
  fewer, plainer controls.
- **Male or female**; a female body has a protruding chest.
- **Hair styles**, **eyes** on the head, a **nose** (a trapezoid will do). Less low-poly overall.
- **Clothing**: long-sleeve shirt, short-sleeve shirt, tank top; long or short pants.
- **Extras**: belt, hat, headphones, glasses.
- The owner may have proper player models made later: keep the character's parts easy to swap for a model.

## Career mode (the owner's plan; stage 1 done in 0.5.0, stages 2-4 in 0.6.0)

- **Stage 2: employees.** Editing is never locked; making guns is what grows. Hire gunsmiths (wage, skill, specialty: machinist, assembler, finisher/QC); each adds working hours, gets better with experience, and sometimes makes a flawed copy (a higher jam rate, so worse reviews). QC test-fires copies and catches flaws. Each needs a workstation (bench, lathe, mill) placed in your workshop, a walkable map built with the level editor's tools; floor space limits how many, then a bigger shop.
- **Stage 3: the storefront.** Walk-in customers at your counter; a background check on each: 99% clean, 1% something wrong: refuse and call the police. Selling anyway: a fine and some reputation (the owner: no harsher consequence, it's a cozy game).
- **Stage 4: bigger business.** Reputation tiers; police and military volume contracts; range demonstrations for big contracts (a course of fire for the customer) on top of the bench test.

## Graphics, engine and time of day (the owner's answers, 0.8.28)

- [ ] **Better graphics.** The look to aim for: Stormworks' vibe (clean low-poly shapes, strong sun and shadows, a lit sky, fog, night lights that matter). Missing today: shadows (lights shine through walls), soft ambient shading in corners, a sky that changes with the time.
- [ ] **Port to the Foundry Engine** (the owner chose: later; graphics improve in the current game for now) (the owner's engine: LusciousLuchs/Foundry-Engine, C++20, Vulkan first, OpenGL fallback, Windows, Linux through Wine). Goal: better graphics and Vulkan. Its plan already includes a raylib-style compat layer so the game ports in steps. As of its first commit it has: a Win32 window and input with raylib's key codes, a Vulkan 1.3 device and swapchain drawing a triangle, and raylib's maths. Still to build before the game can run on it: meshes, textures and shaders through the RHI, the raylib drawing calls the game uses (DrawMesh, lines, spheres, 2D shapes, text), the lighting and shadows, and a Dear ImGui backend. The game's core (physics, designs, career, maps) moves across unchanged.
- [ ] **Day and night on maps.** Each map chooses: a fixed time of day (for its mood) or a real cycle. Career: the clock runs through the business day and stops at 12 when the day is over.

## Radio and browser (the owner's request, 0.8.36)

- [x] **Radios on maps** with spatial sound playing internet radio (MP3 streams; search; paste a link) (0.8.36).
- [ ] **AAC and Ogg stations** (a decoder for each).
- [ ] **In-game browser** for Spotify / YouTube Music logins: Microsoft Edge's engine (WebView2, already on Windows 10/11) as a window over the game. Its sound comes out normally, not from a spot in the world; routing it through a radio needs capturing that window's sound (Windows' per-app loopback) and is untested.

## From the owner (0.8.47)

- [x] **The test for single-shot guns needs fixing** (done 0.8.56: hand loading always pushes the round home): the reliability test handles guns loaded one round at a time badly. Look at how the Runner loads, fires and counts them before changing it.
- [x] **Extended magazines as attachments** (0.10.6): take an existing gun and give it an alternate magazine (longer, more rounds) you fit as an upgrade, like the other attachments, from the fitting bench and crates.
- [x] Career: money before your first gun (ammunition, accessories, cleaning jobs), paperwork help for players who struggle with reading and typing, the counter keeping your progress, cleaner shop screens (0.8.47).
- [x] Level editor: glass for windows, rotation rings on blocks (0.8.47).

## From the owner (0.8.56)

- [x] **Ugly lines on barrels** (0.8.60): a barrel seen from the muzzle shows streaky lines across its turned outside face and diagonal lines inside the bore (the rifling's helical lines and the turned mesh's facets catching the light). Make the bore and a turned part's faces draw clean.
- [x] **Low frame rate on a detailed pistol**: physics about twice as fast in 0.8.57 (straight-sided 3D parts in fewer slices, faster cut checks).

## Next

- **Firing range**: first person, walking the range with your gun, using its poses; weighty handling (inertia, sway, time to aim), holstering, recoil from the bench, live-fire jams from the measured jam rate.
