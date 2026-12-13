extends "res://tests/journey.gd"

var bag
var bar

func tap(code:Key)->void:
	for pressed in [true,false]:
		var event:=InputEventKey.new()
		event.physical_keycode=code
		event.pressed=pressed
		root.push_input(event,true)

func drag(row:Dictionary)->Dictionary:
	return {"id":row.id,"slot":row.slot,"bag":row.bag_index,"cell":row.slot_index}

# 物品列表可重排。每个实例只能出现一次，每个装备位或包格也只能占用一次。
func inventory_snapshot()->Dictionary:
	var items:={}
	var occupied:={}
	for row in client.frame.inventory(client.latest).items:
		var location:=Vector2i(row.bag_index,row.slot_index) if row.slot<0 else Vector2i(-1,row.slot)
		if row.id<=0 or items.has(row.id) or occupied.has(location):return {}
		occupied[location]=true
		items[row.id]=row
	return items

func confirmed(serial:int)->bool:
	var command:=int(client.assets.pending_command)
	if not command or not bag.blocked or bag.feedback.text!=client.assets.notice:return false
	if not await receipt(serial):return false
	if bag.blocked or bag.feedback.text!=client.assets.notice or client.latest.asset_reply_command!=command:return false
	return bag.inventory==client.frame.inventory(client.latest) and bar.assigned==PackedInt64Array(client.latest.slots)

func gather()->bool:
	phase="世界菜单采木"
	client.menu.tools_menu.button_pressed=true
	for button in client.menu.surface_tools.find_children("*","Button",true,false):
		if button.text!="采木" or not button.is_visible_in_tree() or button.disabled:continue
		var serial:=int(client.latest.asset_seq)+1
		button.pressed.emit()
		if not await until(func():return client.assets.pending==serial or client.latest.asset_seq==serial):return false
		if client.assets.pending:return await receipt(serial)
		return client.latest.asset_reply_serial==serial and client.latest.asset_reply_result==0
	return false

func play()->bool:
	bag=client.player_hud.bag
	bar=client.player_hud.quickbar
	phase="读取初始物品"
	if client.latest.scene_kind!=0 or client.latest.asset_seq!=0:return false
	var home:=int(client.latest.planet_id)
	var original:=int(client.latest.instance_id)
	var expected:=inventory_snapshot()
	var wood:=0
	var tool:=0
	var sword:=0
	for row in expected.values():
		match row.definition:
			"nautilus_wood":wood=row.id
			"nautilus_tool":tool=row.id
			"nautilus_sword":sword=row.id
	if not wood or not tool or not sword or expected[sword].slot!=0:return false
	if not await gather():return false
	expected[wood].quantity+=1
	if inventory_snapshot()!=expected:return false

	phase="将工具绑定到快捷栏并交换"
	tap(KEY_B)
	if not await until(func():return bag.is_visible_in_tree() and bar.editing):return false
	var source:=drag(bag.item_by_id(tool))
	if bar.can_drop(Vector2.ZERO,drag(bag.item_by_id(wood)),0):return false
	bar.drop(Vector2.ZERO,source,0)
	if bar.assigned[0] or bar.can_drop(Vector2.ZERO,source,1):return false
	if not await confirmed(2) or bar.assigned[0]!=tool:return false
	bar.drop(Vector2.ZERO,{"quickslot":0,"item_id":tool},1)
	if not await confirmed(3) or bar.assigned[0] or bar.assigned[1]!=tool:return false

	phase="数字键切换主手"
	tap(KEY_B)
	tap(KEY_2)
	# 快捷键触发动作，等权威装备提交且换装动作结束，再允许下一次穿脱。
	if not await until(func():
		var state:Dictionary=client.frame.state.quickbar
		return state.held_item==tool and state.phase<0 and client.latest.pending_item==0):return false
	tap(KEY_B)
	if bag.item_by_id(tool).slot!=0 or bag.item_by_id(sword).slot_index!=source.cell:return false
	if bag.can_drop_bag(Vector2.ZERO,source,1,0):return false

	phase="右键卸下工具"
	var right:=InputEventMouseButton.new()
	right.button_index=MOUSE_BUTTON_RIGHT
	right.pressed=true
	bag.slots[0].gui_input.emit(right)
	if not await confirmed(4) or bag.item_by_id(tool).slot>=0:return false
	phase="跨包移动工具"
	var last:=int(bag.inventory.bag_count)-1
	bag.drop_bag(Vector2.ZERO,drag(bag.item_by_id(tool)),last,0)
	if not await confirmed(5) or bag.item_by_id(tool).bag_index!=last or bag.item_by_id(tool).slot_index!=0:return false
	phase="点按穿回原主手"
	var original_hand:Dictionary=bag.item_by_id(sword)
	bag.bag_buttons[original_hand.bag_index].pressed.emit()
	bag.items.get_child(original_hand.slot_index).pressed.emit()
	if not await confirmed(6) or bag.item_by_id(sword).slot!=0:return false
	expected[tool].bag_index=last
	expected[tool].slot_index=0
	if inventory_snapshot()!=expected:return false

	tap(KEY_B)
	if not await city() or client.latest.scene_kind!=2 or client.latest.asset_seq!=6:return false
	if not await travel("%d 0"%home):return false
	phase="返回后核对实例、格位与快捷栏"
	if client.latest.instance_id!=original or client.latest.asset_seq!=6 or inventory_snapshot()!=expected:return false
	tap(KEY_B)
	return bag.is_visible_in_tree() and bag.inventory==client.frame.inventory(client.latest) and bar.assigned==PackedInt64Array([0,tool,0,0])
