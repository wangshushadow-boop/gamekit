extends CanvasLayer

# 菜单只接收会话快照，所有操作通过信号交回客户端。
signal login_requested
signal leave_requested
signal invite_requested
signal travel_requested(destination:String)
signal inventory_requested
signal switch_requested(index:int)
signal action_requested(action:int)
signal asset_requested(kind:String,args:String)

const CursorStyle=preload("cursor.gd")
const AssetRequests=preload("res://network/asset_requests.gd")
const SPACE_NAMES:=["地表","太空","室内","副本"]
var login:=VBoxContainer.new()
var character_name:=LineEdit.new()
var status:=Label.new()
var tools_menu:=Button.new()
var hud:=VBoxContainer.new()
var invite:=Button.new()
var destinations:=OptionButton.new()
var surface_tools:=VBoxContainer.new()
var bag:=OptionButton.new()
var facilities:=preload("facility_panel.gd").new()
var organization:=preload("organization_panel.gd").new()
var business_button:=Button.new()
var business_center:=PanelContainer.new()
var business_content:=VBoxContainer.new()
var operations:=preload("world_operations.gd").new()

func button(parent:Control,title:String,callback:Callable)->Button:
	var b:=Button.new()
	b.text=title
	b.focus_mode=Control.FOCUS_NONE
	b.pressed.connect(callback)
	parent.add_child(b)
	return b

func _ready()->void:
	var panel:=PanelContainer.new()
	add_child(panel)
	panel.set_anchors_and_offsets_preset(Control.PRESET_BOTTOM_LEFT)
	panel.grow_vertical=Control.GROW_DIRECTION_BEGIN
	panel.offset_left=16
	panel.offset_top=-16
	panel.offset_bottom=-16
	var box:=VBoxContainer.new()
	panel.add_child(box)
	box.add_child(status)
	box.add_child(login)
	character_name.placeholder_text="角色名"
	character_name.max_length=64
	character_name.text_submitted.connect(func(_name):login_requested.emit())
	login.add_child(character_name)
	button(login,"登录并进入世界",login_requested.emit)
	button(login,"退出游戏",func():get_tree().quit())
	box.add_child(hud)
	hud.hide()
	tools_menu.text="世界菜单"
	tools_menu.focus_mode=Control.FOCUS_NONE
	tools_menu.toggle_mode=true
	tools_menu.toggled.connect(hud.set_visible)
	var shortcuts:=HBoxContainer.new()
	box.add_child(shortcuts)
	tools_menu.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	shortcuts.add_child(tools_menu)
	shortcuts.add_child(business_button)
	tools_menu.hide()
	setup_travel()
	setup_business_center()
	setup_surface()
	invite.text="复制网页加入码"
	invite.pressed.connect(invite_requested.emit)
	hud.add_child(invite)
	button(hud,"离开世界",leave_requested.emit)
	CursorStyle.mark_buttons(panel)

func setup_travel()->void:
	var travel:=HBoxContainer.new()
	hud.add_child(travel)
	travel.add_child(destinations)
	button(travel,"前往",func():
		if destinations.selected>=0:
			travel_requested.emit(destinations.get_item_metadata(destinations.selected)))

func setup_business_center()->void:
	business_button.text="业务中心"
	business_button.focus_mode=Control.FOCUS_NONE
	business_button.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	business_button.pressed.connect(func():
		tools_menu.button_pressed=false
		business_center.show())
	business_button.hide()
	tools_menu.visibility_changed.connect(func():business_button.visible=tools_menu.visible)
	var backdrop:=ColorRect.new()
	backdrop.color=Color(0.02,0.04,0.08,0.62)
	backdrop.hide()
	add_child(backdrop)
	backdrop.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	business_center.visibility_changed.connect(func():backdrop.visible=business_center.visible)
	add_child(business_center)
	business_center.hide()
	business_center.add_child(business_content)
	business_center.set_anchors_and_offsets_preset(Control.PRESET_CENTER)
	business_center.grow_horizontal=Control.GROW_DIRECTION_BOTH
	business_center.grow_vertical=Control.GROW_DIRECTION_BOTH
	var style:=StyleBoxFlat.new()
	style.bg_color=Color("#182832")
	style.set_content_margin_all(20)
	style.set_corner_radius_all(12)
	business_center.add_theme_stylebox_override("panel",style)
	add_business_panel(operations)
	operations.operation_requested.connect(func(args):asset_requested.emit("D",args))
	button(business_content,"关闭",business_center.hide)
	CursorStyle.mark_buttons(business_center)

func add_business_panel(panel:Control)->void:
	business_content.add_child(panel)
	business_content.move_child(panel,0)
	CursorStyle.mark_buttons(panel)

func toggle_menu()->void:
	if business_center.visible:
		business_center.hide()
	else:
		tools_menu.button_pressed=not hud.visible

func close_menu()->void:
	tools_menu.button_pressed=false
	business_center.hide()

func setup_surface()->void:
	hud.add_child(surface_tools)
	button(surface_tools,"背包",inventory_requested.emit)
	surface_tools.add_child(bag)
	bag.focus_mode=Control.FOCUS_NONE
	var trade:=HBoxContainer.new()
	surface_tools.add_child(trade)
	button(trade,"换主手",func():switch_requested.emit(bag.selected))
	button(trade,"采木",func():action_requested.emit(10))
	button(trade,"采石",func():action_requested.emit(11))
	button(trade,"买种子",func():action_requested.emit(7))
	button(trade,"卖浆果",func():action_requested.emit(6))
	surface_tools.add_child(facilities)
	facilities.craft_requested.connect(func(kind):asset_requested.emit("C",str(kind)))
	facilities.place_requested.connect(func(kind,scope):asset_requested.emit("B","%d %d"%[kind,scope]))
	facilities.remove_requested.connect(func(id):asset_requested.emit("R",str(id)))
	facilities.upgrade_requested.connect(func(id,revision):asset_requested.emit("L","%d %d"%[id,revision]))
	facilities.scope_requested.connect(func(id,scope,revision):asset_requested.emit("P","%d %d %d"%[id,scope,revision]))
	facilities.grant_requested.connect(func(id,member,rights,revision):asset_requested.emit("G","%d %d %d %d"%[id,member,rights,revision]))
	facilities.operation_requested.connect(func(id,op,item,quantity):asset_requested.emit("F","%d %d %d %d"%[id,op,item,quantity]))
	bag.item_selected.connect(func(i):facilities.select_bag_item(int(bag.get_item_metadata(i))))
	surface_tools.add_child(organization)
	organization.operation_requested.connect(func(action,target,rights):asset_requested.emit("O","%d %d %d"%[action,target,rights]))

func refresh_destinations(packet:Dictionary)->void:
	business_center.hide()
	operations.refresh([])
	surface_tools.visible=int(packet.scene_kind)==0
	destinations.clear()
	for row in packet.destinations:
		destinations.add_item("星球 %d"%int(row.id))
		destinations.set_item_metadata(destinations.item_count-1,"%d 0"%int(row.id))
		if int(row.id)==int(packet.planet_id):destinations.select(destinations.item_count-1)
	for row in packet.routes:
		var title:String=SPACE_NAMES[int(row.scene_kind)]
		if int(row.scene_kind)==0:title="星球 %d 分线"%int(row.planet_id)
		destinations.add_item("%s · %d"%[title,int(row.instance_id)])
		destinations.set_item_metadata(destinations.item_count-1,"0 %d"%int(row.instance_id))
		if int(row.instance_id)==int(packet.instance_id):destinations.select(destinations.item_count-1)

func refresh_bag(items:Array)->void:
	var selected:int=bag.get_item_metadata(bag.selected) if bag.selected>=0 else 0
	bag.clear()
	for row in items:
		bag.add_item("%s ×%d%s"%[row[2],row[3]," · 已装备" if row[4]>=0 else ""])
		bag.set_item_metadata(bag.item_count-1,int(row[0]))
		if int(row[0])==selected:bag.select(bag.item_count-1)

func show_space(packet:Dictionary,notice:String)->void:
	tools_menu.show()
	status.text="%s %d · %d 人 · WASD 移动"%[SPACE_NAMES[int(packet.scene_kind)],int(packet.instance_id),int(packet.online_count)]
	if int(packet.scene_kind)==1:status.text+=" · 空格上升 Ctrl 下降"
	show_result(packet,notice)

func show_surface(packet:Dictionary,nearby:int,notice:String)->void:
	var selected_item:=int(bag.get_item_metadata(bag.selected)) if bag.selected>=0 else 0
	facilities.show_facilities(packet.get("facilities",[]),selected_item)
	organization.refresh(packet.get("organization",{}))
	tools_menu.show()
	status.text="星球 %d · 实例 %d · 玩家 %d · 金币 %d · 本实例 %d 人"%[int(packet.planet_id),int(packet.instance_id),int(packet.get("player_id",0)),int(packet.gold),int(packet.online_count)]
	if nearby>0:status.text+=" · %d 位队友在附近"%nearby
	show_result(packet,notice)

func show_result(packet:Dictionary,notice:String)->void:
	if int(packet.result)!=0:
		var result:=AssetRequests.result_text(int(packet.result))
		if result!=notice:status.text+="\n"+result
	if not notice.is_empty():status.text+="\n"+notice
