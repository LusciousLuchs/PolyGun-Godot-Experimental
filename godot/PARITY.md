# Godot build: feature parity with the raylib build

The Godot build (shown as version ...GDT, "Godot testing") is replacing the raylib build one screen at a time.
This list is every screen and feature of the raylib build, and where the Godot build stands on each.
[x] = done and checked against the raylib build with screenshots; [~] = partly; [ ] = not started.

## Test bench (stage 1)

### Running the gun
- [x] Physics: the same core simulation (`sim::run`), with the 14 ms budget and the runaway failsafe
- [x] Fire (Space, button), the trigger held, double action, open bolt, burst and auto by the selector
- [x] Reload (R): magazines, stripper clips, revolver cylinders, hand loading, muzzle loading (powder, ball, cap)
- [x] Work the action (B), inspect (I), slide release / lock back (K), selector (J), magazine release (M)
- [x] New magazine (N), loose round (L), top up (T), restart (Backspace), pause (P), your controls (1-4)
- [x] Animations from the blueprint (reload, work action, inspect, control slots, random versions)
- [x] Energy weapons: charge, heat, cut-out, battery swap, shots on the bench
- [x] Slow motion on shots, speed, hand strength
- [x] Sounds: the recorded shots and actions, synthesised clicks and energy sounds
- [x] Mouse: drag any moving part, bolt handles, rounds, magazines; Shift-drag / wheel across the gun
- [x] Reliability test (any number of rounds) and Test it by hand
- [~] Cheats (auto feed, brute force): reported when on, but no switch for them yet (Settings is stage 5)

### Drawing
- [x] The test bunker (room, table, vise, firing hole, lights, shadows) and the camera kept inside it
- [x] Parts with their cuts, holes, hollows, turned parts, 3D meshes, depth shaping, leaned parts
- [x] Outlines (dark, see-through ink, hover highlight), feature edges on rounded / sculpted parts
- [x] X-ray (X), Cutaway (C), see-through parts brighter under the mouse
- [x] View menu: right/left side, top, bottom, front, back, orthographic; Fit (F)
- [x] Finishes (all built-in pictures and the player's own), relief and parallax, rust and grime
- [x] Engravings, ammo counters (every counter setting), glowing parts, hot barrels
- [x] Bolt handles, lugs, pins (all head kinds, several parts), springs (coils), spring guide rods, rifling
- [x] Rounds: loose, chambered (every chamber, revolver cylinders), in magazines (paths, fitted, boxes, belts with links)
- [x] Rocket and finned-round fins, explosive warheads, painted rounds, shotshell hulls (opened once fired)
- [x] Percussion nipples, caps, ramrod; muzzle flash and its light; smoke puffs; thrown cases
- [x] Magazine round counts, the tip under the mouse, the hint line
- [x] Stripper clips (0.10.20): the clip seated in its guides, rounds stripped down one at a time, the empty clip thrown onto the table
- [ ] Attachments fitted to the gun (needs the fitting bench)
- [ ] Bench shadows' strength and ambient occlusion tuned to match (close, not measured exactly)

### Not on the bench yet
- [ ] mm / inch switch (the bench shows almost no lengths)
- [ ] Pose mode (hands, body, holds, fingers) and the animation editor / "made for you" animations
- [ ] Wiggle mode
- [ ] Attachments (fitting bench, loadouts)

## Later stages

- [ ] Stage 2, the designer: Build mode, every tool (push/pull, move, rotate, scale, block, outline, circle, barrel,
      holes, measure, pin, track, spring, weld, 3D vertices, knife, mirror, engrave, rail, mount), selection modes,
      layers, history, reference pictures, the side panel's tabs (Part, Look, Operation, Parts, Layers, Attachment,
      Energy), the cartridge designer and 3D round designer, the attachment designer, tutorials
- [ ] Stage 3: the firing range (moving, aiming, optics, NPCs, props, tripods, radios, day and night),
      the level editor, NPC editor, character maker
- [ ] Stage 4: career mode (both kinds), the shop on foot, the counter and paperwork, manufacturing minigames
- [ ] Stage 5: main menu, settings, About, What's new, report a problem, updater, installer;
      then releases switch to the Godot build
