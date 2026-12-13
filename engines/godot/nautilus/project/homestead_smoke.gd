extends SceneTree
# 此回归只启动真实 GDExtension 与家园面板，不依赖地表或角色美术资源。
const HomePanel=preload("res://ui/homestead.gd")
var game
var panel:=HomePanel.new()
var last_result:=-1

func _initialize()->void:
	call_deferred("run")

func check(ok:bool,message:String)->bool:
	if not ok:
		push_error("家园集成回归失败："+message)
		quit(1)
	return ok

func refresh_panel()->void:
	panel.next_update=0
	panel.draw_home(game,game.snapshot())

func execute(method:String,args:Array)->void:
	last_result=game.callv(method,args)

func press(text:String)->bool:
	for button:Button in panel.find_children("*","Button",true,false):
		if button.text==text and button.is_visible_in_tree() and not button.disabled:
			last_result=-1
			button.pressed.emit()
			return true
	return false

func run()->void:
	# 纯脚本测试直接加载运行库，预览和仓库交互都使用真实扩展。
	if not ClassDB.class_exists(&"NautilusBridge"):
		var result:=GDExtensionManager.load_extension("res://nautilus.gdextension")
		if not check(result==GDExtensionManager.LOAD_STATUS_OK,"载入家园运行库"):return
	game=ClassDB.instantiate(&"NautilusBridge")
	if not check(game!=null,"加载已编译的 NautilusBridge"):return
	if not check(game.start(ProjectSettings.globalize_path("res://data"),42,0,22,true)==0,"创建个人星球与初始物品"):return
	var bag:Array=game.inventory().items
	var berries:Dictionary={}
	var hammer:Dictionary={}
	for item in bag:
		if item.definition=="nautilus_berry":berries=item
		if item.definition=="nautilus_construction_hammer":hammer=item
	if not check(not berries.is_empty() and not hammer.is_empty(),"初始建造锤与浆果"):return
	if not check(game.equip_item(hammer.id,0)==0 and game.construction_tool_equipped(),"装备建造锤"):return
	root.add_child(panel)
	panel.command.connect(execute)
	refresh_panel()
	for i in panel.build_kind.item_count:
		if panel.build_kind.get_item_metadata(i).id==3:
			panel.build_kind.select(i)
			break
	if not check(HomePanel.selected(panel.build_kind)==3,"选择默认家园的仓库"):return
	if not check(press("制作") and last_result==0,"通过面板制作仓库套件"):return
	refresh_panel()
	if not check(press("选址") and panel.previewing,"开始选址"):return
	refresh_panel()
	if not check(press("转向 45°"),"旋转预览"):return
	var preview:Dictionary={}
	for i in range(72):
		var direction:=Vector3(sin(i*TAU/72),0,cos(i*TAU/72))
		if not check(game.submit_motion(Vector3.ZERO,direction,0,0,0)==0 and game.advance(20)==1,"球面转向"):return
		preview=game.building_preview(3,panel.rotation_rad)
		if preview.get("allowed",false):break
	if not check(preview.get("allowed",false),"找到合法仓库位置"):return
	var base:Dictionary=game.building_preview(3,0.0)
	if not check(base.p.is_equal_approx(preview.p) and base.f.angle_to(preview.f)>.5,"旋转仅改变切平面朝向"):return
	panel.draw_preview(true)
	if not check(press("确认放置") and last_result==0,"通过面板放置仓库"):return
	var buildings:Array=game.snapshot().buildings
	if not check(buildings.size()==1 and buildings[0].p.is_equal_approx(preview.p) and buildings[0].f.is_equal_approx(preview.f),"放置结果匹配预览"):return
	panel.stop_preview()
	refresh_panel()
	var id:int=buildings[0].id
	if not check(HomePanel.selected(panel.buildings)==id and panel.warehouse.visible,"已选择新建仓库"):return
	for i in panel.deposit.item_count:
		if panel.deposit.get_item_metadata(i).id==berries.id:
			panel.deposit.select(i)
			panel.deposit.item_selected.emit(i)
			break
	if not check(HomePanel.selected(panel.deposit)==berries.id,"选择浆果实例"):return
	panel.deposit_amount.value=2
	if not check(press("存入") and last_result==0,"面板存入两颗浆果"):return
	var state:Dictionary=game.facility(id)
	if not check(state.items.size()==1 and state.items[0].quantity==2,"真实仓库库存"):return
	var data:PackedByteArray=game.save_data()
	if not check(not data.is_empty() and game.restore_data(data)==0,"保存并恢复星球"):return
	refresh_panel()
	panel.withdraw_amount.value=2
	if not check(press("取出") and last_result==0 and game.facility(id).items.is_empty(),"读档后取回全部库存"):return
	if not check(press("收回设施") and last_result==0 and game.snapshot().buildings.is_empty(),"收回空仓库"):return
	print("Nautilus Godot homestead smoke OK")
	quit()
