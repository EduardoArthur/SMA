extends SceneTree

var events: Node
var save: Node
var audio: Node
var game
var capture: AudioEffectRecord
var start_usec: int
var out_dir: String

func _initialize() -> void:
	call_deferred("_run")

func _note(event: String, details := {}) -> void:
	print(JSON.stringify({"event": event, "wall_elapsed": (Time.get_ticks_usec() - start_usec) / 1000000.0, "details": details}))

func _delay(seconds: float) -> void:
	await create_timer(seconds).timeout

func _emit(event: String, arguments := []) -> void:
	_note(event, {"arguments": arguments})
	events.callv("emit_signal", [event] + arguments)

func _channel(music: float, sfx: float) -> void:
	save.music_volume = music
	save.sfx_volume = sfx
	audio.apply_volumes()
	_note("mixer", {"music": music, "sfx": sfx})

func _filter(label: String) -> void:
	var slot := AudioServer.get_bus_index("Music")
	_note(label, {"enabled": AudioServer.is_bus_effect_enabled(slot, 0),
		"cutoff_hz": AudioServer.get_bus_effect(slot, 0).cutoff_hz})

func _run() -> void:
	out_dir = OS.get_cmdline_user_args()[0]
	events = root.get_node("Events")
	save = root.get_node("SaveData")
	audio = root.get_node("AudioManager")
	capture = AudioEffectRecord.new()
	capture.format = AudioStreamWAV.FORMAT_16_BITS
	AudioServer.add_bus_effect(0, capture)
	capture.set_recording_active(true)
	start_usec = Time.get_ticks_usec()
	_note("recording start", {"driver": AudioServer.get_driver_name(), "rate": AudioServer.get_mix_rate()})
	if change_scene_to_file("res://game/game.tscn") != OK:
		quit(2)
		return
	await scene_changed
	game = current_scene
	game.set_process(false)
	_filter("title low-pass")
	await _delay(1.0)
	_emit("run_started")
	_emit("state_changed", [2])
	_filter("playing low-pass")
	await _delay(0.65)
	_emit("state_changed", [3])
	_filter("paused low-pass")
	await _delay(0.65)
	_emit("state_changed", [2])
	_channel(0.0, 0.8)
	await _delay(0.25)
	_emit("fruit_eaten", [Vector2i(10, 7), 0])
	await _delay(0.65)
	_emit("near_miss", [Vector2i(20, 7)])
	await _delay(0.65)
	_emit("milestone_reached", [10])
	await _delay(0.65)
	_emit("speed_changed", [15.0])
	await _delay(0.65)
	_note("speed pitch", {"pitch": audio._music.pitch_scale})
	_emit("died", ["wall"])
	await _delay(1.2)
	_channel(0.8, 0.8)
	_emit("state_changed", [5])
	_note("ordinary jingle", {"stream": audio._jingle.stream.resource_path})
	await _delay(1.15)
	_emit("run_started")
	_channel(0.8, 0.0)
	_emit("fruit_eaten", [Vector2i(10, 7), 0])
	await _delay(0.65)
	_channel(0.0, 0.0)
	_emit("fruit_eaten", [Vector2i(10, 7), 1])
	await _delay(0.65)
	_channel(0.8, 0.8)
	_emit("died", ["wall"])
	await _delay(1.2)
	_emit("new_best", [10])
	_emit("state_changed", [5])
	_note("new best jingle", {"stream": audio._jingle.stream.resource_path})
	await _delay(1.15)
	_emit("run_started")
	_emit("new_best", [20])
	_emit("board_cleared")
	_emit("state_changed", [5])
	_note("perfect jingle", {"stream": audio._jingle.stream.resource_path})
	await _delay(1.15)
	capture.set_recording_active(false)
	var wave := capture.get_recording()
	if wave == null or wave.get_length() < 5.0:
		_note("recording empty")
		quit(1)
		return
	var error := wave.save_to_wav(out_dir.path_join("godot-mixer-capture.wav"))
	_note("recording complete", {"wave_seconds": wave.get_length(), "save_error": error})
	quit(0 if error == OK else 1)
