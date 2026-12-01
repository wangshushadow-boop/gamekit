extends CanvasLayer
# UI 仅读取属性和背包快照，按钮发出命令。
signal action_requested(action: int)
signal travel_requested(id: int, action: int)
signal save_requested
signal load_requested
var stats := Label.new()
var bag := PanelContainer.new()
var bag_text := Label.new()
var menu := VBoxContainer.new()
var planet_choice := OptionButton.new()
var feedback := Label.new()

func _ready() -> void:
	var panel := PanelContainer.new()
	panel.position = Vector2(14,14)
	add_child(panel)
	panel.add_child(stats)
	stats.add_theme_font_size_override("font_size",17)
	bag.position = Vector2(14,132)
	add_child(bag)
	var content := VBoxContainer.new()
	bag.add_child(content)
	content.add_child(bag_text)
	content.add_child(menu)
	for entry in [[5,"买浆果"],[6,"卖浆果"],[7,"买种子"],[8,"买工具"],[9,"装备工具"],[10,"采木"],[11,"采石"],[12,"制作长椅"],[13,"制作小屋"],[14,"摆长椅"],[15,"摆小屋"],[16,"收回建筑"]]:
		var button := Button.new()
		button.text = entry[1]
		button.pressed.connect(func(): action_requested.emit(entry[0]))
		menu.add_child(button)
	menu.add_child(planet_choice)
	for entry in [[0,"访问星球"],[1,"迁居"],[2,"放弃家园"]]:
		var button := Button.new()
		button.text = entry[1]
		button.pressed.connect(func():
			if planet_choice.selected >= 0:
				travel_requested.emit(planet_choice.get_item_metadata(planet_choice.selected),entry[0]))
		menu.add_child(button)
	for title in ["保存","读取"]:
		var button := Button.new()
		button.text = title
		button.pressed.connect(func():
			if title=="保存": save_requested.emit()
			else: load_requested.emit())
		menu.add_child(button)
	# 内容较多时可滚动；默认只显示人物属性。
	var scroll := ScrollContainer.new()
	scroll.custom_minimum_size = Vector2(300,420)
	bag.remove_child(content)
	bag.add_child(scroll)
	scroll.add_child(content)
	bag.hide()
	feedback.position = Vector2(14,105)
	add_child(feedback)

func draw_state(state: Dictionary) -> void:
	var a: Dictionary = state.attributes
	stats.text = "生命 %.0f/%.0f   体力 %.0f/%.0f\n攻击 %.1f   防御 %.1f   移速 %.1f" % [a.health,a.max_health,a.stamina,a.max_stamina,a.attack,a.defense,a.speed]
func draw_inventory(data: Dictionary) -> void:
	if data.is_empty(): return
	var lines := PackedStringArray(["金币 %s    背包 %s/%s" % [data.gold,data.used,data.slots]])
	for row in data.items:
		lines.append("%s ×%s%s" % [row.name,row.quantity,"（装备）" if row.slot>=0 else ""])
	bag_text.text = "\n".join(lines)

func set_planets(rows: Array) -> void:
	planet_choice.clear()
	for row in rows:
		planet_choice.add_item("星球 %s · 类型 %s" % [row.id,row.style])
		planet_choice.set_item_metadata(planet_choice.item_count-1,row.id)
