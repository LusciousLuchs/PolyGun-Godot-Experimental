# PolyGun on Godot, stage 0: the test bench. The gun, its physics and its rounds come from the game's own core
# through the PolyGunBench node (the plug-in in bin/); this script sets the scene, the camera, the buttons and sounds.
extends Node3D

var bench: PolyGunBench
var cam: Camera3D
var target := Vector3.ZERO
var yaw := 0.35          # radians round the gun (0: from its right side)
var pitch := -0.18
var dist := 0.6
var orbiting := false
var panning := false
var status: Label
var toast: Label
var toast_t := 0.0
var title: Label
var file_dialog: FileDialog
var players: Array[AudioStreamPlayer] = []
var next_player := 0
var table: MeshInstance3D
var speed_slider: HSlider
var fire_btn_held := false
var release_btn_held := false

# screenshot runs: --example key | --blueprint file, --frames n, --shot file.png, --fire-at frame, --cam yaw,pitch
var args := {}
var frame := 0
var bang_frame := -1

func _ready() -> void:
	_read_args()
	_make_world()
	bench = PolyGunBench.new()
	bench.name = "Bench"
	add_child(bench)
	bench.fired.connect(_on_fired)
	bench.action.connect(_on_action)
	bench.message.connect(_say)
	_make_ui()
	for i in 10:
		var p := AudioStreamPlayer.new()
		add_child(p)
		players.append(p)
	if args.has("example"):
		_open_result(bench.load_example(args["example"]))
	elif args.has("blueprint"):
		_open_result(bench.load_blueprint(args["blueprint"]))
	else:
		_open_result(bench.load_example("blank"))
		_say("Open a blueprint to put it on the bench.")
	if args.has("speed"):
		bench.set_speed(float(args["speed"]))
		speed_slider.value = float(args["speed"])
	if args.has("cam"):
		var c: PackedStringArray = String(args["cam"]).split(",")
		yaw = float(c[0]); pitch = float(c[1])

func _read_args() -> void:
	var a := OS.get_cmdline_user_args()
	var i := 0
	while i < a.size():
		var k := a[i]
		if k.begins_with("--"):
			var key := k.substr(2)
			if i + 1 < a.size() and not a[i + 1].begins_with("--"):
				args[key] = a[i + 1]; i += 1
			else:
				args[key] = true
		i += 1

# ---------------------------------------------------------------- the room
func _make_world() -> void:
	var env := Environment.new()
	var sky := Sky.new()
	var sm := ProceduralSkyMaterial.new()
	sm.sky_top_color = Color(0.32, 0.42, 0.56)
	sm.sky_horizon_color = Color(0.62, 0.66, 0.72)
	sm.ground_horizon_color = Color(0.45, 0.43, 0.40)
	sm.ground_bottom_color = Color(0.18, 0.17, 0.16)
	sky.sky_material = sm
	env.background_mode = Environment.BG_SKY
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.ambient_light_energy = 0.8
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_AGX
	env.tonemap_exposure = 1.0
	env.ssao_enabled = true
	env.ssao_radius = 0.02
	env.ssao_intensity = 1.6
	env.glow_enabled = true
	env.glow_intensity = 0.35
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var sun := DirectionalLight3D.new()
	sun.rotation = Vector3(deg_to_rad(-55), deg_to_rad(28), 0)
	sun.light_energy = 1.6
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 4.0
	sun.shadow_blur = 1.5
	add_child(sun)
	var fill := DirectionalLight3D.new()
	fill.rotation = Vector3(deg_to_rad(-20), deg_to_rad(200), 0)
	fill.light_energy = 0.35
	add_child(fill)

	cam = Camera3D.new()
	cam.near = 0.005
	cam.far = 200
	cam.fov = 40
	add_child(cam)

	table = MeshInstance3D.new()   # the bench top, set under the gun once one is loaded
	var bm := BoxMesh.new()
	bm.size = Vector3(2.4, 0.06, 1.2)
	table.mesh = bm
	var tm := StandardMaterial3D.new()
	tm.albedo_color = Color(0.36, 0.27, 0.19)
	tm.roughness = 0.75
	table.material_override = tm
	add_child(table)
	var floor := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(30, 30)
	floor.mesh = pm
	var fm := StandardMaterial3D.new()
	fm.albedo_color = Color(0.3, 0.3, 0.32)
	fm.roughness = 0.9
	floor.material_override = fm
	floor.position.y = -0.9
	add_child(floor)

func _fit_view() -> void:
	var b: AABB = bench.gun_bounds()
	target = b.get_center()
	dist = max(0.25, b.size.length() * 1.5)
	table.position = Vector3(target.x, b.position.y - 0.004 - 0.03, target.z)

# ---------------------------------------------------------------- buttons
func _make_ui() -> void:
	var layer := CanvasLayer.new()
	add_child(layer)
	var panel := PanelContainer.new()
	panel.position = Vector2(12, 12)
	var sb := StyleBoxFlat.new()
	sb.bg_color = Color(0.08, 0.09, 0.11, 0.86)
	sb.border_color = Color(0.93, 0.48, 0.13)
	sb.border_width_left = 3
	sb.content_margin_left = 12; sb.content_margin_right = 12; sb.content_margin_top = 10; sb.content_margin_bottom = 10
	panel.add_theme_stylebox_override("panel", sb)
	layer.add_child(panel)
	var col := VBoxContainer.new()
	col.add_theme_constant_override("separation", 6)
	panel.add_child(col)
	var head := Label.new()
	head.text = "POLYGUN  ·  TEST BENCH  (Godot)"
	head.add_theme_color_override("font_color", Color(0.93, 0.48, 0.13))
	col.add_child(head)
	title = Label.new()
	col.add_child(title)

	var row1 := HBoxContainer.new()
	col.add_child(row1)
	_button(row1, "Open a blueprint...", _open_dialog)
	_button(row1, "Restart", func(): bench.restart(); _say("Fresh and loaded."))
	_button(row1, "Pause", func(): bench.set_running(not bench.is_running()))
	if args.has("dev"):   # the examples are kept for testing only (they aren't offered to players)
		var ex := OptionButton.new()
		ex.add_item("Example...")
		for k in bench.example_keys():
			ex.add_item(k)
		ex.item_selected.connect(func(i): if i > 0: _open_result(bench.load_example(ex.get_item_text(i))))
		row1.add_child(ex)

	var row2 := HBoxContainer.new()
	col.add_child(row2)
	var fire := _button(row2, "Fire (Space)", func(): pass)
	fire.button_down.connect(func(): fire_btn_held = true)
	fire.button_up.connect(func(): fire_btn_held = false)
	_button(row2, "Reload (R)", func(): _say(bench.reload()))
	_button(row2, "Work the action (B)", func(): _say(bench.work_action()))
	var rel := _button(row2, "Magazine out (M)", func(): pass)
	rel.button_down.connect(func(): release_btn_held = true)
	rel.button_up.connect(func(): release_btn_held = false)

	var row3 := HBoxContainer.new()
	col.add_child(row3)
	var sl := Label.new()
	sl.text = "Speed"
	row3.add_child(sl)
	var speed := HSlider.new()
	speed_slider = speed
	speed.min_value = 0.02; speed.max_value = 1.0; speed.step = 0.01; speed.value = 1.0
	speed.custom_minimum_size = Vector2(180, 0)
	speed.value_changed.connect(func(v): bench.set_speed(v))
	row3.add_child(speed)

	status = Label.new()
	col.add_child(status)
	var keys := Label.new()
	keys.text = "Right mouse: turn  ·  Middle: pan  ·  Wheel: zoom  ·  F: fit  ·  X: x-ray  ·  K: slide release  ·  P: pause  ·  Backspace: restart"
	keys.add_theme_color_override("font_color", Color(0.6, 0.62, 0.66))
	keys.add_theme_font_size_override("font_size", 12)
	col.add_child(keys)

	toast = Label.new()
	toast.anchor_left = 0.5; toast.anchor_right = 0.5; toast.anchor_top = 1; toast.anchor_bottom = 1
	toast.offset_top = -60; toast.offset_left = -400; toast.offset_right = 400
	toast.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	toast.autowrap_mode = TextServer.AUTOWRAP_WORD
	toast.add_theme_font_size_override("font_size", 16)
	toast.add_theme_color_override("font_outline_color", Color.BLACK)
	toast.add_theme_constant_override("outline_size", 4)
	layer.add_child(toast)

	file_dialog = FileDialog.new()
	file_dialog.file_mode = FileDialog.FILE_MODE_OPEN_FILE
	file_dialog.access = FileDialog.ACCESS_FILESYSTEM
	file_dialog.filters = PackedStringArray(["*.json ; Blueprints"])
	file_dialog.use_native_dialog = true
	file_dialog.title = "Open a blueprint"
	var bp := OS.get_system_dir(OS.SYSTEM_DIR_DOCUMENTS).path_join("OAB Foundry/Gunsmith/User/Blueprints")
	if DirAccess.dir_exists_absolute(bp):
		file_dialog.current_dir = bp
	file_dialog.file_selected.connect(func(p): _open_result(bench.load_blueprint(p)))
	layer.add_child(file_dialog)

func _button(parent: Control, text: String, f: Callable) -> Button:
	var b := Button.new()
	b.text = text
	b.focus_mode = Control.FOCUS_NONE
	b.pressed.connect(f)
	parent.add_child(b)
	return b

func _open_dialog() -> void:
	file_dialog.popup_centered(Vector2i(900, 600))

func _open_result(err: String) -> void:
	if err != "":
		_say(err)
		return
	title.text = bench.design_name() if bench.design_name() != "" else "(unnamed)"
	_fit_view()

func _say(t: String) -> void:
	if t == "":
		return
	toast.text = t
	toast_t = 4.0

# ---------------------------------------------------------------- sounds: the game's own recordings
func _play(set_name: String, gain: float, pitch_k: float) -> void:
	if gain <= 0.01:
		return
	var bytes: PackedByteArray = bench.sound(set_name)
	if bytes.is_empty():
		return
	var s := AudioStreamOggVorbis.load_from_buffer(bytes)
	var p := players[next_player]
	next_player = (next_player + 1) % players.size()
	p.stream = s
	p.volume_db = linear_to_db(gain)
	p.pitch_scale = pitch_k * randf_range(0.97, 1.03)
	p.play()

func _on_fired() -> void:
	if bang_frame < 0:
		bang_frame = frame
	var m: Dictionary = bench.shot_mix()
	_play("pistol", m["pistol_gain"], m["pistol_pitch"])
	_play("rifle", m["rifle_gain"], m["rifle_pitch"])
	_play("crack", m["crack_gain"], 1.0)

func _on_action(what: String, _mass: float) -> void:
	if what == "chambered":
		_play("slide_fwd", 0.5, 1.0)
	elif what == "eject":
		_play("slide_back", 0.35, 1.0)

# ---------------------------------------------------------------- input and the frame
func _unhandled_input(e: InputEvent) -> void:
	if e is InputEventMouseButton:
		var mb := e as InputEventMouseButton
		if mb.button_index == MOUSE_BUTTON_RIGHT: orbiting = mb.pressed
		elif mb.button_index == MOUSE_BUTTON_MIDDLE: panning = mb.pressed
		elif mb.button_index == MOUSE_BUTTON_WHEEL_UP and mb.pressed: dist *= 0.9
		elif mb.button_index == MOUSE_BUTTON_WHEEL_DOWN and mb.pressed: dist *= 1.1
	elif e is InputEventMouseMotion:
		var mm := e as InputEventMouseMotion
		if orbiting:
			yaw -= mm.relative.x * 0.006
			pitch = clamp(pitch - mm.relative.y * 0.006, -1.5, 1.5)
		elif panning:
			var b := cam.global_transform.basis
			target += (-b.x * mm.relative.x + b.y * mm.relative.y) * dist * 0.0015
	elif e is InputEventKey and e.pressed and not e.echo:
		match (e as InputEventKey).keycode:
			KEY_R: _say(bench.reload())
			KEY_B: _say(bench.work_action())
			KEY_P: bench.set_running(not bench.is_running())
			KEY_BACKSPACE: bench.restart()
			KEY_F: _fit_view()
			KEY_X:
				bench.set_xray(not bench.get_xray())
				_say("X-ray on: see-through parts show what's inside." if bench.get_xray() else "X-ray off.")

func _process(delta: float) -> void:
	frame += 1
	var firing := Input.is_key_pressed(KEY_SPACE) or fire_btn_held
	var hold := int(ceil(3.0 / max(0.02, bench.get_speed())))   # a tap lasts 3 frames of game time, also in slow motion
	if args.has("fire-at"):
		var f0 := int(args["fire-at"])
		var per := int(args.get("period", "12"))
		firing = (frame >= f0 and frame < f0 + hold) or (args.has("auto") and frame >= f0 and (frame / per) % 2 == 0)
	if args.has("steps"):   # "60:fire,120:work,200:reload": one action at each frame (screenshot runs)
		for st in String(args["steps"]).split(","):
			var kv := st.split(":")
			var f := int(kv[0])
			if kv[1] == "fire" and frame >= f and frame < f + hold: firing = true
			elif kv[1] == "work" and frame == f: _say(bench.work_action())
			elif kv[1] == "reload" and frame == f: _say(bench.reload())
			elif kv[1] == "pause" and frame == f: bench.set_running(false)
	bench.set_trigger(firing)
	bench.set_mag_release(Input.is_key_pressed(KEY_M) or release_btn_held)
	bench.set_slide_release(Input.is_key_pressed(KEY_K))
	var off := Vector3(sin(yaw) * cos(pitch), -sin(pitch), cos(yaw) * cos(pitch)) * dist
	cam.position = target + off
	cam.look_at(target, Vector3.UP)
	status.text = bench.status_text()
	toast_t -= delta
	toast.modulate.a = clamp(toast_t, 0.0, 1.0)
	var done := args.has("frames") and frame >= int(args["frames"])
	if args.has("after-bang") and bang_frame >= 0 and frame >= bang_frame + int(args["after-bang"]):   # (a picture n frames after the first shot)
		done = true
	if done:
		print(bench.status_text())
		if args.has("shot"):
			var img := get_viewport().get_texture().get_image()
			img.save_png(String(args["shot"]))
		get_tree().quit()
