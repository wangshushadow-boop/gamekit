extends ScrollContainer
# 操作只携带建筑和物品实例 ID；消耗、距离、时间及放置条件都由 C++ 校验。
signal command(method:String,arguments:Array)
signal gather(action:int)
const DEPOSIT=1
const WITHDRAW=2
const SOW=3
const HARVEST=4
const BREW=5
const CLAIM=6
const USE_PILL=7
const CANCEL_JOB=8
var build_kind:=OptionButton.new()
var build_cost:=Label.new()
var start_preview:=Button.new()
var placing:=HBoxContainer.new()
var confirm:=Button.new()
var preview_caption:=Label.new()
var buildings:=OptionButton.new()
var remove:=Button.new()
var facility_status:=Label.new()
var access_row:=HBoxContainer.new()
var scope_choice:=OptionButton.new()
var placement_scope:=OptionButton.new()
var cancel_job:=Button.new()
var member_id:=LineEdit.new()
var rights:=SpinBox.new()
var access_revision:=0
var job_choice:=OptionButton.new()
var upgrade:=Button.new()
var warehouse:=VBoxContainer.new()
var farm:=HBoxContainer.new()
var furnace:=HBoxContainer.new()
var deposit:=OptionButton.new()
var withdraw:=OptionButton.new()
var deposit_amount:=SpinBox.new()
var withdraw_amount:=SpinBox.new()
var deposit_button:=Button.new()
var withdraw_button:=Button.new()
var sow:=Button.new()
var harvest:=Button.new()
var brew:=Button.new()
var claim:=Button.new()
var pill:=Button.new()
var previewing:=false
var rotation_rad:=0.0
var planet_id:=-1
var next_update:=0
var names:={}

func add_button(row:Control,button:Button,title:String,callback:Callable)->void:
	button.text=title
	button.pressed.connect(callback)
	row.add_child(button)

func _ready()->void:
	horizontal_scroll_mode=SCROLL_MODE_DISABLED
	var box:=VBoxContainer.new()
	box.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	box.add_theme_constant_override("separation",7)
	add_child(box)
	var materials:=HBoxContainer.new()
	box.add_child(materials)
	add_button(materials,Button.new(),"采木",func():gather.emit(10))
	add_button(materials,Button.new(),"采石",func():gather.emit(11))
	add_button(materials,pill,"服用回血丹",func():command.emit("facility_action",[0,USE_PILL,0,0]))
	box.add_child(HSeparator.new())
	var kits:=HBoxContainer.new()
	box.add_child(kits)
	build_kind.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	kits.add_child(build_kind)
	add_button(kits,Button.new(),"制作",func():command.emit("craft_building",[selected(build_kind)]))
	add_button(kits,start_preview,"选址",func():previewing=true;next_update=0)
	box.add_child(build_cost)
	box.add_child(placing)
	add_button(placing,Button.new(),"转向 45°",func():rotation_rad=fposmod(rotation_rad+PI/4,TAU))
	for title in ["公共","私人","组织"]:placement_scope.add_item(title)
	placing.add_child(placement_scope)
	add_button(placing,confirm,"确认放置",func():command.emit("place_building",[selected(build_kind),rotation_rad,placement_scope.selected]))
	add_button(placing,Button.new(),"取消",stop_preview)
	box.add_child(preview_caption)
	stop_preview()
	box.add_child(HSeparator.new())
	var built:=HBoxContainer.new()
	box.add_child(built)
	buildings.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	built.add_child(buildings)
	add_button(built,remove,"收回设施",func():command.emit("remove_building",[selected(buildings)]))
	box.add_child(facility_status)
	box.add_child(job_choice)
	job_choice.item_selected.connect(func(_i):next_update=0)
	add_button(box,upgrade,"升级建筑",func():command.emit("upgrade_building",[selected(buildings),access_revision]))
	box.add_child(access_row)
	for title in ["公共","私人","组织"]:scope_choice.add_item(title)
	access_row.add_child(scope_choice)
	add_button(access_row,Button.new(),"设置权限",func():command.emit("set_building_access",[selected(buildings),scope_choice.selected,access_revision]))
	member_id.placeholder_text="玩家ID"
	access_row.add_child(member_id)
	rights.min_value=0;rights.max_value=63;rights.value=31
	rights.tooltip_text="权限位：查看1 存入2 取出4 使用8 领取16 拆除32；0撤销"
	access_row.add_child(rights)
	add_button(access_row,Button.new(),"授权",func():command.emit("grant_building_access",[selected(buildings),member_id.text.to_int(),int(rights.value),access_revision]))
	box.add_child(warehouse)
	add_transfer_row(deposit,deposit_amount,deposit_button,"存入",DEPOSIT)
	add_transfer_row(withdraw,withdraw_amount,withdraw_button,"取出",WITHDRAW)
	box.add_child(farm)
	add_button(farm,sow,"播种灵草",func():operate(SOW))
	add_button(farm,harvest,"收获灵草",func():operate(HARVEST))
	box.add_child(furnace)
	add_button(furnace,brew,"炼制回血丹",func():operate(BREW))
	add_button(furnace,claim,"领取丹药",func():operate(CLAIM))
	add_button(box,cancel_job,"取消生产并退还材料",func():operate(CANCEL_JOB))
	cancel_job.hide()
	build_kind.item_selected.connect(func(_i):stop_preview();next_update=0)
	buildings.item_selected.connect(func(_i):next_update=0)
	visibility_changed.connect(func():
		if not is_visible_in_tree():
			stop_preview()
			buildings.clear() # 下次打开时默认选中角色附近的设施。
		next_update=0)

func add_transfer_row(choice:OptionButton,amount:SpinBox,button:Button,title:String,operation:int)->void:
	var row:=HBoxContainer.new()
	warehouse.add_child(row)
	choice.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	row.add_child(choice)
	amount.min_value=1
	amount.max_value=1
	amount.value=1
	amount.editable=false
	amount.get_line_edit().editable=false
	row.add_child(amount)
	add_button(row,button,title,func():command.emit("facility_action",[selected(buildings),operation,selected(choice),int(amount.value)]))
	choice.item_selected.connect(func(index):amount.max_value=int(choice.get_item_metadata(index).quantity);amount.value=1)

func operate(operation:int)->void:
	command.emit("facility_action",[selected(buildings),operation,selected(job_choice) if operation in [HARVEST,CLAIM,CANCEL_JOB] else 0,0])

func stop_preview()->void:
	previewing=false
	rotation_rad=0.0
	placing.hide()
	preview_caption.hide()
	next_update=0

static func selected(choice:OptionButton)->int:
	if choice.selected<0:return 0
	return int(choice.get_item_metadata(choice.selected).id)

# 选项变化时才更新，保留展开菜单、当前选择及正在编辑的数量。
static func set_options(choice:OptionButton,rows:Array,default_id:int=0)->void:
	var unchanged:=choice.item_count==rows.size()
	if unchanged:
		for i in rows.size():
			if choice.get_item_metadata(i)!=rows[i]:
				unchanged=false
				break
	if unchanged:return
	var old:=selected(choice)
	choice.clear()
	var fallback:=0
	var previous:=-1
	for i in rows.size():
		var row:Dictionary=rows[i]
		choice.add_item(row.label)
		choice.set_item_metadata(i,row)
		if row.id==old:previous=i
		if row.id==default_id:fallback=i
	if not rows.is_empty():choice.select(previous if previous>=0 else fallback)

func update_items(choice:OptionButton,amount:SpinBox,button:Button,items:Array)->void:
	var rows:Array=[]
	for item in items:
		if int(item.get("slot",-1))>=0:continue
		rows.append({"id":item.id,"label":"%s ×%d"%[item.name,item.quantity],"quantity":item.quantity})
	set_options(choice,rows)
	button.disabled=rows.is_empty()
	amount.max_value=1 if rows.is_empty() else int(rows[choice.selected].quantity)
	amount.editable=not rows.is_empty()
	amount.get_line_edit().editable=false

func draw_home(game,state:Dictionary)->void:
	var now:=Time.get_ticks_msec()
	if now<next_update:return
	next_update=now+220
	if planet_id!=int(state.planet_id):
		buildings.clear()
		stop_preview()
		planet_id=int(state.planet_id)
	var options:Array=[]
	var kits:={}
	for kind in range(1,6):
		var kit:Dictionary=game.build_option(kind)
		if kit.is_empty():continue
		options.append({"id":kind,"label":kit.name})
		kits[kind]=kit
		names[kind]=kit.name
	set_options(build_kind,options,3)
	var kit:Dictionary=kits.get(selected(build_kind),{})
	if not kit.is_empty():
		build_cost.text="木材 %d/%d　石料 %d/%d　可摆放 %d"%[state.wood,kit.wood,state.stone,kit.stone,kit.owned]
		start_preview.disabled=kit.owned<1
	placing.visible=previewing
	preview_caption.visible=previewing
	var player:Vector3=state.actors[0].p
	var instances:Array=[]
	var nearest:=INF
	var nearest_id:=0
	for building in state.buildings:
		var distance_m:=player.angle_to(building.p)*float(state.radius)
		instances.append({"id":building.id,"label":"%s #%d"%[names.get(building.kind,"建筑"),building.id]})
		if distance_m<nearest:
			nearest=distance_m
			nearest_id=building.id
	set_options(buildings,instances,nearest_id)
	var id:=selected(buildings)
	var access:Dictionary=game.building_access(id) if id!=0 else {}
	var permission:int=access.get("permissions",0)
	remove.disabled=(permission&32)==0
	access_row.visible=(permission&64)!=0
	access_revision=int(access.get("revision",0))
	var detail:Dictionary=game.facility(id) if id!=0 else {}
	var jobs:Array=detail.get("jobs",[])
	var job_rows:Array=[]
	for job in jobs:job_rows.append({"id":job.id,"label":"#%d · %s ×%d"%[job.id,["","生产中","可领取","排队"][int(job.phase)],job.output_count]})
	set_options(job_choice,job_rows)
	job_choice.visible=not jobs.is_empty()
	var job:Dictionary={}
	for row in jobs:
		if int(row.id)==selected(job_choice):job=row;break
	upgrade.disabled=(permission&64)==0 or int(access.get("level",1))>=int(access.get("max_level",1))
	var kind:int=detail.get("kind",0)
	var phase:int=detail.get("phase",0)
	cancel_job.visible=bool(job.get("cancellable",false))
	warehouse.visible=kind==3
	farm.visible=kind==4
	furnace.visible=kind==5
	if id==0:
		facility_status.text="尚未放置设施"
	elif kind==3:
		var contents:Array=detail.items
		facility_status.text="仓库　%d / %d 格"%[contents.size(),detail.capacity]
		update_items(deposit,deposit_amount,deposit_button,game.inventory().get("items",[]))
		update_items(withdraw,withdraw_amount,withdraw_button,contents)
		deposit_button.disabled=deposit_button.disabled or (permission&2)==0
		withdraw_button.disabled=withdraw_button.disabled or (permission&4)==0
	elif kind==4 or kind==5:
		var recipe:Dictionary=game.home_process(kind)
		var status:Array=["待生产","生产中","可领取","排队"]
		facility_status.text="%s · 队列 %d/%d"%[status[phase],detail.job_count,detail.job_capacity]
		if phase==1:facility_status.text+="　剩余 %d 秒"%ceili(float(detail.remaining_ms)/1000.0)
		if not recipe.is_empty():
			facility_status.text+="\n%s ×%d → %s ×%d · %s 秒"%[recipe.input_name,recipe.input_count,recipe.output_name,recipe.output_count,recipe.duration_s]
			if kind==5:pill.tooltip_text="回复 %s 点生命"%recipe.heal_hp
		sow.disabled=int(detail.job_count)>=int(detail.job_capacity) or (permission&25)!=25
		brew.disabled=int(detail.job_count)>=int(detail.job_capacity) or (permission&25)!=25
		harvest.disabled=not job.get("claimable",false)
		claim.disabled=not job.get("claimable",false)
	else:
		facility_status.text="靠近设施后可操作" if id!=0 else ""

func draw_preview(allowed:bool)->void:
	confirm.disabled=not allowed
	preview_caption.text="可放置 · 移动键调整位置" if allowed else "此处不可放置 · 移动键调整位置"
