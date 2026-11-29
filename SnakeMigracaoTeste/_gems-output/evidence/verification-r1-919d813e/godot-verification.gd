extends SceneTree

enum { TITLE, READY, PLAYING, PAUSED, DYING, GAME_OVER }
const FRAME := 1.0 / 64.0
const CONFIG := preload("res://config/game_config.tres")
var errors := 0
var game
var save: Node
var evidence: String
var mode: String

func _initialize() -> void:
	call_deferred("_verify")

func _verify() -> void:
	var args := OS.get_cmdline_user_args()
	mode = args[0]
	evidence = args[1]
	if mode.begins_with("save-"):
		var expected := args[2].replace("\\", "/").to_lower()
		var actual := OS.get_user_data_dir().replace("\\", "/").to_lower()
		_check("isolated user profile", actual.begins_with(expected + "/"), {"actual": actual})
		if errors:
			quit(2)
			return
	save = root.get_node("SaveData")
	if change_scene_to_file("res://game/game.tscn") != OK:
		quit(2)
		return
	await scene_changed
	game = current_scene
	game.set_process(false)
	match mode:
		"fixtures": _fixtures()
		"save-first": await _save_first()
		"save-reload": await _save_reload()
		"save-reload-window": await _save_reload_window()
		"landscape", "portrait": await _screens()
	print("Godot verification mode %s errors=%d" % [mode, errors])
	quit(1 if errors else 0)

func _check(label: String, ok: bool, details := {}) -> void:
	if not ok:
		errors += 1
	print(JSON.stringify({"case": label, "ok": ok, "observation": details}))

func _key(code: Key) -> void:
	var event := InputEventKey.new()
	event.keycode = code
	event.physical_keycode = code
	event.pressed = true
	root.push_input(event)
	event = event.duplicate()
	event.pressed = false
	root.push_input(event)

func _click_at(point: Vector2) -> void:
	var event := InputEventMouseButton.new()
	event.position = point
	event.global_position = point
	event.button_index = MOUSE_BUTTON_LEFT
	event.pressed = true
	root.push_input(event)
	event = event.duplicate()
	event.pressed = false
	root.push_input(event)

func _frames(count: int) -> void:
	for i in count:
		game._process(FRAME)

func _point(value: Vector2i) -> Array[int]:
	return [value.x, value.y]

func _seed_trace() -> Array:
	var model := SnakeModel.new(CONFIG, 42)
	model.reset(Vector2i(20, 15))
	var results := []
	for i in 10:
		results.append([model.fruit.x, model.fruit.y, model.fruit_type])
		_check("seeded fruit %d" % i, not model.body.has(model.fruit)
			and model.fruit.x in range(model.grid_size.x)
			and model.fruit.y in range(model.grid_size.y)
			and model.fruit_type in range(3))
		model.spawn_fruit()
	return results

func _fixtures() -> void:
	var first := _seed_trace()
	var second := _seed_trace()
	_check("seed 42 repeatability", first == second, {"first": first, "second": second})
	for length in [10, 25, 50, 100]:
		var model := SnakeModel.new(CONFIG, 42)
		model.grid_size = Vector2i(length + 1, 3)
		model.body.clear()
		for x in range(length - 1, 0, -1):
			model.body.append(Vector2i(x, 1))
		model.direction = Vector2i.RIGHT
		model.fruit = Vector2i(length, 1)
		var outcome := model.step(Vector2i.ZERO)
		_check("growth milestone %d" % length,
			outcome.ate and outcome.milestone == length and not model.body.has(model.fruit),
			{"length": model.body.size(), "score": model.score, "flag": outcome.milestone,
			"respawn": _point(model.fruit), "type": model.fruit_type})
	_check("initial title", game.state == TITLE)
	_key(KEY_ENTER)
	_frames(63)
	_check("Ready at frame 63", game.state == READY)
	_frames(1)
	_check("Playing at frame 64", game.state == PLAYING)
	game.model.fruit = Vector2i(0, 0)
	_key(KEY_UP)
	_key(KEY_LEFT)
	_key(KEY_UP)
	var heads := []
	for i in 28:
		var old_head: Vector2i = game.model.body[0]
		_frames(1)
		if game.model.body[0] != old_head:
			heads.append(_point(game.model.body[0]))
	_check("two-turn queue and three steps", heads == [[10, 6], [9, 6], [8, 6]], {"heads": heads})
	_key(KEY_P)
	var paused: Array = game.model.body.duplicate()
	_frames(64)
	_check("P freezes body", game.state == PAUSED and game.model.body == paused)
	_key(KEY_ESCAPE)
	_check("Esc resumes", game.state == PLAYING)
	var before_death: Array = game.model.body.duplicate()
	for frame in 200:
		if game.state != PLAYING:
			break
		before_death = game.model.body.duplicate()
		_frames(1)
	_check("wall death preserves the body", game.state == DYING and before_death == game.model.body,
		{"head": _point(game.model.body[0])})
	_frames(76)
	_check("Dying at frame 76", game.state == DYING)
	_frames(1)
	_check("Game Over at frame 77", game.state == GAME_OVER)
	_key(KEY_ENTER)
	_frames(31)
	_key(KEY_ENTER)
	_check("retry still locked at frame 31", game.state == GAME_OVER)
	_frames(1)
	_key(KEY_ENTER)
	_check("retry at frame 32 resets", game.state == READY and game.model.body.size() == 3 and game.model.score == 0)
	_key(KEY_D)
	var at_start: Vector2i = game.model.body[0]
	game.model.fruit = Vector2i(0, 0)
	game._process(2.0)
	_check("2s lag spike caps movement", game.model.body[0] == at_start + Vector2i(2, 0) and game.tick_alpha == 1.0)
	game._process(0.0)
	_check("only one lag tick carried", game.model.body[0] == at_start + Vector2i(3, 0))
	save.best = 1000
	var full: SnakeModel = game.model
	full.grid_size = Vector2i(3, 1)
	full.body.assign([Vector2i(1, 0), Vector2i(0, 0)])
	full.direction = Vector2i.RIGHT
	full.fruit = Vector2i(2, 0)
	game._acc = 0.0
	game._process(game._interval)
	_check("last free cell directly clears board", game.state == GAME_OVER and game.last_run_perfect
		and full.fruit == SnakeModel.NO_FRUIT and full.score == 10)

func _values() -> Dictionary:
	return {"best": save.best, "music": save.music_volume, "sfx": save.sfx_volume, "shake": save.screen_shake}

func _verify_save(expected_best: int, music: float, sfx: float, shake: bool) -> bool:
	return save.best == expected_best and absf(save.music_volume - music) <= 0.001 and absf(save.sfx_volume - sfx) <= 0.001 and save.screen_shake == shake

func _scoring_run() -> void:
	_key(KEY_ENTER)
	_key(KEY_D)
	game.model.fruit = game.model.body[0] + Vector2i.RIGHT
	game._process(game._interval)
	game.model.fruit = Vector2i(0, 0)
	for tick in 12:
		if game.state == PLAYING:
			game._process(game._interval)
	_frames(77)

func _save_first() -> void:
	_check("fresh source profile", _verify_save(0, 0.8, 0.8, true), _values())
	_key(KEY_O)
	_check("O opens title Settings", game.input_blocked)
	var sliders := root.find_children("*", "HSlider", true, false)
	var shakes := root.find_children("*", "CheckButton", true, false)
	if sliders.size() != 2 or shakes.size() != 1:
		_check("find both sliders and shake button", false)
		return
	sliders[0].value = 0.35
	sliders[1].value = 0.65
	shakes[0].button_pressed = false
	_key(KEY_ESCAPE)
	_check("closing Settings stores adjusted values", not game.input_blocked and _verify_save(0, 0.35, 0.65, false), _values())
	_scoring_run()
	_check("source score 10 is new best", game.state == GAME_OVER and game.model.score == 10 and game.last_run_new_best and save.best == 10, _values())
	_frames(32)
	_scoring_run()
	_check("equal score 10 is not a new best", game.state == GAME_OVER and game.model.score == 10 and not game.last_run_new_best and save.best == 10, _values())

func _save_reload() -> void:
	_check("source profile restores score and settings after process exit", _verify_save(10, 0.35, 0.65, false), _values())

func _screenshot(name: String) -> void:
	await process_frame
	await RenderingServer.frame_post_draw
	var image := root.get_texture().get_image()
	var error := image.save_png(evidence.path_join("godot-%s-%s.png" % [mode, name]))
	_check("screenshot " + name, error == OK, {"width": image.get_width(), "height": image.get_height(),
		"grid": _point(game.model.grid_size), "state": game.state, "cell": game.board.cell,
		"board_origin": [game.board.position.x, game.board.position.y],
		"logical_viewport": [root.get_visible_rect().size.x, root.get_visible_rect().size.y]})

func _screens() -> void:
	if mode == "portrait":
		root.size = Vector2i(720, 1280)
		await process_frame
		await process_frame
	await _screenshot("title")
	_key(KEY_O)
	_check("modal title Settings opens", game.input_blocked)
	_click_at(Vector2(20, 150))
	_check("outside click does not start from Settings", game.state == TITLE and game.input_blocked)
	await _screenshot("settings")
	_key(KEY_ESCAPE)
	_click_at(Vector2(20, 150))
	_check("left click opens Ready", game.state == READY)
	_key(KEY_W if mode == "portrait" else KEY_D)
	_check("WASD starts active play", game.state == PLAYING)
	game.model.fruit = Vector2i(0, 0)
	_frames(12)
	await _screenshot("playing")
	_key(KEY_P)
	_check("P pauses", game.state == PAUSED)
	await _screenshot("paused")
	_key(KEY_O)
	_check("pause Settings opens", game.input_blocked and game.state == PAUSED)
	_key(KEY_ESCAPE)
	_click_at(Vector2(20, 150))
	_check("background click resumes", game.state == PLAYING)
	for tick in 23:
		if game.state == PLAYING:
			game._process(game._interval)
	_frames(77)
	_check("wall leads to Game Over", game.state == GAME_OVER)
	await _screenshot("game-over")
	_click_at(Vector2(20, 150))
	_check("mouse retry immediately remains locked", game.state == GAME_OVER)
	_frames(32)
	_click_at(Vector2(20, 150))
	_check("mouse retry uses orientation grid", game.state == READY and game.model.grid_size == (Vector2i(15, 20) if mode == "portrait" else Vector2i(20, 15)), {"grid": _point(game.model.grid_size)})
	if mode == "landscape":
		_key(KEY_RIGHT)
		var active: Vector2i = game.model.grid_size
		root.size = Vector2i(1152, 648)
		await process_frame
		await process_frame
		_check("same-orientation resize keeps run active", game.state == PLAYING and game.model.grid_size == active)
		root.size = Vector2i(720, 1280)
		await process_frame
		await process_frame
		_check("orientation crossing pauses active grid", game.state == PAUSED and game.model.grid_size == active, {"grid": _point(game.model.grid_size), "actual": _point(root.size)})
		_key(KEY_ESCAPE)
		game.notification(Node.NOTIFICATION_APPLICATION_FOCUS_OUT)
		_check("focus-out notification pauses active grid", game.state == PAUSED and game.model.grid_size == active)

func _save_reload_window() -> void:
	_save_reload()
	await _screenshot("title")
	_key(KEY_O)
	_check("reloaded settings overlay", game.input_blocked, _values())
	var sliders := root.find_children("*", "HSlider", true, false)
	var shakes := root.find_children("*", "CheckButton", true, false)
	_check("restarted sliders and shake reflect the restored save",
		sliders.size() == 2 and shakes.size() == 1
		and absf(sliders[0].value - 0.35) <= 0.001
		and absf(sliders[1].value - 0.65) <= 0.001
		and not shakes[0].button_pressed)
	await _screenshot("settings")
