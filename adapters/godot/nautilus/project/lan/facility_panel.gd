extends VBoxContainer

signal craft_requested(kind:int)
signal place_requested(kind:int,scope:int)
signal remove_requested(id:int)
signal upgrade_requested(id:int,revision:int)
signal scope_requested(id:int,scope:int,revision:int)
signal grant_requested(id:int,member:int,rights:int,revision:int)
signal operation_requested(id:int,operation:int,item:int,quantity:int)

var facilities:Array=[]
var bag_item_id:=0
var building:=OptionButton.new()
var craft_button:=Button.new()
var place_button:=Button.new()
var facility_choice:=OptionButton.new()
var production_choice:=OptionButton.new()
var stored_choice:=OptionButton.new()
var transfer_amount:=SpinBox.new()
var access_scope:=OptionButton.new()
var access_member:=LineEdit.new()
var access_rights:=SpinBox.new()
var facility_buttons:Dictionary={}
var facility_label:=Label.new()

func _ready()->void:
	var row:=HBoxContainer.new()
	add_child(row)
	row.add_child(building)
	building.focus_mode=Control.FOCUS_NONE
	craft_button.text="制作"
	craft_button.focus_mode=Control.FOCUS_NONE
	craft_button.pressed.connect(func():craft_requested.emit(building.get_selected_id()))
	row.add_child(craft_button)
	var placement_scope:=OptionButton.new()
	for title in ["公共","私人","共享"]:placement_scope.add_item(title)
	row.add_child(placement_scope)
	place_button.text="放置"
	place_button.focus_mode=Control.FOCUS_NONE
	place_button.pressed.connect(func():place_requested.emit(building.get_selected_id(),placement_scope.selected))
	row.add_child(place_button)
	refresh_build_catalog([])
	setup_facilities()

func select_bag_item(id:int)->void:
	bag_item_id=id
	refresh_facility_controls()

func refresh_build_catalog(catalog:Array)->void:
	var selected:=building.get_selected_id()
	building.clear()
	for entry in catalog:
		building.add_item(str(entry.name),int(entry.kind))
		if int(entry.kind)==selected:building.select(building.item_count-1)
	craft_button.disabled=building.selected<0
	place_button.disabled=building.selected<0

func setup_facilities()->void:
	add_child(facility_choice)
	add_child(facility_label)
	add_child(production_choice)
	production_choice.item_selected.connect(func(_i):refresh_facility_controls())
	add_child(stored_choice)
	transfer_amount.min_value=1
	transfer_amount.max_value=999
	transfer_amount.value=1
	add_child(transfer_amount)
	var operations:=HBoxContainer.new()
	add_child(operations)
	for entry in [[1,"存入"],[2,"取出"],[3,"开始生产"],[4,"领取产物"],[8,"拆除"],[11,"取消生产"],[12,"升级"]]:
		var action:int=entry[0]
		var b:=Button.new()
		b.text=entry[1]
		b.focus_mode=Control.FOCUS_NONE
		b.pressed.connect(func():facility_command(action))
		operations.add_child(b)
		facility_buttons[action]=b
	var access:=HBoxContainer.new()
	add_child(access)
	for title in ["公共","私人","共享"]:access_scope.add_item(title)
	access.add_child(access_scope)
	access_scope.item_selected.connect(func(_i):refresh_facility_controls())
	var set_scope:=Button.new()
	set_scope.text="设置权限"
	set_scope.pressed.connect(func():facility_command(9))
	access.add_child(set_scope)
	facility_buttons[9]=set_scope
	access_member.placeholder_text="玩家ID"
	access.add_child(access_member)
	access_rights.min_value=0
	access_rights.max_value=63
	access_rights.value=31
	access_rights.tooltip_text="查看1 存入2 取出4 使用8 领取16 拆除32；0撤销"
	access.add_child(access_rights)
	var grant:=Button.new()
	grant.text="授权"
	grant.pressed.connect(func():facility_command(10))
	access.add_child(grant)
	facility_buttons[10]=grant
	facility_choice.item_selected.connect(func(_i):refresh_facility_controls())
	refresh_facility_controls()

func chosen_facility()->Dictionary:
	if facility_choice.selected<0:return {}
	var id:int=facility_choice.get_item_metadata(facility_choice.selected)
	for row in facilities:
		if int(row.id)==id:return row
	return {}

func show_facilities(rows:Array,selected_bag_item:int)->void:
	facilities=rows
	bag_item_id=selected_bag_item
	var selected:int=facility_choice.get_item_metadata(facility_choice.selected) if facility_choice.selected>=0 else 0
	var previous:Array=[]
	for i in facility_choice.item_count:previous.append(facility_choice.get_item_metadata(i))
	var ids:Array=[]
	for row in facilities:ids.append(int(row.id))
	if previous!=ids:
		facility_choice.clear()
		for row in facilities:
			facility_choice.add_item("%s #%d"%[str(row.name),int(row.id)])
			facility_choice.set_item_metadata(facility_choice.item_count-1,int(row.id))
			if int(row.id)==selected:facility_choice.select(facility_choice.item_count-1)
	refresh_facility_controls()

func refresh_facility_controls()->void:
	var row:=chosen_facility()
	var actions:Dictionary=row.get("actions",{})
	var capability:int=row.get("capability",0)
	var phase:int=row.get("phase",-1)
	var jobs:Array=row.get("jobs",[])
	var selected_id:int=production_choice.get_item_metadata(production_choice.selected) if production_choice.selected>=0 else 0
	var labels:Array=[]
	for entry in jobs:labels.append("#%d · %s ×%d"%[int(entry.id),["","生产中","可领取","排队"][int(entry.phase)],int(entry.output_count)])
	var previous:Array=[]
	for i in production_choice.item_count:previous.append(production_choice.get_item_text(i))
	if labels!=previous:
		production_choice.clear()
		for i in jobs.size():
			production_choice.add_item(labels[i]);production_choice.set_item_metadata(i,int(jobs[i].id))
			if int(jobs[i].id)==selected_id:production_choice.select(i)
	var job:Dictionary=chosen_production(row)
	production_choice.visible=not jobs.is_empty()
	var scope:int=row.get("scope",0)
	facility_label.text="靠近建筑后可操作" if row.is_empty() else "归属 %d · %s · %s"%[int(row.get("organization",0)) if int(row.scope)==2 else int(row.owner),["公共","私人","组织"][scope],["待生产","生产中","可领取","排队"][phase] if phase>=0 and capability==2 else "设施"]
	var item_id:int=stored_choice.get_item_metadata(stored_choice.selected) if stored_choice.selected>=0 else 0
	var items:Array=row.get("items",[])
	while stored_choice.item_count>items.size():stored_choice.remove_item(stored_choice.item_count-1)
	for i in items.size():
		var item:Array=items[i]
		var label:="%s ×%d"%[item[2],int(item[3])]
		if i>=stored_choice.item_count:stored_choice.add_item(label)
		elif stored_choice.get_item_text(i)!=label:stored_choice.set_item_text(i,label)
		stored_choice.set_item_metadata(i,int(item[0]))
		if int(item[0])==item_id:stored_choice.select(i)
	var scopes:=PackedInt32Array(actions.get("scopes",[]))
	for i in access_scope.item_count:access_scope.set_item_disabled(i,i not in scopes)
	if access_scope.selected not in scopes:access_scope.select(-1 if scopes.is_empty() else int(scopes[0]))
	for action in facility_buttons:
		var allowed:=false
		match action:
			1:allowed=bool(actions.get("deposit",false)) and bag_item_id!=0
			2:allowed=bool(actions.get("withdraw",false)) and stored_choice.selected>=0
			3:allowed=bool(actions.get("start_job",false))
			4:allowed=bool(job.get("claimable",false))
			8:allowed=bool(actions.get("remove",false))
			9:allowed=access_scope.selected in scopes
			10:allowed=bool(actions.get("grant",false))
			11:allowed=bool(job.get("cancellable",false))
			12:allowed=bool(actions.get("upgrade",false))
		facility_buttons[action].disabled=not allowed

func chosen_production(row:Dictionary)->Dictionary:
	if production_choice.selected<0:return {}
	var id:int=production_choice.get_item_metadata(production_choice.selected)
	for job in row.get("jobs",[]):
		if int(job.id)==id:return job
	return {}

func facility_command(action:int)->void:
	var row:=chosen_facility()
	if row.is_empty():return
	var id:int=row.id
	if action==12:
		upgrade_requested.emit(id,int(row.revision))
		return
	if action==8:
		remove_requested.emit(id)
		return
	if action==9:
		scope_requested.emit(id,access_scope.selected,int(row.revision))
		return
	if action==10:
		grant_requested.emit(id,access_member.text.to_int(),int(access_rights.value),int(row.revision))
		return
	var item:=0
	var quantity:=0
	if action==1:
		if not bag_item_id:return
		item=bag_item_id
		quantity=int(transfer_amount.value)
	elif action==2:
		if stored_choice.selected<0:return
		item=int(stored_choice.get_item_metadata(stored_choice.selected))
		quantity=int(transfer_amount.value)
	elif action in [4,11]:item=int(chosen_production(row).get("id",0))
	operation_requested.emit(id,8 if action==11 else action,item,quantity)
