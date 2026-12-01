extends SceneTree
# 无窗口验证真实 C++ 会话、快照、连续移动、存档以及 Godot 场景初始化。
func _initialize() -> void:
	call_deferred("run")

func check(condition: bool, message: String) -> bool:
	if not condition:
		push_error(message)
		quit(1)
	return condition

func run() -> void:
	var game = NautilusBridge.new()
	if not check(game.start(ProjectSettings.globalize_path("res://data"),42,1)==0,"初始化失败"): return
	var state: Dictionary = game.snapshot()
	if not check(state.actors.size()==4 and state.attributes.health>0,"角色快照"): return
	if not check(game.terrain().heights.size()==129*65 and game.scenery().size()>100,"地形及障碍目录"): return
	if not check(game.inventory().items.size()>0 and game.planets().size()>0,"背包和星球目录"): return
	if not check(game.submit(1,0,0,0)==0 and game.advance(100)==5,"模拟固定步"): return
	var after: Dictionary = game.snapshot()
	if not check(after.tick==state.tick+5 and after.actors[0].p.distance_to(state.actors[0].p)>0.001,"真实移动"): return
	var data: PackedByteArray = game.save_data()
	if not check(not data.is_empty(),"生成存档"): return
	game.advance(100)
	if not check(game.restore_data(data)==0 and game.snapshot().tick==after.tick,"存档恢复"): return
	var scene = load("res://main.tscn").instantiate()
	root.add_child(scene)
	await process_frame
	if not check(scene.ready_to_play and scene.view.actors.size()==4,"场景初始化"): return
	if not check(scene.view.resources.size()==scene.game.snapshot().resources.size(),"资源表现"): return
	print("Nautilus Godot smoke OK")
	quit(0)
